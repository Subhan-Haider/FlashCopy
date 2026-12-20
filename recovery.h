#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <functional>
#include <cstdint>

namespace recovery {
class Stage {
    HANDLE receipt=INVALID_HANDLE_VALUE;
public:
    HANDLE h=INVALID_HANDLE_VALUE;
    uint64_t offset=0;
    Stage(HANDLE source,const std::filesystem::path& target,uint64_t size,
          const std::function<void()>& gate);
    ~Stage();
    Stage(const Stage&)=delete;
    Stage& operator=(const Stage&)=delete;
    // Only call once the data handle has successfully been published.
    void published() noexcept;
};
}
