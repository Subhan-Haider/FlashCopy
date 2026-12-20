#include "engine.h"
#include <chrono>
#include <thread>
#include <sstream>

std::wstring preview(const fc::Job& input, std::atomic_bool& cancel) {
    auto plan = input;
    plan.preview = true;
    plan.workers = 1;
    fc::Control control;
    control.cancel = cancel.load();
    std::jthread watcher([&](std::stop_token stop) {
        while (!stop.stop_requested() && !cancel.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(35));
        if (cancel.load()) control.cancel = true;
    });

    std::wstring lines;
    unsigned count = 0;
    bool truncated = false;
    auto stats = fc::run(plan, control, {}, [&](const std::wstring& entry) {
        if (truncated || count >= 100 || lines.size() + entry.size() > 25000) {
            truncated = true;
            return;
        }
        ++count;
        lines += entry + L"\r\n";
    });
    std::wostringstream out;
    if (cancel.load()) out << L"Preview cancelled. Counts are partial.\r\n";
    out << (plan.mode == fc::Mode::Move ? L"Planned moves" : L"Planned writes")
        << L"  " << stats.copied << L"    Skipped  " << stats.skipped
        << L"    Filtered  " <<stats.filtered<< L"    Errors  " << stats.errors << L"\r\n"
        << L"No files changed. Access, available space and stream preservation are unchecked.\r\n"
        << L"Paths may change before transfer. Empty directories are omitted.\r\n\r\n"
        << lines;
    if (truncated) out << L"Additional entries omitted.\r\n";
    return out.str();
}

#ifdef FLASHCOPY_PREVIEW_TEST
#include <filesystem>
#include <fstream>
#include <cassert>
#include <iostream>
int main() {
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() /
        ("fc-preview-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    auto src = root/"src", dst = root/"dst";
    fs::create_directory(src);
    fs::create_directory(dst);
    std::ofstream(src/"a.txt") << "keep";
    fc::Job job{{src.native()}, {dst.native()}, fc::Mode::Move};
    std::atomic_bool stop{};
    auto first = preview(job, stop);
    std::wcout << first << std::endl;
    assert(first.find(L"Planned moves  1") != std::wstring::npos);
    assert(fs::is_empty(dst) && fs::file_size(src/"a.txt")==4);
    fs::create_directory(dst/"src");
    std::ofstream(dst/"src"/"a.txt") << "old";
    assert(preview(job, stop).find(L"Skipped  1") != std::wstring::npos);
    job.conflict = fc::Conflict::Rename;
    assert(preview(job, stop).find(L"a (2).txt") != std::wstring::npos);
    assert(!fs::exists(dst/"src"/"a (2).txt"));
    job.conflict = fc::Conflict::Replace;
    assert(preview(job, stop).find(L"Planned moves  1") != std::wstring::npos);
    assert(fs::file_size(dst/"src"/"a.txt")==3 && fs::file_size(src/"a.txt")==4);
    stop = true;
    assert(preview(job, stop).find(L"cancelled") != std::wstring::npos);
    fs::remove_all(root);
}
#endif
