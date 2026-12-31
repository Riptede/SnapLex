#pragma once
#include "design.h"

namespace popup {
using namespace art;
enum class Page { Main, Keys, Help };
enum class Item { None, Close, Capture, Launcher, Keys, Start, Help, Consent, Exit, Back, Apply };
struct Target {
    Box box;
    Item item;
};
struct Menu {
    static constexpr int width = 376;
    static constexpr Box input{38, 163, width - 76, 29};
    Page page{Page::Main};
    Item hover{Item::None};
    std::vector<Target> targets;
    bool startup{}, allowed{};
    std::wstring hotkey;
    int height() const {
        if (page == Page::Help)
            return 393;
        if (page == Page::Keys)
            return 295;
        return allowed ? 459 : 407;
    }
    Item hit(int x, int y) const {
        for (auto& [b, id] : targets)
            if (x >= b.x && x < b.right() && y >= b.y && y < b.bottom())
                return id;
        return Item::None;
    }
    bool button(Box b, Item id) {
        targets.push_back({b, id});
        return hover == id;
    }
    void draw(Painter& p) {
        targets.clear();
        p.header(width);
        p.languages(width - 201, 30);
        Box close{width - 48, 14, 32, 32};
        p.fill(close, white, 16, button(close, Item::Close) ? 76 : 35);
        p.symbol(Symbol::Close, close.cx(), close.cy(), white, 19);
        p.fill({0, 60, width, height() - 60}, white, 19);
        if (page == Page::Main)
            home(p);
        else if (page == Page::Keys)
            keys(p);
        else
            help(p);
    }
    void home(Painter& p) {
        Box first{18, 78, width - 36, 56};
        bool hot = button(first, Item::Capture);
        p.gradient(first, hot ? 0x4934bd : purple, hot ? 0x3654dc : 0x4e6bef, 15);
        p.symbol(Symbol::Area, first.x + 25, first.cy(), white, 23);
        int keyWidth = std::clamp(p.width(hotkey, 13, Weight::Medium) + 20, 70, 124);
        Box key{first.right() - keyWidth - 12, first.y + 14, keyWidth, 28};
        p.fill(key, white, 9, 42);
        p.label(hotkey, key.inset(1), 13, white, Weight::Medium, true);
        p.label(L"Перевести с экрана", {first.x + 46, first.y, key.x - first.x - 50, 56}, 15, white,
                Weight::Medium);
        int y = 146;
        auto row = [&](Item id, Symbol icon, const wchar_t* title) {
            Box rowBox{14, y, width - 28, 50};
            bool over = button(rowBox, id);
            if (over)
                p.fill(rowBox, 0xf4f4ff, 12);
            p.fill({25, y + 9, 32, 32}, id == Item::Start ? mint : pale, 10);
            p.symbol(icon, 41, y + 25, id == Item::Start ? green : purple, 18);
            p.label(title, {70, y, width - 142, 50}, 15, ink, Weight::Medium);
            if (id == Item::Start) {
                int x = width - 66;
                p.fill({x, y + 13, 40, 24}, startup ? 0x19aa89 : 0xd4d7e7, 12);
                p.fill({x + (startup ? 19 : 3), y + 16, 18, 18}, white, 9);
            } else
                p.symbol(Symbol::Next, width - 37, y + 25, over ? purple : muted, 17);
            y += 52;
        };
        row(Item::Launcher, Symbol::History, L"История и переводчики");
        row(Item::Keys, Symbol::Keys, L"Сочетание клавиш");
        row(Item::Start, Symbol::Power, L"Запускать с Windows");
        if (allowed)
            row(Item::Consent, Symbol::Shield, L"Сбросить все разрешения");
        row(Item::Help, Symbol::Info, L"Как пользоваться");
        p.fill({22, y + 2, width - 44, 1}, line);
        bool leave = button({14, y + 7, width - 28, 40}, Item::Exit);
        if (leave)
            p.fill({14, y + 7, width - 28, 40}, 0xffeff3, 11);
        auto c = leave ? 0xb92d51 : muted;
        p.symbol(Symbol::Leave, 41, y + 27, c, 18);
        p.label(L"Выйти из приложения", {70, y + 7, width - 84, 40}, 14, c, Weight::Medium);
    }
    void keys(Painter& p) {
        p.label(L"Сочетание клавиш", {22, 75, width - 44, 32}, 21, ink, Weight::Bold);
        p.label(L"Нажмите клавиши с Ctrl, Alt или Shift.", {22, 110, width - 44, 25}, 15, muted);
        p.border({22, 148, width - 44, 55}, 0xbeb9fa, 12, 1.5f);
        Box back{22, 231, 128, 43}, apply{161, 231, width - 183, 43};
        p.button(back, L"Отмена", false, button(back, Item::Back));
        p.button(apply, L"Сохранить", true, button(apply, Item::Apply), Symbol::Check);
    }
    void help(Painter& p) {
        p.label(L"Как пользоваться", {22, 74, width - 44, 32}, 21, ink, Weight::Bold);
        int y = 115;
        auto row = [&](const wchar_t* name, const std::wstring& key) {
            p.label(name, {23, y, 185, 33}, 15, ink, Weight::Medium);
            int w = std::min(136, p.width(key, 13, Weight::Medium) + 21);
            p.fill({width - 23 - w, y + 3, w, 27}, pale, 8);
            p.label(key, {width - 23 - w, y + 3, w, 27}, 13, purple, Weight::Medium, true);
            y += 36;
        };
        row(L"Снимок экрана", hotkey);
        row(L"Слово или выражение", L"Клик");
        row(L"Предложение", L"Двойной клик");
        row(L"Фрагмент текста", L"Выделение");
        row(L"Копировать перевод", L"Ctrl + C");
        row(L"Закрыть снимок", L"Esc");
        Box back{22, 341, 126, 34};
        p.button(back, L"Назад", false, button(back, Item::Back), Symbol::Back);
    }
};
} // namespace popup
