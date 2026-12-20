#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include "engine.h"
#include <algorithm>
#include <filesystem>
#include <mutex>
#include <thread>
#include <chrono>
#include <cwchar>
namespace fc {
namespace {
namespace fs=std::filesystem;
using P=fs::path;
using S=std::wstring;
struct Stop {};
struct Digest {
    BCRYPT_HASH_HANDLE hash{};
    explicit Digest(bool enabled) {
        if(enabled && BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)<0)
            throw S(L"SHA-256 unavailable");
    }
    Digest(const Digest&)=delete;
    ~Digest(){if(hash)BCryptDestroyHash(hash);}
    void add(char* bytes,DWORD count){
        if(BCryptHashData(hash,reinterpret_cast<PUCHAR>(bytes),count,0)<0)
            throw S(L"SHA-256 update failed");
    }
    std::array<unsigned char,32> finish(){
        std::array<unsigned char,32> result{};
        if(BCryptFinishHash(hash,result.data(),32,0)<0)throw S(L"SHA-256 finalization failed");
        return result;
    }
};
void check(BOOL ok) {
    if(!ok) throw std::system_error(GetLastError(),std::system_category());
}
struct File {
    HANDLE h;
    explicit File(HANDLE value):h(value){ check(h!=INVALID_HANDLE_VALUE); }
    File(const File&)=delete;
    ~File(){CloseHandle(h);}
    void discard(){
        FILE_DISPOSITION_INFO i{TRUE};
        check(SetFileInformationByHandle(h,FileDispositionInfo,&i,sizeof i));
    }
};
DWORD rawAttrs(const S&p){
    DWORD a=GetFileAttributesW(p.c_str());
    if(a==INVALID_FILE_ATTRIBUTES){
        DWORD e=GetLastError();
        if(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND)return 0;
        check(FALSE);
    }
    if(a&FILE_ATTRIBUTE_REPARSE_POINT) throw S(L"Reparse point refused: ")+p;
    return a;
}
DWORD attrs(const P& p){return rawAttrs(p.native());}
void safe(const P&p){
    // Avoid allocating a new parsed path for every parent in extended DOS paths.
    if(p.native().starts_with(LR"(\\?\)")&&p.native().size()>=7&&p.native()[5]==L':'){
        S path=p.native();
        while(path.size()>6){
            rawAttrs(path);
            auto end=path.rfind(L'\\');
            if(end==S::npos)break;
            path.resize(end);
        }
        return;
    }
    for(P q=p;!q.empty();q=q.parent_path()){
        if(q.native().size()<=6 && q.native().starts_with(LR"(\\?\)"))break;
        attrs(q);
        if(q==q.parent_path())break;
    }
}
P normalize(const S&s){
    if(s.empty()||s.starts_with(LR"(\\.\)")||s.starts_with(LR"(\\?\)")) throw S(L"Invalid path");
    P p=fs::absolute(P(s)).lexically_normal();
    if(p.filename().empty() && p!=p.root_path())p=p.parent_path();
    if(p.relative_path().native().find(L':')!=S::npos)throw S(L"Stream paths refused");
    safe(p);
    File f(CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,7,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr));
    S name(32768,0);
    DWORD n=GetFinalPathNameByHandleW(f.h,name.data(),DWORD(name.size()),0);
    check(n && n<name.size());
    name.resize(n);
    return P(name);
}
bool under(const P&a,const P&b){
    S x=a.native(),y=b.native();
    if(x.back()!=L'\\')x+=L'\\';
    if(y.back()!=L'\\')y+=L'\\';
    return x.size()>=y.size() && CompareStringOrdinal(x.data(),int(y.size()),y.data(),int(y.size()),TRUE)==CSTR_EQUAL;
}
struct Item {P src,dst; uint64_t size; FILETIME modified;};
struct Search {
    HANDLE h;
    ~Search(){if(h!=INVALID_HANDLE_VALUE)FindClose(h);}
};
WIN32_FILE_ATTRIBUTE_DATA metadata(const P& path) {
    WIN32_FILE_ATTRIBUTE_DATA m{};
    check(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&m));
    if(m.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)throw S(L"Reparse point refused: ")+path.native();
    return m;
}
int compareModified(const P& path,const FILETIME& modified){
    auto m=metadata(path);
    return CompareFileTime(&m.ftLastWriteTime,&modified);
}
void noStreams(const P&p,HANDLE file){

    WIN32_FIND_STREAM_DATA d{};
    HANDLE h=FindFirstStreamW(p.c_str(),FindStreamInfoStandard,&d,0);
    if(h==INVALID_HANDLE_VALUE){
        auto error=GetLastError();
        DWORD flags{};
        check(GetVolumeInformationByHandleW(file,nullptr,0,nullptr,nullptr,&flags,nullptr,0));
        if(!(flags&FILE_NAMED_STREAMS))return;
        throw std::system_error(error,std::system_category());
    }
    bool extra=wcscmp(d.cStreamName,L"::$DATA")||FindNextStreamW(h,&d);
    DWORD e=GetLastError();
    FindClose(h);
    if(extra||e!=ERROR_HANDLE_EOF)throw S(L"Cannot guarantee preservation of alternate streams");
}
void publish(HANDLE h,const P&p,bool replace){
    DWORD bytes=DWORD(p.native().size()*sizeof(wchar_t));
    std::vector<unsigned char> data(sizeof(FILE_RENAME_INFO)+bytes);
    auto info=reinterpret_cast<FILE_RENAME_INFO*>(data.data());
    info->ReplaceIfExists=replace;
    info->FileNameLength=bytes;
    memcpy(info->FileName,p.c_str(),bytes);
    check(SetFileInformationByHandle(h,FileRenameInfo,info,DWORD(data.size())));
}
S reason(){
    try { throw; }
    catch(const S&e){return e;}
    catch(const std::exception&e){std::string t=e.what();return S(t.begin(),t.end());}
    catch(...){return L"Unexpected error";}
}
}
Stats run(const Job&j,Control&c,std::function<void(const Stats&)> progress,std::function<void(const S&)> log){
    Stats st;
    std::mutex mutex;
    auto report=[&]{ if(progress)progress(st); };
    auto gate=[&]{
        while(c.pause&&!c.cancel)std::this_thread::sleep_for(std::chrono::milliseconds(40));
        if(c.cancel)throw Stop{};
    };
    std::vector<Item> work;
    bool move=j.mode==Mode::Move;
    try{
        gate();
        if(j.sources.empty()||j.destinations.empty()||(move&&j.destinations.size()!=1))throw S(L"Choose sources and destinations. Move needs one destination.");
        std::vector<P> sources,dests;
        for(auto&s:j.sources){
            auto p=normalize(s);
            for(auto&q:sources)if(under(p,q)||under(q,p))throw S(L"Overlapping sources");
            sources.push_back(p);
        }
        for(auto&d:j.destinations){
            P p=normalize(d);
            if(!(attrs(p)&FILE_ATTRIBUTE_DIRECTORY))throw S(L"Destination must be a folder");
            for(auto&q:dests)if(under(p,q)||under(q,p))throw S(L"Overlapping destinations");
            dests.push_back(p);
        }
        std::vector<P> roots,dirs;
        for(auto&s:sources)for(auto&d:dests){
            P root=d/s.filename();
            if(s.filename().empty())throw S(L"Select folders within the drive");
            for(auto&q:sources)if(under(root,q)||under(q,root))throw S(L"Source and output overlap");
            for(auto&q:roots)if(under(root,q)||under(q,root))throw S(L"Duplicate output root");
            roots.push_back(root);
            // Enumerate once per source tree. Fan out the same snapshot to all outputs.
        }
        for(auto&s:sources){
            std::vector<P> folders;
            auto add=[&](const P&p,const auto& data){
                gate();
                DWORD a=data.dwFileAttributes;
                if(a&FILE_ATTRIBUTE_REPARSE_POINT)throw S(L"Reparse point refused: ")+p.native();
                if(a&FILE_ATTRIBUTE_DIRECTORY)folders.push_back(p);
                auto relative=p.native().substr(s.native().size()-s.filename().native().size());
                for(auto&d:dests){
                    auto target=d/relative;
                    if(a&FILE_ATTRIBUTE_DIRECTORY){dirs.push_back(std::move(target));continue;}
                    uint64_t size=uint64_t(data.nFileSizeHigh)<<32|data.nFileSizeLow;
                    work.push_back({p,std::move(target),size,data.ftLastWriteTime});
                    st.total+=size;
                    if((++st.files%128)==1){st.current=p.native();report();}
                }
            };
            add(s,metadata(s));
            while(!folders.empty()){
                gate();
                auto folder=std::move(folders.back());
                folders.pop_back();
                safe(folder);
                WIN32_FIND_DATAW entry{};
                auto pattern=folder/L"*";
                Search search{FindFirstFileExW(pattern.c_str(),FindExInfoBasic,&entry,FindExSearchNameMatch,nullptr,FIND_FIRST_EX_LARGE_FETCH)};
                if(search.h==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_INVALID_PARAMETER)
                    search.h=FindFirstFileW(pattern.c_str(),&entry);
                if(search.h==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_FILE_NOT_FOUND)continue;
                check(search.h!=INVALID_HANDLE_VALUE);
                do{
                    if(wcscmp(entry.cFileName,L".")&&wcscmp(entry.cFileName,L".."))
                        add(folder/entry.cFileName,entry);
                }while(FindNextFileW(search.h,&entry));
                if(GetLastError()!=ERROR_NO_MORE_FILES)check(FALSE);
            }
        }
        for(auto&dir:dirs){
            gate(); safe(dir);
            if(j.preview){
                if(auto a=attrs(dir);a&&!(a&FILE_ATTRIBUTE_DIRECTORY))throw S(L"Directory conflict: ")+dir.native();
                continue;
            }
            if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)check(FALSE);
            if(!(attrs(dir)&FILE_ATTRIBUTE_DIRECTORY))throw S(L"Directory conflict: ")+dir.native();
        }
        st.scanning=false;report();
        std::atomic_size_t index{};
        auto worker=[&]{
            std::vector<char> buf,ref;
            while(true){
                size_t i=index++;
                if(i>=work.size()||c.cancel)return;
                auto&[src,dst,size,modified]=work[i];
                try{
                    gate();
                    safe(src);safe(dst.parent_path());
                    bool replace=j.conflict==Conflict::Replace;
                    DWORD a=attrs(dst);
                    if(a&FILE_ATTRIBUTE_DIRECTORY)throw S(L"Destination is a directory");
                    if(a&&j.mode==Mode::Update&&compareModified(dst,modified)<0){
                        replace=j.conflict!=Conflict::Rename;
                    }else if(a&&(j.mode==Mode::Update||j.conflict==Conflict::Skip)){
                        std::lock_guard lock(mutex);
                        st.skipped++;st.done+=size;report();continue;
                    }
                    if(a&&j.conflict==Conflict::Rename){
                        P base=dst;
                        for(unsigned n=2;attrs(dst);++n){
                            gate();
                            dst=base.parent_path()/(base.stem().native()+L" ("+std::to_wstring(n)+L")"+base.extension().native());
                        }
                    }
                    if(j.preview){
                        std::lock_guard lock(mutex);
                        if(log)log(src.native()+L" -> "+dst.native());
                        st.copied++;report();continue;
                    }
                    File in(CreateFileW(src.c_str(),GENERIC_READ|(move?DELETE:0),FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
                    BY_HANDLE_FILE_INFORMATION meta{};
                    check(GetFileInformationByHandle(in.h,&meta));
                    if(meta.dwFileAttributes&(FILE_ATTRIBUTE_ENCRYPTED|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE))throw S(L"Unsupported source attributes");
                    if((uint64_t(meta.nFileSizeHigh)<<32|meta.nFileSizeLow)!=size)throw S(L"Source size changed");
                    if(CompareFileTime(&meta.ftLastWriteTime,&modified)!=0)throw S(L"Source changed after scan");
                    ULARGE_INTEGER available{};
                    check(GetDiskFreeSpaceExW(dst.parent_path().c_str(),&available,nullptr,nullptr));
                    if(available.QuadPart<size)throw S(L"Insufficient space for staged file");
                    noStreams(src,in.h);
                    if(a&&replace){
                        File existing(CreateFileW(dst.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                        noStreams(dst,existing.h);
                    }
                    P tmp=dst.parent_path()/(L".flashcopy-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetCurrentThreadId())+L"-"+std::to_wstring(i)+L".part");
                    File out(CreateFileW(tmp.c_str(),GENERIC_WRITE|GENERIC_READ|DELETE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
                    try{
                        auto capacity=size>256*1024 ? 1024*1024u : 64*1024u;
                        if(buf.size()<capacity)buf.resize(capacity);
                        if((j.verify||move||j.sha256)&&ref.size()<buf.size())ref.resize(buf.size());
                        Digest sourceHash(j.sha256),targetHash(j.sha256);
                        for(unsigned pass=0;pass<1u+(j.verify||move||j.sha256);pass++){
                            if(pass){
                                check(FlushFileBuffers(out.h));
                                check(SetFilePointerEx(in.h,{},nullptr,FILE_BEGIN));
                                check(SetFilePointerEx(out.h,{},nullptr,FILE_BEGIN));
                            }
                            for(uint64_t left=size;left;){
                                gate();
                                DWORD n=DWORD(std::min<uint64_t>(left,buf.size())),r,w;
                                check(ReadFile(in.h,buf.data(),n,&r,nullptr));
                                if(n!=r)throw S(L"Short read");
                                if(pass){
                                    check(ReadFile(out.h,ref.data(),n,&w,nullptr));
                                    if(w!=n||memcmp(ref.data(),buf.data(),n))throw S(L"Verification failed");
                                    if(j.sha256){sourceHash.add(buf.data(),n);targetHash.add(ref.data(),n);}
                                }else{
                                    check(WriteFile(out.h,buf.data(),n,&w,nullptr));
                                    if(w!=n)throw S(L"Short write");
                                    std::lock_guard lock(mutex);
                                    st.written+=n;st.done+=n;st.current=src.native();report();
                                }
                                left-=n;
                            }
                        }
                        if(j.sha256&&sourceHash.finish()!=targetHash.finish())throw S(L"SHA-256 mismatch");
                        LARGE_INTEGER actual{};
                        check(GetFileSizeEx(out.h,&actual));
                        if(uint64_t(actual.QuadPart)!=size)throw S(L"Destination size mismatch");
                        check(SetFileTime(out.h,&meta.ftCreationTime,nullptr,&meta.ftLastWriteTime));
                        gate();safe(dst);
                        if(a&&replace&&j.mode==Mode::Update&&compareModified(dst,modified)>=0)
                            throw S(L"Target changed during update");
                        publish(out.h,dst,replace&&a);
                    }catch(...){out.discard();throw;}
                    if(move){gate();in.discard();}
                    std::lock_guard lock(mutex);
                    st.copied++;report();
                }catch(const Stop&){return;}
                catch(...){
                    std::lock_guard lock(mutex);
                    st.errors++;
                    if(log)log(src.native()+L" -> "+dst.native()+L": "+reason());
                    report();
                }
            }
        };
        unsigned count=j.workers?j.workers:(st.files&&st.total/st.files<4*1024*1024?4:2);
        std::vector<std::jthread> pool;
        for(unsigned n=0;n<std::min<size_t>(work.size(),std::min(count,16u));n++)pool.emplace_back(worker);
    }catch(const Stop&){}
    catch(...){st.errors++;if(log)log(reason());}
    st.scanning=false;report();
    return st;
}
}
