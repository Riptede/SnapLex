#pragma once
#include "design.h"
#include "jobs.h"
#include <vector>

namespace overlay {
using namespace art;
enum class Action {
    None,
    Close,
    Toggle,
    Translate,
    Copy,
    CopyOriginal,
    CopyFirst,
    CopySecond,
    CopyThird,
    More,
    BackToWord,
    Accept,
    Cancel,
    Scroll
};
enum class Panel { Empty, Reading, Local, Confirm, Waiting, Translated, Error };
struct Button {
    RECT bounds;
    Action action;
};
struct Variant {
    profile::Engine engine{};
    std::wstring text, error;
    bool pending() const { return text.empty() && error.empty(); }
};
struct Cards {
    Runtime drawing;
    std::shared_ptr<screen::Frame> frame;
    int dpi = 96, scroll{}, maxScroll{};
    POINT start{}, end{}, anchor{}, cursor{};
    bool dragging = false, phrase = false, hiddenHint = false, expanded = false;
    Action copied = Action::None;
    RECT card{}, selection{}, scrollTrack{};
    int thumbHeight = 0;
    Panel panel{Panel::Empty};
    profile::Engine engine{profile::Engine::Memory};
    screen::Reply result;
    std::vector<Variant> variants, wordResults;
    std::wstring wordText, notice;
    bool wordRequest = false, phrasesEnabled = true;
    const std::wstring& original() const { return wordRequest ? wordText : result.selection.text; }
    bool showWords() const { return !phrase && !wordResults.empty(); }
    std::vector<Button> buttons;
    float scale = 1;
    int px(int n) const { return int(std::lround(n * scale)); }
    const dict::Entry& entry() const { return phrase ? result.entries.phrase : result.entries.word; }
    RECT rectangle() const {
        return {std::min(start.x, end.x), std::min(start.y, end.y), std::max(start.x, end.x),
                std::max(start.y, end.y)};
    }
    Action hit(POINT p) const {
        for (auto& b : buttons)
            if (PtInRect(&b.bounds, p))
                return b.action;
        return Action::None;
    }
    bool control(Box b, Action action) {
        RECT r{card.left + px(b.x), card.top + px(b.y), card.left + px(b.right()),
               card.top + px(b.bottom())};
        buttons.push_back({r, action});
        return PtInRect(&r, cursor);
    }
    std::wstring copyText(Action action) const {
        if (action == Action::CopyOriginal)
            return original();
        if (action >= Action::CopyFirst && action <= Action::CopyThird) {
            const auto& items = panel == Panel::Local ? wordResults : variants;
            auto index = size_t(action) - size_t(Action::CopyFirst);
            return index < items.size() ? items[index].text : L"";
        }
        if (panel == Panel::Local)
            return entry().meanings;
        return panel == Panel::Translated ? result.translated : L"";
    }
    void command(Painter& p, Box b, const std::wstring& text, Action action, bool primary,
                 Symbol icon = Symbol::None, bool trailing = false) {
        bool marked = action == copied;
        p.button(b, marked ? L"Скопировано" : text, primary, control(b, action),
                 marked ? Symbol::Check : icon, trailing);
    }
    void copyIcon(Painter& p, Box b, Action action, bool tinted, Box viewport) {
        // The painter is already scrolled, but hit testing uses card coordinates.
        int y = b.y + viewport.y - scroll;
        int top = std::max(y, viewport.y);
        int bottom = std::min(y + b.h, viewport.bottom());
        bool hover = top < bottom && control({b.x, top, b.w, bottom - top}, action);
        if (hover)
            p.fill(b, tinted ? 0xd0f0e7 : pale, 10);
        auto done = action == copied;
        p.symbol(done ? Symbol::Check : Symbol::Copy, b.cx(), b.cy(), done || tinted ? green : purple, 17);
    }
    // Merge adjacent words on each line so the selection reads like a single highlight.
    std::vector<RECT> regions() const {
        if (dragging)
            return {rectangle()};
        if (panel == Panel::Empty)
            return {};
        if (!IsRectEmpty(&selection))
            return {selection};
        auto& words = result.selection.words;
        int lo = 0, hi = int(words.size());
        if (panel == Panel::Local || (!result.entries.word.term.empty() && panel != Panel::Translated)) {
            lo = entry().begin;
            hi = entry().end;
        }
        std::vector<RECT> spans;
        for (int i = lo; i < hi; ++i) {
            auto& w = words[i];
            if (i > lo && w.line == words[i - 1].line && w.box.left - spans.back().right < px(28))
                UnionRect(&spans.back(), &spans.back(), &w.box);
            else
                spans.push_back(w.box);
        }
        return spans;
    }
    void outline(Painter& p, RECT b, bool area) {
        int gap = area ? 0 : px(4);
        Box r{int(b.left) - gap, int(b.top) - gap, int(b.right - b.left) + 2 * gap,
              int(b.bottom - b.top) + 2 * gap};
        if (r.w < 2 || r.h < 2)
            return;
        p.fill(r, area ? 0x6961ef : 0x7465ff, px(5), area ? 18 : 36);
        p.border(r, white, px(5), 3.2f * scale, 190);
        p.border(r, purple, px(5), 1.55f * scale);
        if (area)
            for (int x : {r.x, r.right()})
                for (int y : {r.y, r.bottom()}) {
                    Box h{x - px(4), y - px(4), px(8), px(8)};
                    p.fill(h, white, px(3));
                    p.border(h, purple, px(3), 1.6f * scale);
                }
    }
    // Coordinates for painting are in DIPs. Hit testing and screenshot data stay in physical pixels.
    void place(int width, int height, const std::vector<RECT>& spans) {
        int w = px(width), h = px(height), margin = px(14), gap = px(16);
        int lastX = std::max(margin, frame->width() - w - margin),
            lastY = std::max(margin, frame->height() - h - margin);
        RECT target{anchor.x, anchor.y, anchor.x + 1, anchor.y + 1};
        if (!spans.empty()) {
            target = spans.front();
            for (auto r : spans)
                UnionRect(&target, &target, &r);
        }
        int x = std::clamp<int>(anchor.x - px(26), margin, lastX), y = target.bottom + gap;
        if (y > lastY) {
            if (target.top - gap - h >= margin)
                y = target.top - gap - h;
            else {
                if (target.right + gap <= lastX)
                    x = target.right + gap;
                else if (target.left - w - gap >= margin)
                    x = target.left - w - gap;
                else
                    x = anchor.x > frame->width() / 2 ? margin : lastX;
                y = std::clamp<int>(anchor.y - h / 3, margin, lastY);
            }
        }
        card = {x, y, x + w, y + h};
    }
    void tabs(Painter& p, Box track) {
        p.fill(track, 0xf1f1fb, 11);
        Box a{track.x + 3, track.y + 3, 62, track.h - 6};
        Box b{a.right(), a.y, track.w - 68, a.h};
        bool hovered = control(phrase ? a : b, Action::Toggle);
        if (hovered)
            p.fill(phrase ? a : b, 0xe4e3fa, 9);
        auto selected = phrase ? b : a;
        p.fill(selected, white, 9);
        p.border(selected, 0xe4e3f6, 9);
        p.label(L"Слово", a, 13, phrase ? muted : purple, Weight::Medium, true);
        p.label(L"Выражение", b, 13, phrase ? purple : muted, Weight::Medium, true);
    }
    static std::vector<std::wstring> meanings(const std::wstring& source) {
        std::vector<std::wstring> list;
        for (size_t pos = 0; pos < source.size();) {
            auto next = source.find(L'\n', pos);
            if (next > pos)
                list.push_back(source.substr(pos, next - pos));
            if (next == source.npos)
                break;
            pos = next + 1;
        }
        return list;
    }
    static constexpr int W = 414, pad = 22, headerH = 60;
    static constexpr int inner = W - 2 * pad;
    int senses(Painter& p, const std::vector<std::wstring>& rows, bool paint) const {
        if (rows.empty()) {
            std::wstring message = L"В словаре пока нет этой статьи.";
            if (phrasesEnabled)
                message += L" Можно перевести предложение целиком.";
            int h = p.measure(message, 16, inner - 6);
            if (paint)
                p.paragraphs(message, {pad, 0, inner - 6, h}, 16, muted);
            return h;
        }
        int y = 0;
        int count = expanded || rows.size() <= 4 ? int(rows.size()) : 3;
        for (int i = 0; i < count; ++i) {
            int h = std::max(23, p.measure(rows[i], 16, inner - 40));
            if (paint) {
                p.fill({pad, y, 23, 23}, mint, 9);
                p.label(std::to_wstring(i + 1), {pad, y - 1, 23, 24}, 12, green, Weight::Medium, true);
                p.paragraphs(rows[i], {pad + 34, y, inner - 40, h}, 16, textColor);
            }
            y += h + 10;
        }
        return y - 10;
    }
    int alternatives(Painter& p, const std::vector<Variant>& items, int y, Box viewport, bool compact) {
        for (size_t i = 0; i < items.size(); ++i) {
            auto& item = items[i];
            bool ok = !item.text.empty();
            auto title = profile::name(item.engine);
            std::wstring value = ok ? item.text : item.pending() ? L"Перевод…" : item.error;
            int size = ok ? (compact ? 17 : 18) : 14;
            auto weight = ok ? Weight::Medium : Weight::Normal;
            int th = p.measure(value, size, inner - 32, weight);
            if (viewport.h) {
                p.fill({pad - 3, y, inner + 6, th + 49}, ok ? mint : 0xf5f5fc, 13);
                p.label(title, {pad + 13, y + 6, inner - 62, 23}, 13, ok ? green : muted, Weight::Medium);
                if (ok)
                    copyIcon(p, {W - pad - 38, y + 3, 31, 30}, Action(int(Action::CopyFirst) + int(i)),
                             true, viewport);
                p.paragraphs(value, {pad + 13, y + 32, inner - 32, th}, size,
                             ok               ? ink
                             : item.pending() ? muted
                                              : 0xa53150,
                             weight);
            }
            y += th + 58;
        }
        return y;
    }
    int dictionary(Painter& p, const std::vector<std::wstring>& rows, Box viewport = {}) {
        int y = 0;
        if (showWords()) {
            y = alternatives(p, wordResults, y, viewport, true);
            if (viewport.h)
                p.label(L"Словарь  ·  " + entry().term, {pad, y, inner - 12, 24}, 14, purple,
                        Weight::Medium);
            y += 33;
            if (rows.empty())
                return y - 33;
        }
        auto layer = p.save();
        p.origin(0, float(y), 1);
        int height = senses(p, rows, viewport.h > 0);
        p.restore(layer);
        return y + height;
    }
    int article(Painter& p, Box viewport = {}) {
        bool paint = viewport.h > 0;
        int y = 0;
        auto para = [&](const std::wstring& s, int size, Tint tint, Weight weight = Weight::Normal,
                        int inset = 0) {
            int w = inner - 2 * inset;
            int h = p.measure(s, size, w, weight);
            if (paint)
                p.paragraphs(s, {pad + inset, y, w, h}, size, tint, weight);
            y += h;
        };
        if (panel == Panel::Translated) {
            if (paint) {
                p.flag(pad, y + 4, true);
                p.label(L"Английский", {pad + 27, y, 170, 26}, 14, muted, Weight::Medium);
                copyIcon(p, {W - pad - 30, y - 2, 30, 30}, Action::CopyOriginal, false, viewport);
            }
            y += 33;
            para(result.selection.text, 16, textColor);
            y += 18;
            if (variants.size() > 1)
                return alternatives(p, variants, y, viewport, false) - 9;
            const auto& trans = result.translated;
            int th = p.measure(trans, 20, inner - 32, Weight::Medium);
            if (paint) {
                p.fill({pad - 5, y, inner + 10, th + 68}, mint, 16);
                p.flag(pad + 16, y + 16, false);
                p.label(L"Русский", {pad + 43, y + 12, 150, 26}, 14, green, Weight::Medium);
                copyIcon(p, {W - pad - 40, y + 10, 30, 30}, Action::Copy, true, viewport);
            }
            y += 48;
            para(trans, 20, ink, Weight::Medium, 16);
            return y + 20;
        }
        bool confirm = panel == Panel::Confirm;
        para(confirm ? L"Перевести онлайн?" : L"Не удалось перевести", 21, ink, Weight::Bold);
        y += 9;
        para(confirm ? notice : result.error, 15, textColor);
        if (!original().empty()) {
            y += 15;
            int h = p.measure(original(), 15, inner - 28);
            if (paint)
                p.fill({pad, y, inner, h + 24}, 0xf4f5fc, 12);
            y += 12;
            para(original(), 15, muted, Weight::Normal, 14);
            y += 12;
        }
        return y;
    }
    void footer(Painter& p, int top) {
        int y = top + 15;
        p.fill({pad, top, inner, 1}, line);
        if (panel == Panel::Local) {
            bool copy = !entry().meanings.empty();
            if (!phrasesEnabled) {
                if (copy)
                    command(p, {pad, y, inner, 42}, L"Копировать значения", Action::Copy, true,
                            Symbol::Copy);
                else
                    p.label(L"Перевод фраз выключен", {pad, y, inner, 42}, 14, muted, Weight::Normal, true);
                return;
            }
            command(p, {pad, y, copy ? 206 : inner, 42}, L"Перевести фразу", Action::Translate, true,
                    Symbol::Arrow, true);
            if (copy)
                command(p, {pad + 216, y, inner - 216, 42}, L"Копировать", Action::Copy, false,
                        Symbol::Copy);
        } else if (panel == Panel::Confirm) {
            command(p, {pad, y, 146, 42}, L"Отмена", Action::Cancel, false);
            command(p, {pad + 156, y, inner - 156, 42}, L"Разрешить", Action::Accept, true, Symbol::Arrow,
                    true);
        } else if (panel == Panel::Translated) {
            if (!result.entries.word.term.empty()) {
                bool hot = control({pad - 6, top + 5, 118, 34}, Action::BackToWord);
                p.symbol(Symbol::Back, pad + 8, top + 22, hot ? violet : purple, 16);
                p.label(L"К словарю", {pad + 24, top, 112, 44}, 14, hot ? violet : purple, Weight::Medium);
            }
            bool retry = variants.size() > 1 && std::any_of(variants.begin(), variants.end(),
                                                            [](auto& item) { return !item.error.empty(); });
            if (retry) {
                Box b{W - pad - 185, top + 4, 185, 36};
                bool active = control(b, Action::Translate);
                p.symbol(Symbol::Again, b.x + 14, b.cy(), purple, 16);
                p.label(L"Запросить снова", {b.x + 29, b.y, b.w - 29, b.h}, 14, active ? violet : purple,
                        Weight::Medium);
                return;
            }
            std::wstring provider = variants.size() > 1 ? std::to_wstring(variants.size()) + L" источника"
                                                        : profile::name(engine);
            int tw = p.width(provider, 13) + 5;
            p.symbol(engine == profile::Engine::Opus ? Symbol::Shield : Symbol::Globe, W - pad - tw - 14,
                     top + 22, muted, 15);
            p.label(provider, {W - pad - tw, top, tw, 44}, 13, muted);
        } else {
            if (!result.entries.word.term.empty()) {
                command(p, {pad, y, 146, 42}, L"К словарю", Action::BackToWord, false, Symbol::Back);
                command(p, {pad + 156, y, inner - 156, 42}, L"Повторить", Action::Translate, true,
                        Symbol::Again);
            } else if (!result.selection.text.empty())
                command(p, {pad, y, inner, 42}, L"Повторить", Action::Translate, true, Symbol::Again);
            else
                command(p, {pad, y, inner, 42}, L"Выбрать другую область", Action::Cancel, true,
                        Symbol::Area);
        }
    }
    void drawCard(Painter& p, const std::vector<RECT>& spans) {
        using enum Panel;
        bool local = panel == Local, loading = panel == Waiting || panel == Reading;
        auto rows = local ? meanings(entry().meanings) : std::vector<std::wstring>{};
        bool toggle = local && !result.entries.phrase.term.empty();
        bool canExpand = local && rows.size() > 4;
        const auto& titleText = showWords() ? wordText : entry().term;
        bool stacked =
            toggle && std::max(p.width(showWords() ? wordText : result.entries.word.term, 25, Weight::Bold),
                               p.width(result.entries.phrase.term, 25, Weight::Bold)) > inner - 177;
        int titleW = toggle && !stacked ? inner - 177 : inner;
        int titleH = local ? std::max(34, p.measure(titleText, 25, titleW, Weight::Bold)) : 0;
        titleH = std::min(titleH, 72);
        int top = headerH + (local ? 35 + titleH + (stacked ? 44 : 0) : 17);
        int bottom = (panel == Translated ? 45 : 76) + (canExpand ? 42 : 17);
        int total = loading ? 0 : local ? dictionary(p, rows) : article(p);
        int capacity = std::min(showWords() || variants.size() > 1 ? 420
                                : local                            ? 292
                                                                   : 350,
                                int(frame->height() / scale) - 36 - top - bottom);
        // Keep the original line visible when expanding an entry near the bottom of a monitor.
        if (!spans.empty() && !loading) {
            RECT target = spans.front();
            for (auto b : spans)
                UnionRect(&target, &target, &b);
            int room =
                int(std::max(target.top, frame->height() - target.bottom) / scale) - 34 - top - bottom;
            if (room >= 112)
                capacity = std::min(capacity, room);
        }
        int shown = std::min(total, std::max(38, capacity));
        int h = loading ? 60 : top + shown + bottom;
        int width = loading ? 260 : W;
        place(width, h, spans);
        auto layer = p.save();
        p.origin(float(card.left), float(card.top), scale);
        p.shadow({0, 0, width, h}, 20);
        if (loading) {
            p.fill({0, 0, width, h}, white, 18);
            p.gradient({13, 12, 36, 36}, purple, 0x4866f2, 11);
            p.logo(18, 17, 26);
            p.label(panel == Reading ? L"Распознавание…" : L"Перевод…", {61, 0, 151, h}, 16, ink,
                    Weight::Medium);
        } else {
            p.header(W);
            if (panel != Translated)
                p.languages(W - 201, 30);
            p.fill({0, headerH, W, h - headerH}, white, 19);
        }
        Box close{width - 48, 14, 32, 32};
        bool hot = control(close, Action::Close);
        p.fill(close, loading ? pale : white, 16, loading ? 255 : hot ? 70 : 35);
        p.symbol(Symbol::Close, close.cx(), close.cy(), loading ? purple : white, 19);
        if (loading) {
            p.restore(layer);
            return;
        }
        if (local) {
            p.label(titleText, {pad, headerH + 15, titleW, titleH + 2}, 25, ink, Weight::Bold, false,
                    titleH > 35);
            if (toggle)
                tabs(p,
                     {stacked ? pad : W - pad - 163, headerH + 16 + (stacked ? titleH + 7 : 0), 163, 34});
        }
        maxScroll = std::max(0, total - shown);
        scroll = std::clamp(scroll, 0, maxScroll);
        auto body = p.save();
        Box viewport{0, top, W, shown + 2};
        p.clip(viewport);
        p.origin(0, float(top - scroll), 1);
        if (local)
            dictionary(p, rows, viewport);
        else
            article(p, viewport);
        p.restore(body);
        if (maxScroll) {
            int bar = std::max(18, shown * shown / total);
            int y = top + scroll * (shown - bar) / maxScroll;
            p.fill({W - 9, top, 4, shown}, pale, 2);
            p.fill({W - 9, y, 4, bar}, 0xa59eeb, 2);
            control({W - 14, top, 14, shown}, Action::Scroll);
            scrollTrack = buttons.back().bounds;
            thumbHeight = px(bar);
        }
        if (canExpand) {
            Box link{pad - 2, top + shown + 3, 184, 35};
            bool hover = control(link, Action::More);
            auto title = expanded ? std::wstring(L"Свернуть")
                                  : L"Все значения (" + std::to_wstring(rows.size()) + L")";
            auto tint = hover ? violet : purple;
            p.label(title, {pad, link.y, 166, link.h}, 14, tint, Weight::Medium);
            p.symbol(expanded ? Symbol::Up : Symbol::Down, pad + p.width(title, 14, Weight::Medium) + 13,
                     link.cy() + 1, tint, 16);
        }
        footer(p, h - (panel == Translated ? 45 : 76));
        p.restore(layer);
    }
    void hint(Painter& p) {
        auto s = p.save();
        constexpr int w = 690;
        float hintScale = std::min(scale, (frame->width() - 28.f) / w);
        p.origin((frame->width() - w * hintScale) / 2, frame->height() - 87 * hintScale, hintScale);
        p.shadow({0, 0, w, 56}, 20, 12);
        p.fill({0, 0, w, 56}, white, 20);
        p.gradient({10, 10, 36, 36}, purple, 0x4969ea, 12);
        p.logo(15, 15, 26);
        auto item = [&](int x, int width, Symbol icon, const wchar_t* text) {
            p.symbol(icon, x + 11, 28, purple, 20);
            p.label(text, {x + 30, 0, width - 30, 56}, 14, ink, Weight::Medium);
        };
        item(62, 137, Symbol::Mouse, L"Клик — слово");
        item(214, 205, Symbol::Doubled, L"Двойной клик — фраза");
        item(433, 110, Symbol::Area, L"Область");
        for (int x : {197, 415, 548})
            p.fill({x, 18, 1, 20}, line);
        p.fill({566, 15, 41, 26}, pale, 8);
        p.label(L"Esc", {566, 15, 41, 26}, 13, purple, Weight::Medium, true);
        p.label(L"Выйти", {617, 0, 69, 56}, 14, muted, Weight::Medium);
        p.restore(s);
    }
    void draw(Painter& p) {
        scale = std::min({dpi / 96.f, (frame->width() - 34.f) / W, (frame->height() - 32.f) / 390});
        buttons.clear();
        auto spans = regions();
        for (auto b : spans)
            outline(p, b, dragging || !IsRectEmpty(&selection));
        if (!dragging && panel != Panel::Empty)
            drawCard(p, spans);
        else if (!dragging && !hiddenHint)
            hint(p);
    }
};
} // namespace overlay
