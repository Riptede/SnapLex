#pragma once
#include "selection.h"
#include "translate.h"
namespace dict {
struct Entry {
    std::wstring term, meanings;
    int begin{}, end{};
};
struct Result {
    Entry word, phrase;
};
Result lookup(const screen::Selection& selection, const translate::Pair& pair = {});
} // namespace dict
