#pragma once
#include "ocr.h"
#include "frame.h"
namespace screen {
struct Selection {
    Words words;
    int focus{-1};
    std::wstring text;
};
Selection sentence(const Words&, POINT);
Selection selectWord(const Frame&, POINT, Words& cache, RECT& known);
Selection selectRegion(const Frame&, RECT);
} // namespace screen
