#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace fc {
enum class Mode {Copy,Move,Update};
enum class Conflict {Skip,Rename,Replace};
struct Job {
    std::vector<std::wstring> sources,destinations;
    Mode mode=Mode::Copy;
    Conflict conflict=Conflict::Skip;
    bool verify=true;
    unsigned workers=0;
    bool preview=false;
    bool sha256=false;
};
struct Control { std::atomic_bool pause{},cancel{}; };
struct Stats {
    uint64_t written=0,total=0,done=0,files=0,copied=0,skipped=0,errors=0;
    std::wstring current;
    bool scanning=true;
};
Stats run(const Job&,Control&,std::function<void(const Stats&)> progress={},std::function<void(const std::wstring&)> log={});
}


