#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <functional>
#include <vector>

namespace pipeline {
struct Buffers { std::vector<char> first, second; };
using Gate=std::function<void()>;
using Progress=std::function<void(DWORD,uint64_t,uint64_t)>;
// Independent synchronous handles, at their desired starting offsets. Buffers are
// exclusive to this call. Gate/Progress run on the caller thread and may throw.
void copy(HANDLE source,HANDLE destination,uint64_t bytes,Buffers& buffers,
          DWORD blockSize,bool overlap,Gate gate,Progress progress);
}
