#include "storage.h"
#include <windows.h>
#include <winioctl.h>
#include <sstream>
#include <iomanip>
#include <cstring>

namespace {
struct QueryHandle {
    HANDLE h;
    ~QueryHandle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    template<class T> bool read(STORAGE_PROPERTY_ID id, T& value) const {
        STORAGE_PROPERTY_QUERY q{};
        q.PropertyId = id;
        BYTE buffer[4096]{};
        DWORD bytes{};
        if (!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q,
                             buffer, sizeof buffer, &bytes, nullptr) || bytes < sizeof value)
            return false;
        std::memcpy(&value, buffer, sizeof value);
        return value.Size >= sizeof value;
    }
};

const wchar_t* bus(STORAGE_BUS_TYPE type) {
    switch (type) {
        case BusTypeNvme: return L"NVMe";
        case BusTypeSata: return L"SATA";
        case BusTypeUsb: return L"USB";
        case BusTypeScsi: return L"SCSI";
        case BusTypeRAID: return L"RAID";
        case BusTypeVirtual: return L"Virtual";
        case BusTypeSas: return L"SAS";
        default: return L"Other bus";
    }
}

void details(std::wostream& out, wchar_t letter) {
    wchar_t path[] = L"\\\\.\\C:";
    path[4] = letter;
    QueryHandle volume{CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, OPEN_EXISTING, 0, nullptr)};
    DWORD bytes{};
    VOLUME_DISK_EXTENTS extents{};
    if (volume.h == INVALID_HANDLE_VALUE ||
        !DeviceIoControl(volume.h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0,
                         &extents, sizeof extents, &bytes, nullptr) ||
        bytes < sizeof extents || extents.NumberOfDiskExtents != 1) {
        out << L"Disk mapping unavailable";
        return;
    }
    auto number = extents.Extents[0].DiskNumber;
    out << L"Disk " << number;
    auto device = L"\\\\.\\PhysicalDrive" + std::to_wstring(number);
    QueryHandle disk{CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, 0, nullptr)};
    if (disk.h == INVALID_HANDLE_VALUE) {
        out << L"  |  Details unavailable";
        return;
    }
    STORAGE_DEVICE_DESCRIPTOR desc{};
    if (disk.read(StorageDeviceProperty, desc)) out << L"  |  " << bus(desc.BusType);
    DEVICE_SEEK_PENALTY_DESCRIPTOR penalty{};
    if (disk.read(StorageDeviceSeekPenaltyProperty, penalty))
        out << (penalty.IncursSeekPenalty ? L"  |  Seek penalty" : L"  |  No seek penalty");
    STORAGE_TEMPERATURE_DATA_DESCRIPTOR temp{};
    if (disk.read(StorageDeviceTemperatureProperty, temp) && temp.InfoCount &&
        WORD(temp.TemperatureInfo[0].Temperature) != STORAGE_TEMPERATURE_VALUE_NOT_REPORTED) {
        auto t = temp.TemperatureInfo[0].Temperature;
        out << L"  |  " << t << L"\u00b0C";
        if (temp.WarningTemperature > 0 && t >= temp.WarningTemperature)
            out << L" (device warning threshold reached)";
    } else out << L"  |  Temperature unavailable";
}

struct ErrorMode {
    DWORD previous{};
    BOOL changed = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previous);
    ~ErrorMode() { if (changed) SetThreadErrorMode(previous, nullptr); }
};
}

std::wstring diskReport(std::vector<DriveRow>* rows) {
    if (rows) rows->clear();
    ErrorMode mode;
    std::wostringstream out;
    out << std::fixed << std::setprecision(2);
    auto mask = GetLogicalDrives();
    if (!mask) return L"Cannot list drives. Windows error " + std::to_wstring(GetLastError());
    for (int i = 0; i < 26; ++i) {
        if (!(mask & (1u << i))) continue;
        wchar_t root[] = L"A:\\";
        root[0] += i;
        UINT kind = GetDriveTypeW(root);
        if (kind != DRIVE_FIXED && kind != DRIVE_REMOVABLE) continue;
        DriveRow row;
        row.root = root;
        row.type = kind == DRIVE_FIXED ? L"Fixed" : L"Removable";
        wchar_t fs[64]{};
        if (GetVolumeInformationW(root, nullptr, 0, nullptr, nullptr, nullptr, fs, 64))
            row.type += std::wstring(L"  ·  ") + fs;
        ULARGE_INTEGER available{}, total{};
        if (GetDiskFreeSpaceExW(root, &available, &total, nullptr)) {
            constexpr double gib = 1073741824.0;
            std::wostringstream capacity, hardware;
            capacity << std::fixed << std::setprecision(2) << available.QuadPart/gib
                     << L" GiB available of " << total.QuadPart/gib << L" GiB";
            row.capacity = capacity.str();
            if (total.QuadPart && available.QuadPart <= total.QuadPart)
                row.usedPercent = int(100.5 - 100.0 * available.QuadPart / total.QuadPart);
            details(hardware, root[0]);
            row.hardware = hardware.str();
        } else {
            auto error = GetLastError();
            row.capacity = L"Capacity unavailable (error " + std::to_wstring(error) + L")";
        }
        out << row.root << L"    " << row.type << L"  |  " << row.capacity;
        if (!row.hardware.empty()) out << L"\r\n" << row.hardware;
        if (rows) rows->push_back(row);
        out << L"\r\n\r\n";
    }
    out << L"Local drive letters only. Temperature is a sensor reading, not a health test.";
    return out.str();
}
#ifdef FLASHCOPY_STORAGE_TEST
#include <iostream>
int main() {
    auto report = diskReport();
    std::wcout << report << std::endl;
    return report.find(L"GiB available") == std::wstring::npos;
}
#endif
