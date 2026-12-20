#pragma once
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <system_error>
#include <vector>
namespace streams {
using S=std::wstring;
using Path=std::filesystem::path;
using List=std::vector<std::pair<S,uint64_t>>;
inline void check(BOOL ok){
 if(!ok)throw std::system_error(GetLastError(),std::system_category());
}
struct Stream {
 HANDLE h;
 explicit Stream(HANDLE v):h(v){check(h!=INVALID_HANDLE_VALUE);}
 Stream(const Stream&)=delete;
 ~Stream(){CloseHandle(h);}
};
inline List list(const Path& path,HANDLE file){
 WIN32_FIND_STREAM_DATA data{};
 auto h=FindFirstStreamW(path.c_str(),FindStreamInfoStandard,&data,0);
 if(h==INVALID_HANDLE_VALUE){
  DWORD e=GetLastError(),flags=0;
  check(GetVolumeInformationByHandleW(file,nullptr,0,nullptr,nullptr,&flags,nullptr,0));
  if(!(flags&FILE_NAMED_STREAMS))return {};
  throw std::system_error(e,std::system_category());
 }
 struct Search {HANDLE h;~Search(){FindClose(h);}} search{h};
 List result;
 do{
  if(!wcscmp(data.cStreamName,L"::$DATA"))continue;
  S s=data.cStreamName;
  if(s.size()<8||s.front()!=L':'||!s.ends_with(L":$DATA")||
     s.find_first_of(L"/\\:*?",1)!=s.size()-6||data.StreamSize.QuadPart<0)
   throw S(L"Unsupported Windows stream name. Source retained.");
  result.emplace_back(std::move(s),uint64_t(data.StreamSize.QuadPart));
 }while(FindNextStreamW(h,&data));
 auto err=GetLastError();
 if(err!=ERROR_HANDLE_EOF)throw std::system_error(err,std::system_category());
 std::sort(result.begin(),result.end());
 return result;
}
// Create each stream only on our new, unpublished file. Never alter an existing target.
inline void preserve(const Path& src,HANDLE input,const Path& stage,HANDLE output,const List& extra,
                     const std::function<void()>& gate){
 if(extra.empty())return;
 DWORD flags=0;
 check(GetVolumeInformationByHandleW(output,nullptr,0,nullptr,nullptr,&flags,nullptr,0));
 if(!(flags&FILE_NAMED_STREAMS))throw S(L"Destination cannot store Windows data streams. Choose NTFS. Source retained.");
 std::vector<char> a(65536),b(65536);
 for(auto& [suffix,size]:extra){
  gate();
  Stream in(CreateFileW((src.native()+suffix).c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                        nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
  Stream out(CreateFileW((stage.native()+suffix).c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_DELETE,
                         nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
  BY_HANDLE_FILE_INFORMATION base{},named{};
  for(auto pair:{std::pair{input,in.h},std::pair{output,out.h}}){
   check(GetFileInformationByHandle(pair.first,&base));
   check(GetFileInformationByHandle(pair.second,&named));
   if(base.dwVolumeSerialNumber!=named.dwVolumeSerialNumber||base.nFileIndexHigh!=named.nFileIndexHigh||
      base.nFileIndexLow!=named.nFileIndexLow)throw S(L"Stream identity mismatch");
  }
  LARGE_INTEGER actual{};
  check(GetFileSizeEx(in.h,&actual));
  if(uint64_t(actual.QuadPart)!=size)throw S(L"Source stream changed");
  for(int pass=0;pass<2;pass++){
   if(pass){
    check(FlushFileBuffers(out.h));
    check(SetFilePointerEx(in.h,{},nullptr,FILE_BEGIN));
    check(SetFilePointerEx(out.h,{},nullptr,FILE_BEGIN));
   }
   for(uint64_t left=size;left;){
    gate();
    DWORD n=DWORD(std::min<uint64_t>(left,a.size())),r=0,w=0;
    check(ReadFile(in.h,a.data(),n,&r,nullptr));
    if(r!=n)throw S(L"Short stream read");
    if(!pass){
     check(WriteFile(out.h,a.data(),n,&w,nullptr));
     if(w!=n)throw S(L"Short stream write");
    }else{
     check(ReadFile(out.h,b.data(),n,&w,nullptr));
     if(w!=n||memcmp(a.data(),b.data(),n))throw S(L"Stream verification failed");
    }
    left-=n;
   }
  }
 }
 if(list(src,input)!=extra||list(stage,output)!=extra)throw S(L"Data streams changed before publication");
}
}
