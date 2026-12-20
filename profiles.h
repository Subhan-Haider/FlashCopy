#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <cstdint>

namespace profiles {
struct Form {
    std::array<uint32_t,4> options{};
    std::wstring source,destination;
};
// A profile is inert. Loading one only populates the form and never starts work.
inline bool save(const std::filesystem::path& path,const Form& form){
    if(form.source.size()>1000000||form.destination.size()>1000000)return false;
    std::ofstream out(path,std::ios::binary);
    out.write("FCP1",4);
    out.write(reinterpret_cast<const char*>(form.options.data()),16);
    for(auto p:{&form.source,&form.destination}){
        uint32_t n=uint32_t(p->size());
        out.write(reinterpret_cast<const char*>(&n),4);
        out.write(reinterpret_cast<const char*>(p->data()),n*sizeof(wchar_t));
    }
    out.close();return bool(out);
}
inline bool load(const std::filesystem::path& path,Form& form){
    std::ifstream in(path,std::ios::binary);
    char tag[4];
    if(!in.read(tag,4)||std::string(tag,4)!="FCP1")return false;
    Form temp;
    auto& v=temp.options;
    if(!in.read(reinterpret_cast<char*>(v.data()),16)||v[0]>2||v[1]>4||v[2]>5||v[3]>2)return false;
    if((v[0]==2&&v[1]!=2)||(v[0]&&v[3]==1))return false;
    for(auto p:{&temp.source,&temp.destination}){
        uint32_t n;
        if(!in.read(reinterpret_cast<char*>(&n),4)||n>1000000)return false;
        p->resize(n);
        if(!in.read(reinterpret_cast<char*>(p->data()),n*sizeof(wchar_t))||p->find(L'\0')!=p->npos)return false;
    }
    if(in.peek()!=EOF)return false;
    form=std::move(temp);return true;
}
}
