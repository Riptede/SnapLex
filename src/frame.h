#pragma once
#include <windows.h>
#include <vector>
namespace screen {
struct Frame {
    RECT bounds{};
    std::vector<unsigned char> pixels;
    int width() const { return bounds.right - bounds.left; }
    int height() const { return bounds.bottom - bounds.top; }
    RECT local() const { return {0, 0, width(), height()}; }
};
// Optional window is used by the synthetic capture test.
Frame capture(HWND window = nullptr);
} // namespace screen
