#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace fc {
enum class Mode {Copy,Move,Update};
enum class Conflict {Skip,Rename,Replace,Different,Incremental};
struct Job {
    std::vector<std::wstring> sources,destinations;
    Mode mode=Mode::Copy;
    Conflict conflict=Conflict::Skip;
    bool verify=true;
    unsigned workers=0;
    bool preview=false;
    bool sha256=false;
    unsigned profile=0,limitMiB=0,bufferKiB=0;
    uint64_t minBytes=0,maxBytes=0;
    std::wstring extensions;
    bool resume=false;
    using Pair=std::pair<std::wstring,std::wstring>;
    std::vector<Pair> retryOnly;
    std::function<void(const Pair&)> onFailure;
};
struct Control { std::atomic_bool pause{},cancel{}; };
struct Stats {
    uint64_t written=0,total=0,done=0,files=0,copied=0,skipped=0,errors=0;
    uint64_t readNs=0,writeNs=0,verifyNs=0;
    std::wstring current;
    bool scanning=true;
    unsigned workers=0;
    std::wstring strategy;
    uint64_t filtered=0,verified=0,finalBytes=0,resumed=0,readBytes=0;
    unsigned active=0;
};
Stats run(const Job&,Control&,std::function<void(const Stats&)> progress={},std::function<void(const std::wstring&)> log={});
}
