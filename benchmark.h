#pragma once
#include <atomic>
#include <string>

struct BenchmarkRates {
    int write = -1;
    int read = -1;
};
std::wstring benchmark(std::wstring folder, int count, std::atomic_bool& cancel,
                       BenchmarkRates* rates = nullptr);
