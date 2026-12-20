#include "recovery.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <vector>
#include <stdexcept>

namespace fs=std::filesystem;
void expect(bool ok){if(!ok)throw std::runtime_error("recovery assertion failed");}
int main(){
    const auto folder=fs::temp_directory_path()/("fc-recovery-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    expect(fs::create_directory(folder));
    auto src=folder/"source.bin",target=folder/"target.bin";
    std::string content(3*1024*1024+17,'a');
    content.back()='z';
    std::ofstream(src,std::ios::binary)<<content;
    auto source=CreateFileW(src.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    expect(source!=INVALID_HANDLE_VALUE);
    const DWORD split=1523478;
    DWORD n=0;
    auto gate=[]{};
    {
        recovery::Stage stage(source,target,content.size(),gate);
        expect(stage.offset==0);
        expect(WriteFile(stage.h,content.data(),split,&n,nullptr)&&n==split);
    }
    fs::path partial,receipt;
    for(const auto& entry:fs::directory_iterator(folder)){
        if(entry.path().extension()==".resume")partial=entry.path();
        if(entry.path().extension()==".receipt")receipt=entry.path();
    }
    expect(fs::file_size(partial)==split&&!fs::exists(target));
    try{
        int calls=0;
        recovery::Stage stage(source,target,content.size(),[&]{if(++calls==3)throw 55;});
        expect(false);
    }catch(int x){expect(x==55);}
    auto rejected=[&]{
        try{recovery::Stage stage(source,target,content.size(),gate);}
        catch(const std::wstring&){return true;}
        return false;
    };
    auto toggle=[](const fs::path& p){
        std::fstream f(p,std::ios::in|std::ios::out|std::ios::binary);
        char c;
        expect(bool(f.read(&c,1)));
        f.seekp(0);f.put(c^1);
        expect(bool(f));
    };
    toggle(partial);expect(rejected());toggle(partial);
    toggle(receipt);expect(rejected());toggle(receipt);
    {
        recovery::Stage stage(source,target,content.size(),gate);
        expect(stage.offset==split);
        std::vector<char> rest(content.size()-split);
        expect(ReadFile(source,rest.data(),DWORD(rest.size()),&n,nullptr)&&n==rest.size());
        expect(WriteFile(stage.h,rest.data(),n,&n,nullptr)&&n==rest.size());
    }
    {
        recovery::Stage stage(source,target,content.size(),gate);
        expect(stage.offset==content.size());
        stage.published();
    }
    expect(!fs::exists(receipt));
    expect(rejected()&&fs::file_size(partial)==content.size());
    expect(!fs::exists(target));
    CloseHandle(source);
    fs::remove_all(folder);
    std::cout<<"Checkpoint checks passed\n";
}
