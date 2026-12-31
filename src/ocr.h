#pragma once
#include <windows.h>
#include <vector>
#include <string>
namespace screen {
struct Word {
    std::wstring text;
    RECT box{};
    int line{};
};
using Words = std::vector<Word>;
// Pixels are top-down BGRA. Returned rectangles are in monitor-local pixels.
Words recognize(const unsigned char* pixels, int stride, RECT region, int zoom = 1, bool enhance = false);
} // namespace screen
