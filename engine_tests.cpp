#include "engine.h"
#include <windows.h>
#include <future>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
namespace fs=std::filesystem;
void expect(bool ok){if(!ok)throw std::runtime_error("Unexpected engine result");}
int main(){
    auto root=fs::temp_directory_path()/("flashcopy-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    expect(fs::create_directory(root));
    auto src=root/"src",dst=root/"dst",file=src/L"\u03c0.bin",out=dst/"src"/file.filename();
    fs::create_directories(src/"empty");
    fs::create_directory(dst);
    std::string data(3000000,'x');
    std::ofstream(file,std::ios::binary)<<data;
    fc::Control control;
    fc::Job j{{src.wstring()},{dst.wstring()}};
    auto run=[&]{return fc::run(j,control,{},[](auto&s){std::cerr<<std::string(s.begin(),s.end())<<std::endl;});};
    j.preview=true;
    expect(run().copied==1&&!fs::exists(out));
    j.preview=false;
    auto interrupted=fc::run(j,control,[&](const fc::Stats&s){if(s.written)control.cancel=true;});
    expect(control.cancel&&!interrupted.copied&&!fs::exists(out)&&fs::exists(file));
    control.cancel=false;
    expect(run().copied==1&&fs::is_directory(dst/"src"/"empty"));
    expect(fs::file_size(out)==data.size());
    expect(run().skipped==1);
    j.conflict=fc::Conflict::Rename;
    expect(run().copied==1);
    j.mode=fc::Mode::Update;
    j.conflict=fc::Conflict::Skip;
    fs::last_write_time(file,fs::last_write_time(out)+std::chrono::seconds(4));
    expect(run().copied==1);
    expect(run().skipped==1);
    j.destinations={src.wstring()};
    expect(run().errors==1);
    j.destinations={dst.wstring()};
    j.mode=fc::Mode::Move;
    j.conflict=fc::Conflict::Replace;
    control.cancel=true;
    expect(!run().copied&&fs::exists(file));
    control.cancel=false;
    expect(run().copied==1&&!fs::exists(file));
    std::string result(data.size(),0);
    std::ifstream(out,std::ios::binary).read(result.data(),result.size());
    expect(result==data);
    for(int n=0;n<40;n++)std::ofstream(src/("file"+std::to_string(n)))<<n;
    j.mode=fc::Mode::Copy;
    j.sha256=true;
    expect(run().copied==40);
    auto single=root/"single.bin",second=root/"second";
    fs::create_directory(second);
    std::ofstream(single,std::ios::binary);
    fc::Job more{{single.native()},{dst.native(),second.native()}};
    more.sha256=true;
    control.pause=true;
    auto paused=std::async(std::launch::async,[&]{return fc::run(more,control);});
    auto waiting=paused.wait_for(std::chrono::milliseconds(90));
    control.pause=false;
    expect(waiting==std::future_status::timeout&&paused.get().copied==2);
    expect(fs::file_size(second/single.filename())==0);
    more.conflict=fc::Conflict::Replace;
    HANDLE lock=CreateFileW(single.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    expect(lock!=INVALID_HANDLE_VALUE);
    auto blocked=fc::run(more,control);
    CloseHandle(lock);
    expect(blocked.errors&&!blocked.copied);
    more.destinations.resize(1);
    bool changed=false;
    auto stale=fc::run(more,control,[&](auto& s){
        if(!s.scanning&&!changed){changed=true;std::ofstream(single)<<"changed";}
    });
    expect(stale.errors==1&&fs::file_size(dst/single.filename())==0);
    auto stream=fs::path(single.native()+L":example");
    if(std::ofstream(stream)<<"extra"){
        more.mode=fc::Mode::Move;
        auto zone=fs::path(single.native()+L":Zone.Identifier");
        std::ofstream(zone,std::ios::binary)<<"[ZoneTransfer]\r\nZoneId=3\r\n";
        fc::Job ads{{single.native()},{second.native()}};
        ads.conflict=fc::Conflict::Replace;ads.sha256=true;
        auto preserved=fc::run(ads,control,{},[](auto& t){std::wcerr<<t<<std::endl;});
        expect(preserved.copied==1&&preserved.errors==0);
        for(auto suffix:{L":Zone.Identifier",L":example"}){
            std::ifstream a(fs::path(single.native()+suffix),std::ios::binary),b(fs::path((second/single.filename()).native()+suffix),std::ios::binary);
            expect(a&&b);
            expect(std::string(std::istreambuf_iterator<char>(a),{})==std::string(std::istreambuf_iterator<char>(b),{}));
        }
        auto refused=fc::run(more,control);
        expect(refused.errors==1&&fs::exists(single)&&fs::file_size(dst/single.filename())==0);
    }
    auto nested=src/"nested"/"level";
    fs::create_directories(nested);
    std::ofstream(nested/"item.txt")<<"content";
    fc::Job fanout{{src.native()},{dst.native(),second.native()}};
    auto result2=fc::run(fanout,control);
    expect(result2.errors==0&&result2.files==82&&result2.copied==42);
    for(auto& to:{dst,second})expect(fs::file_size(to/"src"/"nested"/"level"/"item.txt")==7);
    fanout.extensions=L"*.TXT; .mov";
    fanout.minBytes=7;
    fanout.maxBytes=8;
    fanout.profile=6;
    auto filtered=fc::run(fanout,control);
    expect(filtered.files==2&&filtered.skipped==2&&filtered.filtered==40&&filtered.workers>0);
    auto large=root/"large.bin";
    {
        std::ofstream output(large,std::ios::binary);
        for(int k=0;k<6;k++)output.write(data.data(),data.size());
    }
    fc::Job transfer{{large.native()},{dst.native()}};
    transfer.profile=5;transfer.bufferKiB=1024;
    auto piped=fc::run(transfer,control);
    expect(piped.copied==1&&piped.written==18000000&&piped.verifyNs>0);
    transfer.destinations={second.native()};
    transfer.limitMiB=128;
    auto begin=std::chrono::steady_clock::now();
    auto paced=fc::run(transfer,control);
    expect(paced.copied==1&&std::chrono::steady_clock::now()-begin>std::chrono::milliseconds(110));
    transfer.limitMiB=0;
    auto third=root/"third";fs::create_directory(third);
    transfer.destinations={third.native()};transfer.resume=true;
    auto interruptedLarge=fc::run(transfer,control,[&](auto& s){if(s.written>=2097152)control.cancel=true;});
    expect(control.cancel&&!fs::exists(third/"large.bin")&&interruptedLarge.written>0&&interruptedLarge.written<18000000);
    control.cancel=false;
    auto resumed=fc::run(transfer,control);
    expect(resumed.resumed==interruptedLarge.written&&resumed.written+resumed.resumed==18000000&&resumed.verified==1&&resumed.finalBytes==18000000);
    expect(std::distance(fs::directory_iterator(third),fs::directory_iterator{})==1);
    auto diff=root/"diff";
    std::ofstream(diff)<<"aaa";
    std::ofstream(third/"diff")<<"bbb";
    fc::Job content{{diff.native()},{third.native()}};
    content.conflict=fc::Conflict::Different;
    expect(fc::run(content,control).copied==1);
    expect(fc::run(content,control).skipped==1);
    std::ofstream(diff)<<"ccc";
    content.conflict=fc::Conflict::Incremental;
    expect(fc::run(content,control).copied==1&&fs::exists(third/"diff (2)"));
    fs::remove_all(root);
    std::cout<<"Engine tests passed\n";
}
