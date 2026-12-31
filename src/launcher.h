#pragma once
#include "design.h"
#include "profile.h"

namespace launcher {
using namespace art;
using profile::Engine;
enum Id {
    None,
    History,
    Providers,
    Neural,
    Detail,
    Minimize,
    Close,
    Capture,
    Clear,
    Record,
    Previous,
    Next,
    Back,
    CopySource,
    CopyResult,
    Choose,
    Reset,
    Forget,
    Memory,
    Cloudflare,
    Lara,
    Words,
    Phrases,
    Email,
    ModelAction = 30,
    ModelDelete = 34,
    CancelDownload = 38,
    DisableMissing = 39,
    Row0 = 40,
    ModelInfo = 50
};
struct Panel {
    static constexpr int W = 880, H = 574, side = 226, x = side + 32, w = W - x - 32, count = 4;
    static constexpr Box search{x + 44, 113, 385, 24}, identity{x + 33, 306, 524, 24},
        key{x + 33, 380, 524, 24};
    int page = History, hover{}, offset{}, selected{}, scroll{}, limit{};
    std::vector<std::pair<Box, int>> targets;
    std::vector<profile::Row> rows;
    std::vector<int> filtered;
    bool recording = true, local = false, saved = false, allowed = false, historyError = false;
    Engine provider = Engine::Memory;
    std::array<models::Status, models::modelCount> installed{};
    models::Kind active = models::Kind::None;
    int downloading = -1, expandedModel = -1;
    void toggleModelInfo(int index) {
        if (index < 0 || index >= models::modelCount)
            return;
        expandedModel = expandedModel == index ? -1 : index;
        targets.clear();
    }
    uint64_t received = 0;
    bool cancelling = false;
    profile::Routes routes;
    bool withEmail = false;
    std::wstring status;
    bool button(Box b, int id) {
        targets.emplace_back(b, id);
        return hover == id;
    }
    int hit(int x0, int y0) const {
        for (auto [r, id] : targets)
            if (x0 >= r.x && x0 < r.right() && y0 >= r.y && y0 < r.bottom())
                return id;
        return None;
    }
    void filter(const std::wstring& query) {
        filtered.clear();
        auto matches = [&](const std::wstring& s) {
            return query.empty() || FindNLSStringEx(LOCALE_NAME_INVARIANT, FIND_FROMSTART | NORM_IGNORECASE,
                                                    s.c_str(), int(s.size()), query.c_str(),
                                                    int(query.size()), nullptr, nullptr, nullptr, 0) >= 0;
        };
        for (int i = 0; i < int(rows.size()); ++i)
            if (matches(rows[i].original) || matches(rows[i].translation))
                filtered.push_back(i);
        offset = 0;
    }
    void toggle(Painter& p, int left, int y, int id, bool on) {
        Box b{left, y, 44, 25};
        bool hot = button(b, id);
        p.fill(b, on ? (hot ? 0x0f9578 : 0x16ad89) : (hot ? 0xabb0cc : 0xc5cadd), 13);
        p.fill({left + (on ? 22 : 3), y + 3, 19, 19}, white, 10);
    }
    void control(Painter& p, Box b, int id, Symbol symbol, const std::wstring& label,
                 bool primary = false) {
        p.button(b, label, primary, button(b, id), symbol);
    }
    void icon(Painter& p, Box b, int id, Symbol symbol, bool enabled = true) {
        if (enabled && button(b, id))
            p.fill(b, pale, 9);
        p.symbol(symbol, b.cx(), b.cy(), enabled ? muted : 0xc5cadb, 17);
    }
    void tile(Painter& p, Box b) {
        p.fill(b, white, 17);
        p.border(b, 0xe4e7f3, 17);
    }
    void sidebar(Painter& p) {
        auto layer = p.save();
        p.clip({0, 0, side, H});
        p.gradient({-2, -2, side + 4, H + 4}, 0x4733ae, 0x426be6, 1);
        p.fill({-170, -221, 335, 355}, white, 166, 13);
        p.fill({94, -241, 319, 455}, white, 155, 10);
        p.fill({-166, 337, 380, 451}, 0x322398, 185, 45);
        p.fill({28, 414, 344, 331}, white, 160, 15);
        p.logo(24, 26, 38);
        p.label(config::title, {73, 17, 142, 53}, 27, white, Weight::Bold);
        p.flag(28, 88, true);
        p.label(L"EN", {54, 81, 34, 32}, 14, white, Weight::Medium);
        p.symbol(Symbol::Arrow, 100, 97, 0x9ef6e3, 18);
        p.flag(123, 88, false);
        p.label(L"RU", {149, 81, 36, 32}, 14, white, Weight::Medium);
        auto nav = [&](int id, Symbol symbol, const wchar_t* title) {
            int y = 153 + (id - History) * 56;
            bool active = page == id || (id == History && page == Detail);
            Box b{14, y, side - 28, 46};
            bool hot = button(b, id);
            if (active || hot)
                p.fill(b, white, 13, active ? 255 : 33);
            p.symbol(symbol, 39, y + 23, active ? purple : white, 20);
            p.label(title, {61, y, 140, 46}, 16, active ? violet : white, Weight::Medium);
        };
        nav(History, Symbol::History, L"История");
        nav(Providers, Symbol::Globe, L"Переводчики");
        nav(Neural, Symbol::Chip, L"Нейросети");
        p.label(L"Перевод фраз", {24, 413, 184, 23}, 13, 0xd6ddff);
        auto enabled = routes.sources(false, local);
        p.fill({25, 448, 8, 8}, enabled.empty() ? 0xb7c7ff : 0x85f4ce, 4);
        std::wstring label = enabled.empty()       ? L"Выключен"
                             : enabled.size() == 1 ? profile::name(enabled[0])
                                                   : std::to_wstring(enabled.size()) + L" сервиса";
        if (local)
            if (auto model = models::lookup(active))
                label = model->name;
        p.label(label, {42, 437, 179, 29}, 15, white, Weight::Medium);
        Box b{18, 495, side - 36, 52};
        p.fill(b, button(b, Capture) ? 0x9befd8 : 0xc0fae7, 14);
        p.symbol(Symbol::Area, 42, 521, 0x204478, 19);
        p.label(L"Снимок экрана", {62, 495, 145, 52}, 15, 0x203769, Weight::Medium);
        p.restore(layer);
    }
    void history(Painter& p) {
        Box box{x, 104, 440, 42};
        p.fill(box, white, 11);
        p.border(box, 0xdce0ee, 11);
        p.symbol(Symbol::Search, x + 22, 125, muted, 18);
        if (!rows.empty() || historyError)
            control(p, {x + 454, 104, 136, 42}, Clear, Symbol::Trash, L"Очистить");
        for (int i = 0; i < count && offset + i < int(filtered.size()); ++i) {
            const auto& row = rows[filtered[offset + i]];
            int y = 161 + i * 85;
            Box b{x, y, w, 76};
            bool hot = button(b, Row0 + i);
            p.fill(b, hot ? 0xf7f6ff : white, 15);
            p.border(b, hot ? 0xbfb7f4 : 0xe5e8f3, 15);
            p.label(row.original, {x + 18, y + 9, 373, 27}, 16, ink, Weight::Medium);
            p.label(row.translation, {x + 18, y + 39, 373, 26}, 15, muted);
            auto label = row.provider == profile::name(Engine::Cloudflare) ? L"Cloudflare" : row.provider;
            int tag = std::min(147, p.width(label, 12, Weight::Medium) + 20);
            bool device = label == L"Словарь" || std::any_of(models::catalog.begin(), models::catalog.end(),
                                                             [&](auto& m) { return label == m.name; });
            p.fill({x + w - 42 - tag, y + 13, tag, 22}, device ? mint : pale, 9);
            p.label(label, {x + w - 42 - tag, y + 12, tag, 23}, 12, device ? green : purple, Weight::Medium,
                    true);
            p.label(row.time, {x + w - 171, y + 38, 139, 26}, 12, muted, Weight::Normal, true);
            p.symbol(Symbol::Next, x + w - 21, y + 38, hot ? purple : 0x9399b5, 15);
        }
        if (filtered.empty()) {
            tile(p, {x, 162, w, 328});
            int mid = x + w / 2;
            p.fill({mid - 57, 213, 114, 114}, 0xf1efff, 57);
            p.fill({mid + 32, 220, 19, 19}, 0x80e8ce, 10);
            p.fill({mid - 68, 291, 10, 10}, 0xbab5fd, 5);
            p.gradient({mid - 34, 236, 68, 68}, purple, 0x4776ed, 23);
            p.logo(mid - 23, 247, 46);
            p.label(historyError    ? L"Не удалось прочитать историю"
                    : !rows.empty() ? L"Ничего не найдено"
                                    : L"Здесь будут ваши переводы",
                    {x, 343, w, 34}, 21, ink, Weight::Medium, true);
            p.label(historyError    ? L"Проверьте доступ к папке данных приложения."
                    : !rows.empty() ? L"Попробуйте другое слово или фразу."
                    : recording     ? L"Сделайте снимок и выберите английский текст."
                                    : L"Включите сохранение истории, чтобы вернуться к переводу.",
                    {x + 10, 382, w - 20, 28}, 15, muted, Weight::Normal, true);
        }
        toggle(p, x, 518, Record, recording);
        p.label(L"Сохранять историю", {x + 56, 509, 215, 42}, 15, ink, Weight::Medium);
        if (!filtered.empty()) {
            icon(p, {x + w - 159, 512, 36, 36}, Previous, Symbol::Back, offset > 0);
            p.label(std::to_wstring(offset / count + 1) + L"  /  " +
                        std::to_wstring((filtered.size() + count - 1) / count),
                    {x + w - 122, 511, 84, 36}, 14, muted, Weight::Medium, true);
            icon(p, {x + w - 36, 512, 36, 36}, Next, Symbol::Arrow, offset + count < int(filtered.size()));
        }
    }
    void detail(Painter& p) {
        auto& row = rows.at(selected);
        tile(p, {x, 104, w, 374});
        int a = p.measure(row.original, 18, w - 60),
            b = p.measure(row.translation, 19, w - 60, Weight::Medium);
        limit = std::max(0, a + b + 115 - 334);
        scroll = std::clamp(scroll, 0, limit);
        auto layer = p.save();
        p.clip({x + 14, 124, w - 28, 334});
        int y = 124 - scroll;
        p.flag(x + 24, y + 2, true);
        p.label(L"Английский", {x + 52, y, 185, 23}, 14, muted, Weight::Medium);
        y += 33;
        p.paragraphs(row.original, {x + 24, y, w - 60, a}, 18, textColor);
        y += a + 20;
        p.fill({x + 24, y, w - 55, 1}, line);
        y += 19;
        p.flag(x + 24, y + 2, false);
        p.label(L"Русский", {x + 52, y, 185, 23}, 14, green, Weight::Medium);
        y += 33;
        p.paragraphs(row.translation, {x + 24, y, w - 60, b}, 19, ink, Weight::Medium);
        p.restore(layer);
        if (limit) {
            int h = std::max(25, 334 * 334 / (334 + limit));
            p.fill({x + w - 14, 124 + (334 - h) * scroll / limit, 4, h}, 0xaba5ea, 3);
        }
        control(p, {x, 498, 114, 45}, Back, Symbol::Back, L"Назад");
        control(p, {x + 133, 498, 200, 45}, CopySource, Symbol::Copy, L"Копировать текст");
        control(p, {x + 346, 498, 244, 45}, CopyResult, Symbol::Copy, L"Копировать перевод", true);
    }
    void providers(Painter& p) {
        for (auto e : profile::cloud) {
            int i = int(e);
            Box b{x + i * 200, 105, 190, 80};
            bool hot = button(b, Memory + i), focus = e == provider;
            p.fill(b, focus ? 0xf1efff : white, 15);
            p.border(b, focus ? purple : hot ? 0xbbb5ef : 0xdfe4f1, 15, focus ? 1.7f : 1);
            bool a = routes.enabled(e, true), f = routes.enabled(e, false);
            p.label(profile::name(e), {b.x + 14, b.y + 10, 166, 28}, i == 1 ? 15 : 16, focus ? violet : ink,
                    Weight::Medium);
            p.fill({b.x + 16, b.y + 51, 8, 8}, a || f ? 0x16ad89 : 0xbec5d7, 4);
            p.label(a && f ? L"Слова и фразы"
                    : a    ? L"Только слова"
                    : f    ? L"Только фразы"
                           : L"Выключен",
                    {b.x + 32, b.y + 40, 147, 29}, 14, a || f ? green : muted, Weight::Medium);
        }
        bool memory = provider == Engine::Memory, cf = provider == Engine::Cloudflare;
        tile(p, {x, 201, w, 277});
        auto option = [&](int left, int width, int id, bool word, const wchar_t* text) {
            p.label(text, {left, 215, width - 54, 32}, 16, ink, Weight::Medium);
            toggle(p, left + width - 44, 219, id, routes.enabled(provider, word));
        };
        option(x + 22, 249, Words, true, L"Слова");
        option(x + 318, 250, Phrases, false, L"Фразы и области");
        p.fill({x + 294, 220, 1, 23}, line);
        p.fill({x + 22, 260, w - 44, 1}, line);
        auto field = [&](Box b, const wchar_t* title) {
            p.label(title, {x + 22, b.y - 34, w - 50, 23}, 14, muted, Weight::Medium);
            p.border({x + 21, b.y - 8, w - 42, 40}, 0xd1d6eb, 10);
        };
        field(identity, memory ? L"Электронная почта  ·  необязательно"
                        : cf   ? L"Account ID  ·  32 шестнадцатеричных символа"
                               : L"Access Key ID");
        if (memory) {
            p.fill({x + 21, 354, w - 42, 57}, mint, 13);
            p.label(L"Отправлять адрес в MyMemory", {x + 36, 364, w - 122, 36}, 16, green, Weight::Medium);
            toggle(p, x + w - 80, 370, Email, withEmail);
        } else {
            field(key, cf ? L"API Token  ·  доступ к Workers AI" : L"Access Key Secret");
        }
        p.symbol(memory ? Symbol::Globe : Symbol::Shield, x + 31, 444, green, 17);
        p.label(memory  ? L"В сутки до 5 000 символов без почты, до 50 000 с почтой."
                : saved ? L"Ключ сохранён и защищён Windows. Для замены введите новый."
                        : L"Ключ будет зашифрован в вашем профиле Windows.",
                {x + 48, 426, w - 66, 35}, 14, muted);
        if (allowed)
            control(p, {x, 500, 190, 44}, Reset, Symbol::Shield, L"Сбросить доступ");
        if (saved) {
            Box forget{x + 194, 500, 166, 44};
            p.label(memory ? L"Удалить почту" : L"Удалить ключ", forget, 14,
                    button(forget, Forget) ? 0xbc244c : muted, Weight::Medium, true);
        }
        control(p, {x + w - 224, 500, 224, 44}, Choose, Symbol::Check,
                memory ? (withEmail ? L"Сохранить почту" : L"Сохранить и включить") : L"Сохранить ключ",
                true);
    }
    void modelBanner(Painter& p) {
        using models::Status;
        bool available = false, missing = local;
        for (int i = 0; i < models::modelCount; ++i) {
            if (installed[i] == Status::Installed) {
                available = true;
                if (active == models::catalog[i].kind)
                    missing = false;
            }
        }
        Tint accent = missing ? 0xad5539 : local ? green : purple;
        p.fill({x, 102, w, 76}, missing ? 0xfff0eb : local ? mint : 0xebe9ff, 16);
        p.symbol(Symbol::Shield, x + 32, 140, accent, 24);
        std::wstring heading = missing ? L"Установите выбранную модель"
                               : local ? L"Локальный перевод включён"
                                       : L"Локальный перевод выключен";
        if (missing)
            if (auto spec = models::lookup(active))
                heading = L"Установите " + std::wstring(spec->name);
        auto note = missing     ? L"Запросы в интернет приостановлены."
                    : local     ? L"Текст остаётся на компьютере. Онлайн-переводы приостановлены."
                    : available ? L"Включите одну из установленных моделей для перевода без сети."
                                : L"Установите модель и нажмите «Включить» для перевода без сети.";
        p.label(heading, {x + 56, 111, w - 70, 27}, 16, accent, Weight::Medium);
        p.label(note, {x + 56, 139, w - 65, 26}, 14, missing ? accent : local ? green : muted);
        if (missing)
            control(p, {x + w - 151, 120, 135, 40}, DisableMissing, Symbol::Power, L"Отключить");
    }
    static std::wstring range(models::Range t, const wchar_t* unit) {
        return std::to_wstring(t.low) + L"–" + std::to_wstring(t.high) + unit;
    }
    static constexpr int modelTop = 191, modelGap = 11, fullHeader = 100, compactHeader = 74,
                         detailsHeight = 78;
    void stats(Painter& p, int y, const models::Model& model) {
        Box grid{x + 16, y, w - 32, detailsHeight - 16};
        p.fill(grid, 0xf4f5fd, 12);
        int column = grid.w / 3;
        auto stat = [&](int i, const wchar_t* label, const std::wstring& value) {
            int left = grid.x + i * column;
            if (i)
                p.fill({left, y + 13, 1, grid.h - 26}, 0xdfe2f1);
            p.label(label, {left, y + 5, column, 22}, 13, muted, Weight::Normal, true);
            p.label(value, {left, y + 26, column, 28}, 17, i ? purple : ink, Weight::Medium, true);
        };
        stat(0, L"На диске", std::to_wstring(model.megabytes()) + L" МБ");
        stat(1, L"ОЗУ при работе", range(model.estimates.workingMB, L" МБ"));
        stat(2, L"Перевод фразы", range(model.estimates.phraseMs, L" мс"));
    }
    int modelRow(Painter& p, int i, int y) {
        using models::Status;
        const auto& model = models::catalog[i];
        bool busy = downloading == i, ready = installed[i] == Status::Installed,
             broken = installed[i] == Status::Incomplete;
        bool chosen = ready && model.kind == active;
        bool compact = expandedModel >= 0, open = expandedModel == i;
        int header = compact ? compactHeader : fullHeader;
        int cy = y + header / 2;
        Box box{x, y, w, header + (open ? detailsHeight : 0)};
        bool hot = button({x, y, ready ? 303 : 407, header}, ModelInfo + i);
        p.fill(box, hot && !open ? 0xfafaff : white, 16);
        p.border(box,
                 open          ? 0x958beb
                 : chosen      ? 0x61c9b0
                 : hot || busy ? 0xb4adf6
                               : 0xe1e5f0,
                 16, chosen || open ? 1.5f : 1);
        constexpr Tint bg[] = {0xeeeaff, 0xe3f3ff, 0xffefdc}, fg[] = {0x6652d7, 0x257ac0, 0xb26916};
        int sideLen = compact ? 40 : 50;
        p.fill({x + 17, cy - sideLen / 2, sideLen, sideLen}, bg[i], compact ? 12 : 14);
        p.symbol(Symbol::Chip, x + 17 + sideLen / 2, cy, fg[i], compact ? 22 : 25);
        int left = x + (compact ? 71 : 83);
        int titleY = compact ? cy - 26 : y + 10;
        p.label(model.name, {left, titleY, 190, 25}, compact ? 17 : 18, ink, Weight::Medium);
        if (compact) {
            Box b{x + 261, cy - 15, 30, 30};
            if (hot || open)
                p.fill(b, pale, 10);
            p.symbol(open ? Symbol::Up : Symbol::Down, b.cx(), b.cy(), open || hot ? purple : muted, 17);
        } else {
            p.label(L"Подробнее", {left, y + 63, 85, 25}, 14, hot ? violet : purple, Weight::Medium);
            p.symbol(Symbol::Down, left + 90, y + 76, hot ? violet : purple, 15);
        }
        if (busy) {
            auto total = model.bytes();
            int pc = int(received * 100 / total);
            auto msg = cancelling ? std::wstring(L"Отмена установки…")
                                  : std::to_wstring(received / 1000000) + L" из " +
                                        std::to_wstring(model.megabytes()) + L" МБ   ·   " +
                                        std::to_wstring(pc) + L" %";
            p.label(msg, {left, compact ? cy - 3 : y + 36, compact ? 190 : 300, 22}, 13, muted);
            int barX = compact ? x + 310 : left + 119, barW = compact ? 100 : 170;
            p.fill({barX, cy + (compact ? -2 : 23), barW, 5}, pale, 3);
            if (pc)
                p.fill({barX, cy + (compact ? -2 : 23), barW * pc / 100, 5}, purple, 3);
            if (!cancelling)
                control(p, {x + w - 160, cy - 20, 139, 40}, CancelDownload, Symbol::Close, L"Отменить");
        } else {
            std::wstring summary = std::to_wstring(model.megabytes()) + L" МБ   ·   ";
            if (open && !broken)
                summary = model.description;
            else if (ready)
                summary += chosen ? L"Активна" : L"Установлена";
            else if (broken)
                summary += L"Неполная установка";
            else if (compact)
                summary += L"ОЗУ " + range(model.estimates.workingMB, L" МБ");
            else
                summary += model.description;
            p.label(summary, {left, compact ? cy - 2 : y + 36, compact ? 188 : 313, 24}, compact ? 13 : 14,
                    chosen   ? green
                    : broken ? 0xad5539
                             : muted);
            if (ready) {
                control(p, {x + w - 279, cy - 20, 142, 40}, ModelAction + i,
                        chosen ? Symbol::Power : Symbol::Check,
                        chosen  ? L"Отключить"
                        : local ? L"Выбрать"
                                : L"Включить",
                        !chosen);
                Box erase{x + w - 126, cy - 20, 111, 40};
                auto color = button(erase, ModelDelete + i) ? 0xc53355 : muted;
                p.symbol(Symbol::Trash, erase.x + 16, erase.cy(), color, 17);
                p.label(L"Удалить", {erase.x + 31, erase.y, 79, 40}, 14, color, Weight::Medium);
            } else {
                Box install{x + w - 174, cy - 20, 153, 40};
                if (downloading < 0)
                    control(p, install, ModelAction + i, Symbol::Download,
                            broken ? L"Восстановить" : L"Установить", true);
                else
                    p.label(L"Не установлена", install, 14, muted, Weight::Normal, true);
            }
        }
        if (open)
            stats(p, y + header, model);
        return box.h;
    }
    void neural(Painter& p) {
        modelBanner(p);
        int y = modelTop, occupied = 0;
        for (int i = 0; i < models::modelCount; i++) {
            y += modelRow(p, i, y) + modelGap;
            if (installed[i] == models::Status::Installed)
                occupied += models::catalog[i].megabytes();
        }
        p.label(L"На диске   ·   " + std::to_wstring(occupied) + L" МБ", {x + 3, 524, 210, 30}, 14, muted,
                Weight::Medium);
        constexpr auto source = L"Загрузка с Hugging Face";
        int width = p.width(source, 14) + 4;
        p.label(source, {x + w - width, 524, width, 30}, 14, muted);
    }
    void draw(Painter& p) {
        targets.clear();
        p.fill({0, 0, W, H}, 0xf6f7fd);
        sidebar(p);
        icon(p, {W - 90, 14, 34, 34}, Minimize, Symbol::Minus);
        icon(p, {W - 49, 14, 34, 34}, Close, Symbol::Close);
        auto title = page == Providers ? L"Переводчики"
                     : page == Neural  ? L"Локальные нейросети"
                     : page == Detail  ? L"Сохранённый перевод"
                                       : L"История переводов";
        p.label(title, {x, 21, 477, 41}, 26, ink, Weight::Bold);
        std::wstring subtitle =
            page == History     ? L"Последние 100 переводов на этом компьютере"
            : page == Providers ? (local ? L"Локальный режим включён. Онлайн-переводы приостановлены."
                                         : L"Выберите один или несколько сервисов для каждого типа текста.")
            : page == Neural ? L"Английский → русский   ·   В память загружается только выбранная модель."
                             : rows.at(selected).provider + L"    ·    " + rows.at(selected).time;
        p.label(status.empty() ? subtitle : status, {x, 62, w, 26}, 14, status.empty() ? muted : green,
                Weight::Medium);
        if (page == History)
            history(p);
        if (page == Detail)
            detail(p);
        if (page == Providers)
            providers(p);
        if (page == Neural)
            neural(p);
    }
};
} // namespace launcher
