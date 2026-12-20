#pragma once
#include <string>
#include <vector>

struct DriveRow {
    std::wstring root, type, capacity, hardware;
    int usedPercent = -1;
};
std::wstring diskReport(std::vector<DriveRow>* rows = nullptr);
