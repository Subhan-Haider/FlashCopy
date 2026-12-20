#include "mobile.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <array>
#include <algorithm>
#include <chrono>
#include <thread>
#include <memory>

namespace {
using Str=std::wstring;
namespace fs=std::filesystem;
using Path=fs::path;
struct Cancelled {};
struct Handle {
    HANDLE h;
    bool temporary=false;
    explicit Handle(HANDLE value):h(value){
        if(h==INVALID_HANDLE_VALUE)throw Str(L"Open failed, Windows error ")+std::to_wstring(GetLastError());
    }
    Handle(const Handle&)=delete;
    ~Handle(){
        if(temporary){
            FILE_DISPOSITION_INFO info{TRUE};
            SetFileInformationByHandle(h,FileDispositionInfo,&info,sizeof info);
        }
        CloseHandle(h);
    }
};
void check(BOOL ok){
    if(!ok)throw Str(L"Windows error ")+std::to_wstring(GetLastError());
}
struct Hash {
    BCRYPT_HASH_HANDLE h{};
    Hash(){if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&h,nullptr,0,nullptr,0,0)<0)throw Str(L"SHA-256 unavailable");}
    Hash(const Hash&)=delete;
    ~Hash(){BCryptDestroyHash(h);}
    void add(const void* data,DWORD n){
        if(BCryptHashData(h,(PUCHAR)data,n,0)<0)throw Str(L"SHA-256 calculation failed");
    }
    std::array<unsigned char,32> finish(){
        std::array<unsigned char,32> bytes{};
        if(BCryptFinishHash(h,bytes.data(),32,0)<0)throw Str(L"SHA-256 finalization failed");
        return bytes;
    }
};
void validatePart(const Str& s){
    if(s.empty()||s.size()>255||s.back()==L'.'||s.back()==L' '||
       s.find_first_of(L"\\/:*?\"<>|")!=Str::npos||
       std::any_of(s.begin(),s.end(),[](wchar_t c){return c<32;}))
        throw Str(L"Invalid path component");
    Str base=s.substr(0,s.find_first_of(L". "));
    CharUpperBuffW(base.data(),DWORD(base.size()));
    if(base==L"CON"||base==L"PRN"||base==L"AUX"||base==L"NUL"||base==L"CONIN$"||base==L"CONOUT$"||
       (base.size()==4&&(base.starts_with(L"COM")||base.starts_with(L"LPT"))&&
       Str(L"0123456789\u00b9\u00b2\u00b3").find(base.back())!=Str::npos))
        throw Str(L"Reserved Windows name");
}


void gate(fc::Control& c){
    while(c.pause&&!c.cancel)Sleep(40);
    if(c.cancel)throw Cancelled{};
}
DWORD attributes(const Path& p){
    DWORD flags=GetFileAttributesW(p.c_str());
    if(flags==INVALID_FILE_ATTRIBUTES){
        DWORD e=GetLastError();
        if(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND)return 0;
        throw Str(L"Path unavailable, Windows error ")+std::to_wstring(e);
    }
    if(flags&FILE_ATTRIBUTE_REPARSE_POINT)throw Str(L"Reparse point refused");
    return flags;
}
void validateRoot(Path p){
    if(!p.is_absolute()||p.native().starts_with(LR"(\\?\)")||p.native().starts_with(LR"(\\.\)"))
        throw Str(L"Choose an absolute folder path");
    for(const auto& component:p.relative_path())if(!component.empty())validatePart(component.native());
    for(;p!=p.root_path();p=p.parent_path()){
        if(!(attributes(p)&FILE_ATTRIBUTE_DIRECTORY))throw Str(L"Choose an existing folder");
    }
    if(!fs::is_directory(p))throw Str(L"Root unavailable");
}
uint64_t stamp(FILETIME time){
    return uint64_t(time.dwHighDateTime)<<32 | time.dwLowDateTime;
}
FILETIME asTime(uint64_t n){return {DWORD(n), DWORD(n>>32)};}
Str error(){
    try{throw;}
    catch(const Str& s){return s;}
    catch(const std::exception& e){std::string s=e.what();return Str(s.begin(),s.end());}
    catch(...){return L"Unknown transfer error";}
}
}
namespace mobile {
bool safeDestination(const S& sourceFolder,const S& existingDestination){
    try{
        validateRoot(sourceFolder);
        validateRoot(existingDestination);
        auto canonical=[](const S& p){
            Handle dir(CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                                   nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr));
            S buf(32768,0);
            DWORD n=GetFinalPathNameByHandleW(dir.h,buf.data(),DWORD(buf.size()),VOLUME_NAME_GUID);
            if(!n)n=GetFinalPathNameByHandleW(dir.h,buf.data(),DWORD(buf.size()),VOLUME_NAME_DOS);
            if(!n||n>=buf.size())throw S(L"Could not resolve folder");
            buf.resize(n);
            if(buf.back()!=L'\\')buf+=L'\\';
            return buf;
        };
        S src=canonical(sourceFolder),dst=canonical(existingDestination);
        int length=int(src.size());
        if(dst.size()<src.size())return true;
        int result=CompareStringOrdinal(src.c_str(),length,dst.c_str(),length,TRUE);
        return result!=0&&result!=CSTR_EQUAL;
    }catch(...){return false;}
}
S category(const Item& item){
    auto p=item.relative.rfind(L'.');
    if(p==S::npos||item.relative.size()-p>12)return L"Other";
    S suffix=item.relative.substr(p)+L".";
    CharLowerBuffW(suffix.data(),DWORD(suffix.size()));
    if(suffix.find(L'.',1)!=suffix.size()-1)return L"Other";
    auto has=[&](std::wstring_view exts){return exts.find(suffix)!=exts.npos;};
    if(has(L".jpg.jpeg.jpe.png.heic.heif.raw.dng.cr2.cr3.arw.nef.orf.raf.rw2.gif.webp.bmp.tif.tiff.avif.jxl."))return L"Photos";
    if(has(L".mp4.m4v.mov.hevc.mkv.avi.mpg.mpeg.webm.3gp.3g2.mts.m2ts.wmv."))return L"Videos";
    if(has(L".doc.docx.xls.xlsx.ppt.pptx.pdf.odt.ods.odp.txt.rtf.csv.tsv.md.epub.pages.key.numbers."))return L"Documents";
    if(has(L".mp3.wav.flac.aac.m4a.ogg.oga.opus.wma.aiff.amr."))return L"Music";
    return L"Other";
}
void scanFolder(const S& source,fc::Control& c,Emit emit,Log log){
    Path root(source);
    validateRoot(root);
    root=root.lexically_normal();
    try{
        for(fs::recursive_directory_iterator it(root),end;it!=end;++it){
            gate(c);
            Path p=it->path();
            WIN32_FILE_ATTRIBUTE_DATA data{};
            if(!GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&data)||
                data.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_ENCRYPTED)){
                it.disable_recursion_pending();
                if(log)log(L"Skipped inaccessible, linked, encrypted or offline item: "+p.native());
                continue;
            }
            if(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;
            emit({p.native(),p.lexically_relative(root).native(),
                  (uint64_t(data.nFileSizeHigh)<<32)|data.nFileSizeLow,stamp(data.ftLastWriteTime)});
        }
    }catch(const Cancelled&){}
}
Reader folderReader(fc::Control& c){
    return [&c,buffer=std::make_shared<std::vector<char>>(1048576)](const Item& item,const Sink& sink){
        gate(c);
        Path p(item.id);
        validateRoot(p.parent_path());
        validatePart(p.filename().native());
        Handle in(CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
        BY_HANDLE_FILE_INFORMATION info{};
        check(GetFileInformationByHandle(in.h,&info));
        if(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_ENCRYPTED|FILE_ATTRIBUTE_OFFLINE)
           || stamp(info.ftLastWriteTime)!=item.filetime||
           ((uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow)!=item.size)
           throw S(L"Unavailable or changed since scan");
        DWORD flags{};
        check(GetVolumeInformationByHandleW(in.h,nullptr,0,nullptr,nullptr,&flags,nullptr,0));
        if(flags&FILE_NAMED_STREAMS){
            WIN32_FIND_STREAM_DATA data{};
            HANDLE stream=FindFirstStreamW(p.c_str(),FindStreamInfoStandard,&data,0);
            check(stream!=INVALID_HANDLE_VALUE);
            bool named=wcscmp(data.cStreamName,L"::$DATA")||FindNextStreamW(stream,&data);
            DWORD e=GetLastError();
            FindClose(stream);
            if(named||e!=ERROR_HANDLE_EOF)throw S(L"Cannot preserve alternate streams");
        }
        while(true){
            gate(c);
            DWORD n;
            check(ReadFile(in.h,buffer->data(),DWORD(buffer->size()),&n,nullptr));
            if(!n)break;
            sink({buffer->data(),n});
        }
    };
}
namespace {
Path relativePath(const Item& item,Layout layout){
    Path p(item.relative);
    if(p.empty()||p.has_root_path()||p.filename().empty())throw S(L"Expected a relative file path");
    for(auto& part:p)validatePart(part.native());
    if(layout==Layout::Category)return Path(category(item))/p;
    if(layout==Layout::YearMonth){
        SYSTEMTIME st{}; auto time=asTime(item.filetime);
        if(!item.filetime||!FileTimeToSystemTime(&time,&st))return Path(L"Undated")/p;
        return Path(std::to_wstring(st.wYear))/(std::to_wstring(100+st.wMonth).substr(1))/p;
    }
    return p;
}
void publish(Handle& out,const Path& p){
    DWORD count=DWORD(p.native().size()*sizeof(wchar_t));
    std::vector<unsigned char> bytes(sizeof(FILE_RENAME_INFO)+count);
    auto info=reinterpret_cast<FILE_RENAME_INFO*>(bytes.data());
    info->FileNameLength=count;
    memcpy(info->FileName,p.c_str(),count);
    info->ReplaceIfExists=FALSE;
    check(SetFileInformationByHandle(out.h,FileRenameInfo,info,DWORD(bytes.size())));
    out.temporary=false;
}
}


fc::Stats backup(const Items& items,const S& destination,Layout layout,bool incremental,
                 Reader read,fc::Control& c,Progress progress,Log log){
    Path root(destination);
    validateRoot(root);
    root=root.lexically_normal();
    fc::Stats st;
    st.scanning=false;
    st.files=items.size();st.workers=1;st.active=1;st.strategy=L"Verified stream import";
    for(const auto& item:items){
        if(UINT64_MAX-st.total<item.size)throw S(L"Backup size overflow");
        st.total+=item.size;
    }
    auto report=[&]{if(progress)progress(st);};
    report();
    std::vector<char> buffer(1048576);
    auto digestFile=[&](HANDLE h){
        LARGE_INTEGER zero{};
        check(SetFilePointerEx(h,zero,nullptr,FILE_BEGIN));
        Hash hash;
        for(;;){
            gate(c);
            DWORD n;
            check(ReadFile(h,buffer.data(),DWORD(buffer.size()),&n,nullptr));
            if(!n)return hash.finish();
            hash.add(buffer.data(),n);
        }
    };
    for(const Item& item:items){
        if(c.cancel)break;
        try{
            gate(c);
            st.current=item.relative;report();
            Path relative=relativePath(item,layout);
            Path parent=root;
            for(const auto& part:relative.parent_path()){
                parent/=part;
                if(!attributes(parent)&&!CreateDirectoryW(parent.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)
                    check(FALSE);
                if(!(attributes(parent)&FILE_ATTRIBUTE_DIRECTORY))throw S(L"Destination folder conflict");
            }
            using Clock=std::chrono::steady_clock;
            auto ns=[](Clock::time_point start){return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();};
            auto receive=[&](HANDLE target){
                Hash digest;
                uint64_t received=0;
                auto readStart=Clock::now();
                read(item,[&](std::span<const char> data){
                    gate(c);
                    st.readNs+=ns(readStart);st.readBytes+=data.size();
                    if(data.size()>item.size-received||data.size()>MAXDWORD)throw S(L"Oversized device response");
                    DWORD count=DWORD(data.size());
                    if(!count)return;
                    digest.add(data.data(),count);
                    received+=count;
                    if(target){
                        DWORD n;
                        auto writeStart=Clock::now();
                        check(WriteFile(target,data.data(),count,&n,nullptr));
                        if(n!=count)throw S(L"Short write");
                        st.writeNs+=ns(writeStart);
                        st.written+=n;st.done+=n;report();
                    }
                    readStart=Clock::now();
                });
                gate(c);
                if(received!=item.size)throw S(L"Incomplete stream");
                return digest.finish();
            };
            Path original=parent/relative.filename(),target=original;
            bool same=false,hashed=false;
            std::array<unsigned char,32> source{};
            for(unsigned n=2;auto flags=attributes(target);++n){
                gate(c);
                if(incremental&&!(flags&FILE_ATTRIBUTE_DIRECTORY)&&fs::file_size(target)==item.size){
                    Handle existing(CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                        FILE_FLAG_SEQUENTIAL_SCAN|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                    if(!hashed){source=receive(nullptr);hashed=true;}
                    if(source==digestFile(existing.h)){same=true;break;}
                }
                if(n>100000)throw S(L"Too many conflicts");
                target=parent/(original.stem().native()+L" ("+std::to_wstring(n)+L")"+original.extension().native());
            }
            if(same){st.skipped++;st.done+=item.size;report();continue;}
            ULARGE_INTEGER free{};
            check(GetDiskFreeSpaceExW(parent.c_str(),&free,nullptr,nullptr));
            if(free.QuadPart<item.size)throw S(L"Insufficient destination space");
            uint64_t random{};
            if(BCryptGenRandom(nullptr,(PUCHAR)&random,sizeof random,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
                throw S(L"Temporary naming failed");
            Path tmp=parent/(L".flashcopy-"+std::to_wstring(random)+L".part");
            Handle out(CreateFileW(tmp.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                                   FILE_ATTRIBUTE_NORMAL,nullptr));
            out.temporary=true;
            auto received=receive(out.h);
            if(hashed&&received!=source)throw S(L"Source changed between reads");
            auto verifyStart=Clock::now();
            check(FlushFileBuffers(out.h));
            if(digestFile(out.h)!=received)throw S(L"SHA-256 verification failed");
            st.verifyNs+=ns(verifyStart);
            if(item.filetime){
                FILETIME t=asTime(item.filetime);
                check(SetFileTime(out.h,nullptr,nullptr,&t));
            }
            gate(c);
            validateRoot(parent);
            publish(out,target);
            st.copied++;st.verified++;st.finalBytes+=item.size;
            if(log)log(L"Verified: "+target.native());
        }catch(const Cancelled&){break;}
        catch(...){
            if(c.cancel)break;
            st.errors++;
            if(log)log(item.relative+L": "+error());
        }
        report();
    }
    st.active=0;return st;
}
}

#include <map>
namespace mobile {
std::vector<unsigned> duplicateGroups(const Items& items,Reader read,fc::Control& control,Progress progress,Log log){
    std::map<uint64_t,size_t> sizes;
    for(auto& f:items)++sizes[f.size];
    std::map<std::array<unsigned char,32>,size_t> first;
    std::vector<unsigned> groups(items.size());
    unsigned nextGroup=0;
    fc::Stats state;
    state.scanning=false;
    for(auto& f:items)if(f.size&&sizes[f.size]>1){state.total+=f.size;++state.files;}
    for(size_t i=0;i<items.size()&&!control.cancel;i++){
        const auto& f=items[i];
        if(!f.size||sizes[f.size]<2)continue;
        state.current=f.relative;
        try{
            Hash hash;
            uint64_t received=0;
            read(f,[&](std::span<const char> data){
                gate(control);
                if(data.size()>MAXDWORD||data.size()>f.size-received)throw S(L"Invalid stream size");
                hash.add(data.data(),DWORD(data.size()));
                state.done+=data.size();received+=data.size();
                if(progress)progress(state);
            });
            if(received!=f.size)throw S(L"Incomplete stream");
            auto [prior,unique]=first.emplace(hash.finish(),i);
            if(!unique){
                auto& group=groups[prior->second];
                if(!group)group=++nextGroup;
                groups[i]=group;
            }
        }catch(...){
            if(control.cancel)break;
            ++state.errors;
            if(log)log(f.relative+L": "+error());
        }
    }
    if(progress)progress(state);
    return groups;
}
}

#include <mutex>
namespace mobile {
// Partition small-file imports by name. Numbered versions of one name stay on the same worker.
fc::Stats importFolder(const S& folder,const Items& items,const S& destination,Layout layout,bool incremental,
                       fc::Control& control,Progress progress,Log log){
    if(!safeDestination(folder,destination))throw S(L"Choose an available destination outside the source folder.");
    fc::Stats total;
    total.files=items.size();total.scanning=false;
    for(auto& f:items){
        if(UINT64_MAX-total.total<f.size)throw S(L"Backup size overflow");
        total.total+=f.size;
    }
    auto fixed=[](const S& p){return GetDriveTypeW(Path(p).root_path().c_str())==DRIVE_FIXED;};
    if(items.size()<128||total.total/items.size()>1048576||!fixed(folder)||!fixed(destination))
        return backup(items,destination,layout,incremental,folderReader(control),control,progress,log);
    constexpr unsigned count=4;
    std::array<Items,count> parts;
    for(auto& f:items){
        if(control.cancel)return total;
        auto key=Path(f.relative).filename().native();
        auto pos=key.find(L" (");
        if(pos!=S::npos)key.resize(pos);
        else key=Path(key).stem().native();
        CharUpperBuffW(key.data(),DWORD(key.size()));
        parts[std::hash<S>{}(key)%count].push_back(f);
    }
    std::mutex lock;
    std::array<fc::Stats,count> snapshots;
    auto merge=[&](unsigned k,const fc::Stats& s){
        std::lock_guard guard(lock);
        snapshots[k]=s;
        total.active=0;total.workers=0;total.verified=total.finalBytes=total.readBytes=0;total.strategy=L"Parallel verified folder import";
        total.written=total.done=total.copied=total.skipped=total.errors=0;
        total.readNs=total.writeNs=total.verifyNs=0;
        for(auto& a:snapshots){
            total.active+=a.active;total.workers+=a.workers;total.verified+=a.verified;total.finalBytes+=a.finalBytes;total.readBytes+=a.readBytes;
            total.written+=a.written;total.done+=a.done;total.copied+=a.copied;
            total.skipped+=a.skipped;total.errors+=a.errors;
            total.readNs+=a.readNs;total.writeNs+=a.writeNs;total.verifyNs+=a.verifyNs;
        }
        total.current=s.current;
        if(progress)progress(total);
    };
    std::array<std::exception_ptr,count> failures;
    {
        std::vector<std::jthread> pool;
        for(unsigned k=0;k<count;++k)if(!parts[k].empty())pool.emplace_back([&,k]{
            try{
                auto result=backup(parts[k],destination,layout,incremental,folderReader(control),control,
                    [&](auto& s){merge(k,s);},[&](auto& msg){std::lock_guard guard(lock);if(log)log(msg);});
                merge(k,result);
            }catch(...){failures[k]=std::current_exception();}
        });
    }
    for(auto& e:failures)if(e)std::rethrow_exception(e);
    return total;
}
}
