#pragma once
#include <windows.h>
#include <string>
namespace thumbs {
inline constexpr UINT Ready=WM_APP+43;
void start(HWND list);
void stop();
void reset();
bool active();
int image(const std::wstring& fullPath);
void refresh();
}
