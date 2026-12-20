#pragma once
#include <windows.h>
#include "mobile.h"
namespace thumbs {
inline constexpr UINT Ready=WM_APP+43;
using ReaderFactory=std::function<mobile::Reader(fc::Control&)>;
void start(HWND list,ReaderFactory source={});
void stop();
void reset();
bool active();
int image(const mobile::Item& item);
void refresh();
}
