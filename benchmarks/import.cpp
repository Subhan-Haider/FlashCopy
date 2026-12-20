#include "../mobile.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#include <windows.h>
#include <psapi.h>
using namespace std;
namespace fs=filesystem;
using Clock=chrono::steady_clock;
int main(int argc,char**){
    auto base=fs::temp_directory_path()/("fc-import-"+to_string(Clock::now().time_since_epoch().count()));
    if(!fs::create_directory(base))return 1;
    auto src=base/"media",dst=base/"backup";
    fs::create_directory(src);fs::create_directory(dst);
    string payload(4096,'x');
    for(int i=0;i<10000;++i){
        memcpy(payload.data(),&i,sizeof(i));
        ofstream out(src/(to_string(i)+".bin"),ios::binary);
        if(!out.write(payload.data(),payload.size()))return 2;
    }
    auto start=Clock::now();
    mobile::Items items;
    fc::Control c;
    mobile::scanFolder(src.native(),c,[&](auto& f){items.push_back(f);},{});
    cout<<"scan "<<chrono::duration<double>(Clock::now()-start).count()<<" s\n";
    if(items.size()!=10000||!mobile::safeDestination(src.native(),dst.native()))return 3;
    for(int pass=0;pass<2;++pass){
        start=Clock::now();
        auto result=argc==1?mobile::importFolder(src.native(),items,dst.native(),mobile::Layout::Original,true,c,{},{}):mobile::backup(items,dst.native(),mobile::Layout::Original,true,mobile::folderReader(c),c,{},{});
        double elapsed=chrono::duration<double>(Clock::now()-start).count();
        cout<<result.copied<<" copied, "<<result.skipped<<" skipped, "<<result.errors<<" errors, "<<elapsed<<" s; "
            <<result.written/1048576./elapsed<<" MiB/s written; "<<result.verifyNs/1e9<<" s flush + verify\n";
        if(result.errors||(pass?result.skipped:result.copied)!=10000)return 4;
    }
    for(int i=0;i<10000;++i){
        memcpy(payload.data(),&i,sizeof(i));
        ifstream input(dst/(to_string(i)+".bin"),ios::binary);
        string data(istreambuf_iterator<char>{input},{});
        if(data!=payload)return 5;
    }
    PROCESS_MEMORY_COUNTERS mem{};
    if(GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof(mem)))cout<<"peak working set "<<mem.PeakWorkingSetSize/1048576.<<" MiB\n";
    fs::remove_all(base);
}
