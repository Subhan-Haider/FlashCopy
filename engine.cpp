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
#include <sstream>
#include <set>
#include <optional>
#include <winioctl.h>
#include "pipeline.h"
#include "recovery.h"
#include "streams.h"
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
struct Item {P src,dst; uint64_t size; FILETIME modified; uint64_t id; DWORD serial;};
uint64_t identity(const BY_HANDLE_FILE_INFORMATION& m){
    return uint64_t(m.nFileIndexHigh)<<32|m.nFileIndexLow;
}
void validatePath(HANDLE file,const P& p){
    S name(32768,0);
    DWORD n=GetFinalPathNameByHandleW(file,name.data(),DWORD(name.size()),0);
    check(n&&n<name.size());
    name.resize(n);
    if(CompareStringOrdinal(name.c_str(),-1,p.c_str(),-1,TRUE)!=CSTR_EQUAL)
        throw S(L"Path changed; source preserved");
}
struct Topology {
    bool network=false,seek=false,usb=false,shared=false;
    std::vector<DWORD> disks;
    std::vector<wchar_t> letters;
    void inspect(const P& p,bool target){
        const auto& path=p.native();
        if(path.size()<7||path[5]!=L':'){network=true;return;}
        wchar_t drive=path[4];
        if(!target)letters.push_back(drive);
        else if(std::find(letters.begin(),letters.end(),drive)!=letters.end())shared=true;
        wchar_t root[]={drive,L':',L'\\',0};
        if(GetDriveTypeW(root)==DRIVE_REMOTE){network=true;return;}
        auto volume=S(LR"(\\.\)")+drive+L":";
        HANDLE h=CreateFileW(volume.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(h==INVALID_HANDLE_VALUE)return;
        struct Close {HANDLE h;~Close(){CloseHandle(h);}} close{h};
        DWORD bytes=0;
        VOLUME_DISK_EXTENTS ext{};
        if(DeviceIoControl(h,IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS,nullptr,0,&ext,sizeof ext,&bytes,nullptr)&&ext.NumberOfDiskExtents==1){
            DWORD id=ext.Extents[0].DiskNumber;
            if(!target)disks.push_back(id);
            else if(std::find(disks.begin(),disks.end(),id)!=disks.end())shared=true;
        }
        STORAGE_PROPERTY_QUERY q{};
        q.PropertyId=StorageDeviceSeekPenaltyProperty;
        DEVICE_SEEK_PENALTY_DESCRIPTOR penalty{};
        if(DeviceIoControl(h,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof q,&penalty,sizeof penalty,&bytes,nullptr))
            seek|=bool(penalty.IncursSeekPenalty);
        q.PropertyId=StorageDeviceProperty;
        STORAGE_DEVICE_DESCRIPTOR desc{};
        if(DeviceIoControl(h,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof q,&desc,sizeof desc,&bytes,nullptr)&&bytes>=sizeof desc)
            usb|=desc.BusType==BusTypeUsb;
    }
};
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
void noStreams(const P& p,HANDLE file){
    if(!streams::list(p,file).empty())throw S(L"Named streams require Copy to a new NTFS file. Existing file retained.");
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
        if(j.mode!=Mode::Copy&&j.conflict>Conflict::Replace)throw S(L"Content comparison rules require Copy");
        if(j.maxBytes&&j.minBytes>j.maxBytes)throw S(L"Invalid size range");
        S tokens=j.extensions;
        for(auto& ch:tokens)if(ch==L','||ch==L';')ch=L' ';
        std::wistringstream input(tokens);
        std::vector<S> extensions;
        for(S token;input>>token;){
            if(token.starts_with(L"*."))token.erase(0,1);
            if(!token.starts_with(L"."))token=L"."+token;
            extensions.push_back(token);
        }
        if(!tokens.empty()&&extensions.empty())throw S(L"Missing extension");
        std::set<Job::Pair> retry(j.retryOnly.begin(),j.retryOnly.end());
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
                uint64_t id=0;DWORD serial=0;
                uint64_t size=uint64_t(data.nFileSizeHigh)<<32|data.nFileSizeLow;
                if(!(a&FILE_ATTRIBUTE_DIRECTORY)){
                    if(size<j.minBytes||(j.maxBytes&&size>j.maxBytes)){st.filtered++;return;}
                    if(!extensions.empty()){
                        auto ext=p.extension();
                        if(std::none_of(extensions.begin(),extensions.end(),[&](auto& t){
                            return CompareStringOrdinal(t.c_str(),-1,ext.c_str(),-1,TRUE)==CSTR_EQUAL;
                        })){st.filtered++;return;}
                    }
                    if(move&&!j.preview){
                        File snapshot(CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                        BY_HANDLE_FILE_INFORMATION m{};
                        check(GetFileInformationByHandle(snapshot.h,&m));
                        id=identity(m);serial=m.dwVolumeSerialNumber;
                        if(!id||m.nNumberOfLinks!=1)throw S(L"Move requires a stable, single-link file identity");
                    }
                }
                auto relative=p.native().substr(s.native().size()-s.filename().native().size());
                for(auto&d:dests){
                    auto target=d/relative;
                    if(a&FILE_ATTRIBUTE_DIRECTORY){dirs.push_back(std::move(target));continue;}

                    if(!j.retryOnly.empty()&&!retry.erase({p.native(),target.native()}))continue;
                    work.push_back({p,std::move(target),size,data.ftLastWriteTime,id,serial});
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
        if(!retry.empty())throw S(L"Some retry paths changed or disappeared. Review the source again.");
        for(auto&dir:dirs){
            gate(); safe(dir);
            if(j.preview){
                if(auto a=attrs(dir);a&&!(a&FILE_ATTRIBUTE_DIRECTORY))throw S(L"Directory conflict: ")+dir.native();
                continue;
            }
            if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)check(FALSE);
            if(!(attrs(dir)&FILE_ATTRIBUTE_DIRECTORY))throw S(L"Directory conflict: ")+dir.native();
        }
        Topology topology;
        if(!j.preview){
            for(auto&s:sources)topology.inspect(s,false);
            for(auto&d:dests)topology.inspect(d,true);
        }
        MEMORYSTATUSEX ram{};ram.dwLength=sizeof ram;
        bool low=GlobalMemoryStatusEx(&ram)&&ram.ullAvailPhys<512ull*1024*1024;
        bool small=st.files&&st.total/st.files<4*1024*1024;
        bool hash=j.sha256||j.profile==6;
        unsigned count=small?4:2;
        if(j.profile==1||j.profile==4)count=small?8:3;
        if(j.profile==2||j.profile==6)count=small?3:2;
        if(j.profile==3||j.profile==5)count=1;
        if(topology.network||topology.usb)count=std::min(count,2u);
        if(topology.shared&&!small)count=1;
        if(topology.seek)count=topology.shared?1:std::min(count,2u);
        if(j.workers)count=std::min(j.workers,16u);
        if(low||j.preview)count=1;
        unsigned blockKiB=j.bufferKiB?std::clamp(j.bufferKiB,64u,8192u):j.profile==5?4096:1024;
        if(low)blockKiB=std::min(blockKiB,256u);
        bool overlap=!low&&!j.limitMiB&&!topology.seek&&j.profile!=3&&
            (j.profile==5||j.profile==1||(!topology.shared&&!topology.network));
        st.workers=unsigned(std::min<size_t>(count,work.size()));
        st.strategy=S(topology.network?L"Network":topology.seek?L"Seek penalty":topology.usb?L"USB":L"Filesystem")+
            (topology.shared?L" / shared disk":L"")+(low?L" / low RAM":L"")+
            (overlap?L" / pipeline eligible":L" / sequential")+L" / "+std::to_wstring(blockKiB)+L" KiB max";
        st.scanning=false;report();
        using Clock=std::chrono::steady_clock;
        auto next=Clock::now();std::mutex pacing;
        auto throttle=[&](DWORD bytes){
            if(!j.limitMiB)return;
            Clock::time_point until;
            {
                std::lock_guard lock(pacing);
                next=std::max(next,Clock::now())+std::chrono::nanoseconds(uint64_t(bytes)*1000000000ull/(uint64_t(j.limitMiB)<<20));
                until=next;
            }
            while(Clock::now()<until){
                gate();
                std::this_thread::sleep_until(std::min(until,Clock::now()+std::chrono::milliseconds(30)));
            }
        };
        std::atomic_size_t index{};
        std::atomic_uint busy{};
        struct Busy {std::atomic_uint& count;~Busy(){--count;}};
        auto worker=[&]{
            if(j.profile==3)SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
            pipeline::Buffers buffers;
            auto& buf=buffers.first;auto& ref=buffers.second;
            while(true){
                size_t i=index++;
                if(i>=work.size()||c.cancel)return;
                auto&[src,dst,size,modified,id,serial]=work[i];
                Busy scope{busy};++busy;
                auto originalTarget=dst;
                try{
                    gate();
                    safe(src);safe(dst.parent_path());
                    bool replace=j.conflict==Conflict::Replace||j.conflict==Conflict::Different;
                    DWORD a=attrs(dst);
                    if(a&FILE_ATTRIBUTE_DIRECTORY)throw S(L"Destination is a directory");
                    if(a&&j.mode==Mode::Copy&&(j.conflict==Conflict::Different||j.conflict==Conflict::Incremental)){
                        auto equal=[&]{
                            if(fs::file_size(dst)!=size)return false;
                            File from(CreateFileW(src.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
                            File to(CreateFileW(dst.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
                            auto named=streams::list(src,from.h);
                            if(named!=streams::list(dst,to.h))return false;
                            auto compare=[&](HANDLE a,HANDLE b,uint64_t bytes){
                                DWORD block=bytes>262144?1048576:65536;
                                if(buf.size()<block)buf.resize(block);
                                if(ref.size()<block)ref.resize(block);
                                LARGE_INTEGER l{},r{};
                                check(GetFileSizeEx(a,&l));check(GetFileSizeEx(b,&r));
                                if(uint64_t(l.QuadPart)!=bytes||l.QuadPart!=r.QuadPart)return false;
                                while(bytes){
                                    gate();DWORD n=DWORD(std::min<uint64_t>(block,bytes)),x=0,y=0;
                                    check(ReadFile(a,buf.data(),n,&x,nullptr));check(ReadFile(b,ref.data(),n,&y,nullptr));
                                    if(x!=n||y!=n)throw S(L"Incomplete comparison");
                                    if(memcmp(buf.data(),ref.data(),n))return false;
                                    bytes-=n;
                                }
                                return true;
                            };
                            if(!compare(from.h,to.h,size))return false;
                            for(auto& [suffix,bytes]:named){
                                File l(CreateFileW((src.native()+suffix).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                                File r(CreateFileW((dst.native()+suffix).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                                if(!compare(l.h,r.h,bytes))return false;
                            }
                            return true;
                        };
                        if(equal()){std::lock_guard lock(mutex);st.skipped++;st.done+=size;report();continue;}
                    }
                    if(a&&j.mode==Mode::Update&&compareModified(dst,modified)<0){
                        replace=j.conflict!=Conflict::Rename;
                    }else if(a&&(j.mode==Mode::Update||j.conflict==Conflict::Skip)){
                        std::lock_guard lock(mutex);
                        st.skipped++;st.done+=size;report();continue;
                    }
                    if(a&&(j.conflict==Conflict::Rename||j.conflict==Conflict::Incremental)){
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
                    if(move&&(identity(meta)!=id||meta.dwVolumeSerialNumber!=serial||meta.nNumberOfLinks!=1))
                        throw S(L"Source identity changed after scan");
                    bool recover=j.resume&&j.mode==Mode::Copy&&size>=(16ull<<20);
                    ULARGE_INTEGER available{};
                    check(GetDiskFreeSpaceExW(dst.parent_path().c_str(),&available,nullptr,nullptr));
                    if(!recover&&available.QuadPart<size)throw S(L"Insufficient space for staged file");
                    auto extra=streams::list(src,in.h);
                    if(!extra.empty()){
                        if(move)throw S(L"Use Copy to preserve Windows data streams. Original retained.");
                        recover=false;
                        uint64_t needed=size;
                        for(auto& entry:extra){
                            if(needed>available.QuadPart||entry.second>available.QuadPart-needed)throw S(L"Insufficient space for data streams");
                            needed+=entry.second;
                        }
                    }
                    if(a&&replace){
                        File existing(CreateFileW(dst.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                        noStreams(dst,existing.h);
                    }
                    P tmp=dst.parent_path()/(L".flashcopy-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetCurrentThreadId())+L"-"+std::to_wstring(i)+L".part");
                    std::optional<recovery::Stage> stage;
                    std::optional<File> transient;
                    if(recover)stage.emplace(in.h,dst,size,gate);
                    else transient.emplace(CreateFileW(tmp.c_str(),GENERIC_WRITE|GENERIC_READ|DELETE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
                    HANDLE out=recover?stage->h:transient->h;
                    uint64_t offset=recover?stage->offset:0;
                    if(offset>size)throw S(L"Invalid recovery offset");
                    if(recover&&available.QuadPart<size-offset)throw S(L"Insufficient space for remaining transfer");
                    if(offset){std::lock_guard lock(mutex);st.resumed+=offset;st.done+=offset;st.current=src.native();report();}
                    try{
                        DWORD capacity=size>256*1024 ? blockKiB*1024u : 64*1024u;
                        if(j.limitMiB)capacity=std::min<DWORD>(capacity,256*1024);
                        pipeline::copy(in.h,out,size-offset,buffers,capacity,overlap&&size-offset>=(16ull<<20),gate,
                            [&](DWORD n,uint64_t readNs,uint64_t writeNs){
                                {
                                    std::lock_guard lock(mutex);
                                    st.readNs+=readNs;st.writeNs+=writeNs;st.readBytes+=n;
                                    st.active=busy.load();st.written+=n;st.done+=n;st.current=src.native();report();
                                }
                                throttle(n);
                            });
                        if(j.verify||move||hash||recover){
                            if(ref.size()<capacity)ref.resize(capacity);
                            if(buf.size()<capacity)buf.resize(capacity);
                            Digest sourceHash(hash),targetHash(hash);
                            auto ns=[](Clock::time_point since){return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-since).count();};
                            auto start=Clock::now();
                            check(FlushFileBuffers(out));
                            check(SetFilePointerEx(in.h,{},nullptr,FILE_BEGIN));
                            check(SetFilePointerEx(out,{},nullptr,FILE_BEGIN));
                            uint64_t verifyNs=ns(start);
                            for(uint64_t left=size;left;){
                                gate();
                                DWORD n=DWORD(std::min<uint64_t>(left,capacity)),r,w;
                                start=Clock::now();
                                check(ReadFile(in.h,buf.data(),n,&r,nullptr));
                                if(n!=r)throw S(L"Short read");
                                check(ReadFile(out,ref.data(),n,&w,nullptr));
                                if(w!=n||memcmp(ref.data(),buf.data(),n))throw S(L"Verification failed");
                                if(hash){sourceHash.add(buf.data(),n);targetHash.add(ref.data(),n);}
                                verifyNs+=ns(start);
                                left-=n;
                            }
                            if(hash&&sourceHash.finish()!=targetHash.finish())throw S(L"SHA-256 mismatch");
                            std::lock_guard lock(mutex);st.verifyNs+=verifyNs;
                        }
                        LARGE_INTEGER actual{};
                        check(GetFileSizeEx(out,&actual));
                        if(uint64_t(actual.QuadPart)!=size)throw S(L"Destination size mismatch");

                        gate();safe(dst);
                        if(a&&replace&&j.mode==Mode::Update&&compareModified(dst,modified)>=0)
                            throw S(L"Target changed during update");
                        streams::preserve(src,in.h,tmp,out,extra,gate);
                        check(SetFileTime(out,&meta.ftCreationTime,nullptr,&meta.ftLastWriteTime));
                        publish(out,dst,replace&&a);
                        if(stage)stage->published();
                    }catch(...){if(transient)transient->discard();throw;}
                    // Never discard a published target, even if source revalidation fails.
                    if(move){
                        gate();
                        check(FlushFileBuffers(out));
                        safe(src);safe(dst);
                        validatePath(in.h,src);validatePath(out,dst);
                        BY_HANDLE_FILE_INFORMATION final{};
                        check(GetFileInformationByHandle(in.h,&final));
                        if(identity(final)!=id||final.dwVolumeSerialNumber!=serial||final.nNumberOfLinks!=1||
                           CompareFileTime(&meta.ftLastWriteTime,&final.ftLastWriteTime)!=0||
                           final.nFileSizeHigh!=meta.nFileSizeHigh||final.nFileSizeLow!=meta.nFileSizeLow)
                            throw S(L"Source identity changed; original retained");
                        noStreams(src,in.h);
                        gate();in.discard();
                    }
                    std::lock_guard lock(mutex);
                    st.active=busy.load();st.copied++;st.finalBytes+=size;if(j.verify||move||hash||recover)++st.verified;report();
                }catch(const Stop&){return;}
                catch(...){
                    std::lock_guard lock(mutex);
                    st.errors++;
                    if(j.onFailure)j.onFailure({src.native(),originalTarget.native()});
                    if(log)log(src.native()+L" -> "+dst.native()+L": "+reason());
                    report();
                }
            }
        };

        std::vector<std::jthread> pool;
        for(unsigned n=0;n<std::min<size_t>(work.size(),std::min(count,16u));n++)pool.emplace_back(worker);
    }catch(const Stop&){}
    catch(...){st.errors++;if(log)log(reason());}
    st.active=0;st.scanning=false;report();
    return st;
}
}
