#pragma once
#include "engine.h"
#include <span>
namespace mobile {
using S=std::wstring;
struct Device { S id,name,details; };
struct Item { S id,relative; uint64_t size=0; uint64_t filetime=0; }; // Windows UTC FILETIME, relative includes filename
using Items=std::vector<Item>;
using Emit=std::function<void(const Item&)>;
using Sink=std::function<void(std::span<const char>)>;
using Reader=std::function<void(const Item&,const Sink&)>;
using Log=std::function<void(const S&)>;
using Progress=std::function<void(const fc::Stats&)>;
std::vector<Device> devices();
void scanWpd(const Device&,fc::Control&,Emit,Log);
Reader wpdReader(const Device&,fc::Control&);
Reader wpdPreviewReader(const Device&,fc::Control&);
void scanFolder(const S&,fc::Control&,Emit,Log);
bool safeDestination(const S& sourceFolder,const S& existingDestination);
Reader folderReader(fc::Control&);
std::vector<unsigned> duplicateGroups(const Items&,Reader,fc::Control&,Progress,Log);
S category(const Item&); // Photos, Videos, Documents, Music, Other
enum class Layout { Original, Category, YearMonth };
fc::Stats backup(const Items&,const S& existingDestination,Layout,bool incremental,Reader,fc::Control&,Progress,Log);
// Throw std::runtime_error or S on fatal errors. WPD calls from COM MTA thread.
}
namespace mobile {
fc::Stats importFolder(const S& sourceFolder,const Items&,const S& destination,Layout,bool incremental,fc::Control&,Progress,Log);
}
