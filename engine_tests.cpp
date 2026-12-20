#include "engine.h"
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
    fs::remove_all(root);
    std::cout<<"Engine tests passed\n";
}


