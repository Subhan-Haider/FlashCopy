#include "mobile.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <chrono>
namespace fs=std::filesystem;
using namespace mobile;
void require(bool condition,int line){
    if(!condition)throw std::runtime_error("Failed at line "+std::to_string(line));
}
#define EXPECT(expr) require((expr),__LINE__)
int main(){
    const auto root=fs::temp_directory_path()/("mobile-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    EXPECT(fs::create_directory(root));
    auto src=root/"src",dest=root/"dest";
    fs::create_directories(src/"DCIM");
    fs::create_directory(dest);
    EXPECT(safeDestination(src.native(),dest.native()));
    EXPECT(!safeDestination(src.native(),src.native()));
    EXPECT(!safeDestination(src.native(),(src/"DCIM").native()));
    EXPECT(!safeDestination(src.native(),(src/"missing").native()));
    auto name=L"\u03c0.heic";
    std::string payload(2200000,'x');
    std::ofstream(src/"DCIM"/name,std::ios::binary)<<payload;
    std::ofstream(src/"IMG.MOV")<<"movie";
    std::ofstream(src/"empty.txt");
    fc::Control control;
    Items scan;
    auto log=[](const S& msg){std::wcerr<<msg<<std::endl;};
    scanFolder(src.native()+L"\\",control,[&](auto& item){scan.push_back(item);},log);
    EXPECT(scan.size()==3);
    Items candidates{{L"same",L"a.jpg",1},{L"different",L"b.jpg",1},{L"same",L"c.jpg",1},{L"unique",L"d.jpg",2}};
    int calls=0;
    auto groups=duplicateGroups(candidates,[&](const Item& item,const Sink& sink){
        ++calls;sink({item.id==L"same"?"a":"b",1});
    },control,{},log);
    EXPECT(calls==3&&groups[0]&&groups[0]==groups[2]&&!groups[1]&&!groups[3]);
    auto run=[&](Layout layout=Layout::Original){
        return backup(scan,dest.native(),layout,true,folderReader(control),control,{},log);
    };
    EXPECT(run().copied==3);
    EXPECT(run().skipped==3);
    EXPECT(run(Layout::Category).copied==3);
    EXPECT(fs::exists(dest/"Photos"/"DCIM"/name));
    EXPECT(fs::exists(dest/"Videos"/"IMG.MOV"));
    EXPECT(run(Layout::YearMonth).copied==3);
    std::ofstream(dest/"IMG.MOV")<<"OLD!!";
    EXPECT(run().copied==1);
    EXPECT(fs::exists(dest/"IMG (2).MOV"));
    EXPECT(run().skipped==3);
    std::ofstream(src/"IMG.MOV")<<"changed";
    EXPECT(run().errors==1);
    Reader shortRead=[](const Item&,const Sink& sink){sink({"x",1});};
    Items hostile;
    for(auto s:{L"..\\escape",L"C:\\escape",L"con.txt",L"test:ads",L"dir.\\file",L"\\escape",L"file?bad"})
        hostile.push_back({L"id",s,1});
    EXPECT(backup(hostile,dest.native(),Layout::Original,false,shortRead,control,{},log).errors==hostile.size());
    Items single{{L"test",L"fail.bin",2}};
    EXPECT(backup(single,dest.native(),Layout::Original,false,shortRead,control,{},log).errors==1);
    auto cancelled=backup(single,dest.native(),Layout::Original,false,shortRead,control,[&](auto& s){if(s.written)control.cancel=true;},log);
    EXPECT(control.cancel&&!cancelled.errors&&!cancelled.copied);
    EXPECT(!fs::exists(dest/"fail.bin"));
    for(const auto& path:fs::recursive_directory_iterator(dest))EXPECT(path.path().extension()!=".part");
    fs::remove_all(root);
    std::cout<<"Mobile backup tests passed\n";
}
