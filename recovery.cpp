#include "recovery.h"
#include <bcrypt.h>
#include <dpapi.h>
#include <array>
#include <vector>
#include <cstring>
#include <algorithm>

namespace recovery {
namespace {
using S=std::wstring;
using Path=std::filesystem::path;
struct Owned {
    HANDLE h;
    ~Owned(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    HANDLE release(){auto result=h; h=INVALID_HANDLE_VALUE;return result;}
};
struct Blob {
    DATA_BLOB data{};
    ~Blob(){if(data.pbData)LocalFree(data.pbData);}
};
void check(BOOL ok){
    if(!ok)throw S(L"Checkpoint I/O failed, Windows error ")+std::to_wstring(GetLastError());
}
void require(bool ok){
    if(!ok)throw S(L"Checkpoint identity or contents do not match. Partial file preserved. Disable resume to copy afresh.");
}
void cleanup(HANDLE h) noexcept {
    FILE_DISPOSITION_INFO disposition{TRUE};
    SetFileInformationByHandle(h,FileDispositionInfo,&disposition,sizeof disposition);
}
S fullName(HANDLE h){
    S path(32768,0);
    DWORD n=GetFinalPathNameByHandleW(h,path.data(),DWORD(path.size()),0);
    check(n&&n<path.size());
    path.resize(n);
    return path;
}
struct Hash {
    BCRYPT_HASH_HANDLE h{};
    Hash(){require(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&h,nullptr,0,nullptr,0,0)>=0);}
    ~Hash(){BCryptDestroyHash(h);}
    void add(const void* p,size_t n){
        require(BCryptHashData(h,(PUCHAR)p,ULONG(n),0)>=0);
    }
    template<class T>void add(const T& v){add(&v,sizeof v);}
    void path(const S& value){add(value.c_str(),(value.size()+1)*sizeof(wchar_t));}
    void identity(HANDLE file,bool source){
        BY_HANDLE_FILE_INFORMATION i{};
        check(GetFileInformationByHandle(file,&i));
        require(!(i.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_ENCRYPTED)));
        if(!source)require(i.nNumberOfLinks==1);
        require(i.nFileIndexHigh||i.nFileIndexLow);
        add(i.dwVolumeSerialNumber);add(i.nFileIndexHigh);add(i.nFileIndexLow);add(i.ftCreationTime);
        if(source){add(i.ftLastWriteTime);add(i.nFileSizeHigh);add(i.nFileSizeLow);}
    }
    std::array<BYTE,32> finish(){
        std::array<BYTE,32> result{};
        require(BCryptFinishHash(h,result.data(),DWORD(result.size()),0)>=0);
        return result;
    }
};
S hex(const std::array<BYTE,32>& bytes){
    constexpr auto alphabet=L"0123456789abcdef";
    S result;
    for(auto b:bytes){result+=alphabet[b>>4];result+=alphabet[b&15];}
    return result;
}
uint64_t length(HANDLE file){
    LARGE_INTEGER size{};
    check(GetFileSizeEx(file,&size));
    return uint64_t(size.QuadPart);
}
void readAll(HANDLE h,void* data,DWORD n){
    DWORD got=0;
    check(ReadFile(h,data,n,&got,nullptr));
    require(got==n);
}
void validateStreams(HANDLE file,const Path& path){
    DWORD flags{};
    check(GetVolumeInformationByHandleW(file,nullptr,0,nullptr,nullptr,&flags,nullptr,0));
    if(!(flags&FILE_NAMED_STREAMS))return;
    WIN32_FIND_STREAM_DATA data{};
    auto search=FindFirstStreamW(path.c_str(),FindStreamInfoStandard,&data,0);
    check(search!=INVALID_HANDLE_VALUE);
    bool extra=wcscmp(data.cStreamName,L"::$DATA")||FindNextStreamW(search,&data);
    auto last=GetLastError();
    FindClose(search);
    require(!extra&&last==ERROR_HANDLE_EOF);
}
void store(HANDLE receipt,DATA_BLOB input){
    Blob blob;
    check(CryptProtectData(&input,L"FlashCopy checkpoint v1",nullptr,nullptr,nullptr,
                           CRYPTPROTECT_UI_FORBIDDEN,&blob.data));
    DWORD n=0;
    check(WriteFile(receipt,blob.data.pbData,blob.data.cbData,&n,nullptr));
    require(n==blob.data.cbData);
    check(FlushFileBuffers(receipt));
}
void validate(HANDLE receipt,DATA_BLOB expected){
    auto n=length(receipt);
    require(n&&n<=16384);
    std::vector<BYTE> bytes(n);
    readAll(receipt,bytes.data(),DWORD(n));
    DATA_BLOB input{DWORD(n),bytes.data()};
    Blob output;
    require(CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,
                               CRYPTPROTECT_UI_FORBIDDEN,&output.data));
    require(output.data.cbData==expected.cbData&&
            !memcmp(output.data.pbData,expected.pbData,expected.cbData));
}
}
Stage::Stage(HANDLE source,const Path& target,uint64_t size,const std::function<void()>& gate){
    gate();
    require(size==length(source));
    Hash key;
    key.path(L"FlashCopy checkpoint v1");
    key.path(fullName(source));
    key.path(target.native());
    key.identity(source,true);
    auto digest=key.finish();
    Path base=target.parent_path()/(L".flashcopy-"+hex(digest));
    Path partial=base.native()+L".resume",record=base.native()+L".receipt";
    auto open=[](const Path& path,DWORD disposition){
        return CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,disposition,
                           FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    };
    Owned data{open(partial,CREATE_NEW)};
    bool fresh=data.h!=INVALID_HANDLE_VALUE;
    if(!fresh){
        auto error=GetLastError();
        if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS)check(FALSE);
        data.h=open(partial,OPEN_EXISTING);
        check(data.h!=INVALID_HANDLE_VALUE);
    }
    Owned token{open(record,fresh?CREATE_NEW:OPEN_EXISTING)};
    try{
        check(token.h!=INVALID_HANDLE_VALUE);
        Hash binding;
        binding.add(digest);
        binding.identity(data.h,false);
        binding.identity(token.h,false);
        auto digest2=binding.finish();
        DATA_BLOB blob{DWORD(digest2.size()),digest2.data()};
        if(fresh)store(token.h,blob);
        else{
            validate(token.h,blob);
            validateStreams(data.h,partial);
            validateStreams(token.h,record);
        }
    }catch(...){
        if(fresh){
            if(token.h!=INVALID_HANDLE_VALUE)cleanup(token.h);
            cleanup(data.h);
        }
        throw;
    }
    auto existing=length(data.h);
    require(existing<=size);
    check(SetFilePointerEx(source,{},nullptr,FILE_BEGIN));
    if(existing){
        constexpr DWORD block=1024*1024;
        std::vector<char> a(block),b(block);
        while(offset<existing){
            gate();
            DWORD count=DWORD(std::min<uint64_t>(block,existing-offset));
            readAll(source,a.data(),count);
            readAll(data.h,b.data(),count);
            require(!memcmp(a.data(),b.data(),count));
            offset+=count;
        }
    }
    h=data.release();
    receipt=token.release();
}
Stage::~Stage(){CloseHandle(receipt);CloseHandle(h);}
void Stage::published() noexcept {cleanup(receipt);}
}
