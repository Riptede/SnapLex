#include "dictionary.h"
#include <iostream>
#include <winrt/base.h>
int wmain() {
    screen::Words w = {{L"They", {10, 10, 55, 30}, 0},     {L"gave", {65, 10, 110, 30}, 0},
                       {L"up", {120, 10, 145, 30}, 0},     {L"before", {10, 38, 80, 58}, 1},
                       {L"sunset.", {90, 38, 160, 58}, 1}, {L"Exit", {480, 38, 540, 58}, 1}};
    auto s = screen::sentence(w, {80, 20});
    if (s.text != L"They gave up before sunset." || s.focus != 1)
        return 1;
    if (screen::sentence(w, {400, 26}).focus != -1)
        return 2;
    if (screen::sentence(w, {510, 46}).text != L"Exit")
        return 3;
    auto d = dict::lookup(s);
    if (d.word.term != L"give" || d.phrase.term != L"give up" ||
        d.phrase.meanings.find(L"сдава") == std::wstring::npos)
        return 4;
    s.words = {{L"we"}, {L"ran"}, {L"out"}, {L"of"}, {L"time."}};
    s.focus = 2;
    if (dict::lookup(s).phrase.term != L"run out of")
        return 5;
    s.words = {{L"Bank."}};
    s.focus = 0;
    auto bank = dict::lookup(s).word.meanings;
    if (bank.find(L"берег") == bank.npos || bank.find(L"банк") == bank.npos)
        return 6;
    return 0;
}
