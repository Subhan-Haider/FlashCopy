#include "benchmark.h"
#include <windows.h>
#include <objbase.h>
#include <string>
#include <vector>
#include <chrono>
#include <atomic>
#include <random>
using namespace std;
wstring benchmark(wstring dir,int count,atomic_bool& cancel,BenchmarkRates* rates){
 if(rates)*rates={};
 BenchmarkRates measured;
 GUID guid;
 if(FAILED(CoCreateGuid(&guid)))return L"Could not create test ID.";
 wchar_t id[50];StringFromGUID2(guid,id,50);
 auto path=dir+L"\\FlashCopy-"+id+L".tmp";
 ULARGE_INTEGER free{};
 if(!GetDiskFreeSpaceExW(dir.c_str(),&free,nullptr,nullptr)||free.QuadPart<((count+128ull)<<20))return L"Insufficient or unknown free space.";
 constexpr DWORD block=1<<20;
 vector<unsigned> buf(block/4);
 mt19937 gen(17); for(auto& b:buf)b=gen();
 struct File{HANDLE h;~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
 File f{CreateFileW(path.c_str(),GENERIC_WRITE|GENERIC_READ|DELETE,0,nullptr,CREATE_NEW,FILE_FLAG_DELETE_ON_CLOSE|FILE_FLAG_WRITE_THROUGH,nullptr)};
 if(f.h==INVALID_HANDLE_VALUE)return L"Cannot create test file. Windows error "+to_wstring(GetLastError());
 wstring result=to_wstring(count)+L" MiB  •  Buffered I/O\r\n";
 for(bool read:{false,true}){
  LARGE_INTEGER zero{};
  if(!SetFilePointerEx(f.h,zero,nullptr,FILE_BEGIN))return L"Seek failed.";
  auto start=chrono::steady_clock::now();
  for(int i=0;i<count;i++){
   if(cancel)return L"Test cancelled.";
   DWORD bytes=0;
   if(!read)buf[0]=i;
   BOOL ok=read?ReadFile(f.h,buf.data(),block,&bytes,nullptr):WriteFile(f.h,buf.data(),block,&bytes,nullptr);
   if(!ok||bytes!=block||buf[0]!=unsigned(i))return L"Benchmark I/O failed.";
  }
  if(!read&&!FlushFileBuffers(f.h))return L"Flush failed.";
  double elapsed=chrono::duration<double>(chrono::steady_clock::now()-start).count();
  int speed=int(count/elapsed);
  (read?measured.read:measured.write)=speed;
  result+=(read?L"Sequential read (may be cached)    ":L"Sequential write through    ")+to_wstring(speed)+L" MiB/s\r\n";
 }
 if(rates)*rates=measured;
 return result;
}
