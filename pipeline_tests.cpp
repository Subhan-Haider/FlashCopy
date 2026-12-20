#include "pipeline.h"
#include <filesystem>
#include <iostream>
#include <chrono>
#include <random>
#include <algorithm>
#include <string>
#include <stdexcept>

namespace {
using namespace std;
using Clock=chrono::steady_clock;
constexpr unsigned MiB=1u<<20;
void require(bool ok){if(!ok)throw runtime_error("Pipeline check failed");}
struct Temp {
    HANDLE h;
    Temp(const wchar_t* label){
        auto path=filesystem::temp_directory_path()/(wstring(L"FlashCopy-Pipe-")+label+
            to_wstring(GetCurrentProcessId())+L"-"+to_wstring(Clock::now().time_since_epoch().count()));
        h=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                      FILE_FLAG_DELETE_ON_CLOSE|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        require(h!=INVALID_HANDLE_VALUE);
    }
    Temp(const Temp&)=delete;
    ~Temp(){CloseHandle(h);}
    void seek(uint64_t n=0){LARGE_INTEGER x{};x.QuadPart=n;require(SetFilePointerEx(h,x,nullptr,FILE_BEGIN));}
    void truncate(){seek();require(SetEndOfFile(h));}
};
void fill(Temp& file,uint64_t size){
    file.truncate();
    mt19937 rng(559);
    vector<unsigned> block(MiB/4);
    for(auto& x:block)x=rng();
    for(uint64_t done=0;done<size;){
        block[0]=rng();
        DWORD n=DWORD(min<uint64_t>(size-done,MiB)),w=0;
        require(WriteFile(file.h,block.data(),n,&w,nullptr)&&w==n);
        done+=w;
    }
    require(FlushFileBuffers(file.h));
}
void verify(Temp& a,Temp& b,uint64_t size){
    LARGE_INTEGER length{};
    require(GetFileSizeEx(b.h,&length)&&uint64_t(length.QuadPart)==size);
    vector<char> x(MiB),y(MiB);
    a.seek();b.seek();
    while(size){
        DWORD n=DWORD(min<uint64_t>(size,MiB)),r=0,s=0;
        require(ReadFile(a.h,x.data(),n,&r,nullptr)&&r==n);
        require(ReadFile(b.h,y.data(),n,&s,nullptr)&&s==n);
        require(!memcmp(x.data(),y.data(),n));
        size-=n;
    }
}
void tests(){
    Temp src(L"in"),dst(L"out");
    pipeline::Buffers buffers;
    for(bool overlap:{false,true}){
        for(uint64_t size:{0u,1u,65536u,65537u,2*MiB+119}){
            fill(src,size);src.seek();dst.truncate();
            uint64_t progress=0;
            pipeline::copy(src.h,dst.h,size,buffers,65536,overlap,{},[&](DWORD n,uint64_t,uint64_t){progress+=n;});
            require(progress==size);
            verify(src,dst,size);
        }
        auto fails=[&](HANDLE out,uint64_t bytes){
            src.seek();dst.truncate();
            try{pipeline::copy(src.h,out,bytes,buffers,32768,overlap,{},{});}
            catch(const wstring&){return true;}
            return false;
        };
        require(fails(dst.h,3*MiB));
        require(fails(INVALID_HANDLE_VALUE,MiB));
        uint64_t progress=0;
        src.seek();dst.truncate();
        struct Cancel {};
        try{
            pipeline::copy(src.h,dst.h,MiB,buffers,32768,overlap,
                [&]{if(progress)throw Cancel{};},[&](DWORD n,uint64_t,uint64_t){progress+=n;});
            require(false);
        }catch(const Cancel&){}
        require(progress==32768);
        src.seek(progress);dst.seek(progress);
        pipeline::copy(src.h,dst.h,MiB-progress,buffers,32768,overlap,{},{});
        verify(src,dst,MiB);
    }
    cout<<"Pipeline tests passed\n";
}
void bench(){
    Temp src(L"src"),dst(L"dst");
    pipeline::Buffers buffers;
    cout<<"MiB,KiB,serial_ms,overlap_ms\n";
    for(unsigned size:{1u,16u,64u}){
        fill(src,size*MiB);
        for(DWORD block:{256u<<10,MiB,4*MiB}){
            if(block>=size*MiB)continue;
            vector<double> times[2];
            for(int trial=0;trial<6;trial++)for(int k=0;k<2;k++){
                unsigned strategy=(trial+k)%2;
                src.seek();dst.truncate();
                auto begin=Clock::now();
                pipeline::copy(src.h,dst.h,size*MiB,buffers,block,strategy,[]{},[](DWORD,uint64_t,uint64_t){});
                auto ms=chrono::duration<double,milli>(Clock::now()-begin).count();
                if(trial)times[strategy].push_back(ms);
                require(FlushFileBuffers(dst.h));
                verify(src,dst,size*MiB);
            }
            for(auto& t:times)sort(t.begin(),t.end());
            cout<<size<<","<<block/1024<<","<<times[0][2]<<","<<times[1][2]<<endl;
        }
    }
}
}
int main(int argc,char** argv){
    try{
        tests();
        if(argc==2&&std::string(argv[1])=="--bench")bench();
    }catch(const std::wstring& e){std::wcerr<<e;return 1;}
    catch(const std::exception& e){std::cerr<<e.what();return 1;}
}

