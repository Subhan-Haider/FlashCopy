#include "../pipeline.h"
#include <filesystem>
#include <chrono>
#include <stdexcept>
#include <iostream>
#include <fstream>
#include <random>
#include <psapi.h>
using namespace std;
namespace fs=filesystem;
using Clock=chrono::steady_clock;
void require(bool ok){if(!ok)throw runtime_error("I/O failure "+to_string(GetLastError()));}
struct Handle{
 HANDLE h;
 explicit Handle(HANDLE h):h(h){require(h!=INVALID_HANDLE_VALUE);}
 ~Handle(){CloseHandle(h);}
};
uint64_t processTicks(){
 FILETIME a,b,k,u;require(GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u));
 return (uint64_t(k.dwHighDateTime)<<32)+k.dwLowDateTime+(uint64_t(u.dwHighDateTime)<<32)+u.dwLowDateTime;
}
int main(int argc,char** argv){
 try{
  unsigned mib=argc>1?stoul(argv[1]):32;
  if(!mib||mib>1024)return 2;
  auto root=fs::temp_directory_path()/("fc-api-"+to_string(Clock::now().time_since_epoch().count()));
  require(fs::create_directory(root));
  auto src=root/"src.bin",dst=root/"target.bin";
  vector<uint32_t> a(262144),b(a.size());
  mt19937 rng(20);
  {ofstream file(src,ios::binary);
   for(unsigned i=0;i<mib;i++){
    for(auto& word:a)word=rng();
    file.write((char*)a.data(),1<<20);
   }
   file.close();require(bool(file));
  }
  pipeline::Buffers buffers;
  cout<<"trial,method,MiB,copy_ms,flush_ms,compare_ms,cpu_ms,peak_MiB\n";
  const char* names[]={"CopyFile2","CopyFileEx","CopyFileExNoBuffer","Serial","Pipeline"};
  for(int trial=0;trial<5;trial++)for(int i=0;i<5;i++){
   int kind=(trial+i)%5;
   auto start=Clock::now();auto cpu=processTicks();
   if(kind==0){
    COPYFILE2_EXTENDED_PARAMETERS p{};p.dwSize=sizeof p;p.dwCopyFlags=COPY_FILE_FAIL_IF_EXISTS;
    require(SUCCEEDED(CopyFile2(src.c_str(),dst.c_str(),&p)));
   }else if(kind<=2){
    require(CopyFileExW(src.c_str(),dst.c_str(),nullptr,nullptr,nullptr,COPY_FILE_FAIL_IF_EXISTS|(kind==2?COPY_FILE_NO_BUFFERING:0)));
   }else{
    Handle in(CreateFileW(src.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
    Handle out(CreateFileW(dst.c_str(),GENERIC_WRITE|GENERIC_READ,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    pipeline::copy(in.h,out.h,uint64_t(mib)<<20,buffers,1<<20,kind==4,{},{});
   }
   auto copied=Clock::now();
   {Handle out(CreateFileW(dst.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr));require(FlushFileBuffers(out.h));}
   auto flushed=Clock::now();
   require(fs::file_size(src)==fs::file_size(dst));
   {
    ifstream first(src,ios::binary),second(dst,ios::binary);
    for(unsigned n=0;n<mib;n++){
     require(bool(first.read((char*)a.data(),1<<20)));
     require(bool(second.read((char*)b.data(),1<<20)));
     require(a==b);
    }
   }
   auto end=Clock::now();
   auto cpuEnd=processTicks();
   PROCESS_MEMORY_COUNTERS counters{};require(GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters)));
   cout<<trial<<","<<names[kind]<<","<<mib<<","<<chrono::duration<double,milli>(copied-start).count()<<","<<chrono::duration<double,milli>(flushed-copied).count()<<","<<chrono::duration<double,milli>(end-flushed).count()<<","<<(cpuEnd-cpu)/10000.<<","<<counters.PeakWorkingSetSize/1048576.<<endl;
   require(fs::remove(dst));
  }
  fs::remove(src);fs::remove(root);
 }catch(const exception& e){cerr<<e.what()<<endl;return 1;}
 catch(const wstring& s){wcerr<<s<<endl;return 1;}
}
