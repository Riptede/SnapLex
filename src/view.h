#pragma once
#include "backbuffer.h"
#include "config.h"
#include <windowsx.h>
#include <winrt/base.h>

namespace {
using namespace screen;
using namespace overlay;
struct Ui : Cards {
    HWND hwnd{};
    BackBuffer buffer;
    bool escapeFallback = false, consent = false, useProfile = false;
    int grip = -1;
    std::unique_ptr<Jobs> jobs;
    Mode requested{};
    profile::Routes routes;
    std::vector<profile::Engine> providers;
    bool withEmail = false;
    ULONGLONG wordAfter{};
    static constexpr UINT_PTR wordTimer = 2;
    void refresh() { InvalidateRect(hwnd, nullptr, FALSE); }
    void refreshCard() {
        if (!IsRectEmpty(&card))
            InvalidateRect(hwnd, &card, FALSE);
    }
    void hideHint() {
        if (hiddenHint)
            return;
        hiddenHint = true;
        RECT strip{0, frame->height() - px(110) - 2, frame->width(), frame->height()};
        InvalidateRect(hwnd, &strip, FALSE);
    }
    void updateDrag(POINT p) {
        if (end.x == p.x && end.y == p.y)
            return;
        auto previous = rectangle();
        end = p;
        auto current = rectangle();
        RECT dirty{};
        if (UnionRect(&dirty, &previous, &current)) {
            // Include the corner handles, their strokes and antialiased edges.
            int margin = px(6) + 2;
            InflateRect(&dirty, margin, margin);
            InvalidateRect(hwnd, &dirty, FALSE);
        }
    }
    void init(HWND h, std::shared_ptr<Frame> shot, bool live = false) {
        hwnd = h;
        useProfile = live;
        frame = std::move(shot);
        dpi = GetDpiForWindow(hwnd);
        scale = dpi / 96.f;
        jobs = std::make_unique<Jobs>(hwnd, frame);
    }
    void remember(const std::wstring& text, const std::wstring& translation, const wchar_t* source) {
        if (useProfile && profile::recording() && !translation.empty())
            profile::Store{}.append({text, translation, source, {}});
    }
    void rememberEntry() { remember(entry().term, entry().meanings, L"Словарь"); }
    void showPanel(Panel next) {
        scroll = 0;
        copied = Action::None;
        buttons.clear();
        expanded = false;
        maxScroll = 0;
        panel = next;
        refresh();
    }
    std::vector<profile::Engine> sources(bool word) {
        if (useProfile)
            routes = profile::Routes::read();
        return routes.sources(word, useProfile ? profile::local() : engine == profile::Engine::Opus);
    }
    bool sendMail(const std::vector<profile::Engine>& services) const {
        return useProfile &&
               std::find(services.begin(), services.end(), profile::Engine::Memory) != services.end() &&
               profile::useEmail();
    }
    void translateText(bool word = false) {
        KillTimer(hwnd, wordTimer);
        wordRequest = word;
        if (original().empty())
            return;
        jobs->cancel();
        providers = sources(word);
        withEmail = sendMail(providers);
        if (providers.empty()) {
            if (word) {
                wordResults.clear();
                showPanel(Panel::Local);
            } else {
                result.error = L"Перевод фраз выключен. Включите «Фразы и области» у нужного сервиса в "
                               L"лаунчере или выберите локальную модель.";
                showPanel(Panel::Error);
            }
            return;
        }
        bool ask = false;
        notice =
            word ? L"Выбранное слово будет отправляться в " : L"Распознанный текст будет отправляться в ";
        for (auto service : providers) {
            if (service != providers.front())
                notice += L", ";
            notice += profile::name(service);
            if (service != profile::Engine::Opus &&
                !(useProfile ? config::read(profile::consentKey(service)) == 1 : consent))
                ask = true;
        }
        if (ask) {
            notice += L". Сервисы могут хранить текст. Снимок остаётся на компьютере.";
            if (withEmail)
                notice += L" MyMemory также получит указанный адрес почты.";
            notice += L" Разрешение можно сбросить в лаунчере.";
            showPanel(Panel::Confirm);
            return;
        }
        requested = Mode::Translate;
        engine = providers.front();
        auto& items = word ? wordResults : variants;
        items.clear();
        for (auto service : providers)
            items.push_back({service});
        result.error.clear();
        result.translated.clear();
        jobs->translate(original(), providers, withEmail);
        showPanel(word ? Panel::Local : providers.size() == 1 ? Panel::Waiting : Panel::Translated);
    }
    void returnToEntry() {
        if (std::any_of(wordResults.begin(), wordResults.end(),
                        [](auto& item) { return item.pending(); })) {
            translateText(true);
        } else {
            wordRequest = false;
            showPanel(Panel::Local);
        }
    }
    void showWord() {
        auto& s = result.selection;
        wordText.clear();
        if (s.focus >= 0 && s.focus < int(s.words.size())) {
            const auto& raw = s.words[s.focus].text;
            constexpr auto letters = L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
            auto startAt = raw.find_first_of(letters);
            if (startAt != raw.npos)
                wordText = raw.substr(startAt, raw.find_last_of(letters) - startAt + 1);
        }
        phrasesEnabled = !sources(false).empty();
        bool online = !wordText.empty() && !sources(true).empty();
        phrase = !online && !result.entries.phrase.term.empty();
        rememberEntry();
        showPanel(Panel::Local);
        if (online) {
            // Don't spend a word request on the first click of a double click.
            auto now = GetTickCount64();
            if (now >= wordAfter || !SetTimer(hwnd, wordTimer, UINT(wordAfter - now), nullptr))
                translateText(true);
        }
    }
    void select(Mode mode) {
        KillTimer(hwnd, wordTimer);
        wordAfter = GetTickCount64() + GetDoubleClickTime();
        wordRequest = false;
        variants.clear();
        wordResults.clear();
        result = {};
        anchor = end;
        requested = mode;
        selection = mode == Mode::Area ? rectangle() : RECT{};
        jobs->submit({mode, end, selection, {}});
        showPanel(Panel::Reading);
    }
    void receive() {
        auto reply = jobs->receive();
        if (!reply)
            return;
        if (requested == Mode::Translate) {
            auto& items = wordRequest ? wordResults : variants;
            for (auto& item : items) {
                if (item.engine != reply->engine)
                    continue;
                item.text = std::move(reply->translated);
                item.error = std::move(reply->error);
                if (item.pending())
                    item.error = L"Сервис вернул пустой перевод.";
                if (item.error.empty())
                    remember(original(), item.text, profile::name(item.engine));
                break;
            }
            if (!wordRequest) {
                if (items.size() == 1) {
                    result.error = items.front().error;
                    result.translated = items.front().text;
                    showPanel(result.error.empty() ? Panel::Translated : Panel::Error);
                    return;
                }
                for (auto& item : items)
                    if (!item.text.empty()) {
                        result.translated = item.text;
                        break;
                    }
            }
            refresh();
        } else {
            result = std::move(*reply);
            phrase = false;
            if (!result.error.empty())
                showPanel(Panel::Error);
            else if (requested == Mode::Word)
                showWord();
            else
                translateText();
        }
    }
    void copy(Action source) {
        auto value = copyText(source);
        if (value.empty() || !OpenClipboard(hwnd))
            return;
        auto len = (value.size() + 1) * sizeof(wchar_t);
        auto memory = GlobalAlloc(GMEM_MOVEABLE, len);
        if (auto ptr = GlobalLock(memory)) {
            memcpy(ptr, value.c_str(), len);
            GlobalUnlock(memory);
            if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory)) {
                memory = nullptr;
                copied = source;
                SetTimer(hwnd, 1, 1200, nullptr);
            }
        }
        if (memory)
            GlobalFree(memory);
        CloseClipboard();
        refreshCard();
    }
    void dismiss() {
        if (panel == Panel::Empty) {
            hideHint();
            return;
        }
        KillTimer(hwnd, wordTimer);
        jobs->cancel();
        showPanel(Panel::Empty);
        wordRequest = false;
        variants.clear();
        wordResults.clear();
        card = {};
        result = {};
        selection = {};
        hiddenHint = true;
    }
    void act(Action id) {
        switch (id) {
        case Action::Toggle:
            phrase = !phrase;
            KillTimer(hwnd, wordTimer);
            rememberEntry();
            if (!phrase && wordResults.empty() && !wordText.empty() && !sources(true).empty())
                translateText(true);
            else
                showPanel(Panel::Local);
            break;
        case Action::Translate:
            translateText(panel == Panel::Error && wordRequest);
            break;
        case Action::CopyFirst:
        case Action::CopySecond:
        case Action::CopyThird:
        case Action::CopyOriginal:
        case Action::Copy:
            copy(id);
            break;
        case Action::Accept:
            if (useProfile) {
                if (sources(wordRequest) != providers || sendMail(providers) != withEmail) {
                    translateText(wordRequest);
                    break;
                }
                for (auto service : providers) {
                    if (!config::save(profile::consentKey(service), 1)) {
                        result.error = L"Не удалось сохранить разрешение.";
                        showPanel(Panel::Error);
                        return;
                    }
                }
            } else
                consent = true;
            translateText(wordRequest);
            break;
        case Action::More:
            expanded = !expanded;
            scroll = 0;
            refresh();
            break;
        case Action::BackToWord:
            returnToEntry();
            break;
        case Action::Cancel:
            if (!result.entries.word.term.empty()) {
                if (wordRequest)
                    wordResults.clear();
                returnToEntry();
            } else
                dismiss();
            break;
        case Action::Close:
            if (panel == Panel::Empty)
                DestroyWindow(hwnd);
            else
                dismiss();
            break;
        default:
            break;
        }
    }
    int trackRange() const { return std::max<int>(1, scrollTrack.bottom - scrollTrack.top - thumbHeight); }
    void scrollTo(int value) {
        value = std::clamp(value, 0, maxScroll);
        if (value != scroll) {
            scroll = value;
            RECT body{card.left, scrollTrack.top - 1, card.right, scrollTrack.bottom + px(2) + 1};
            InvalidateRect(hwnd, &body, FALSE);
        }
    }
    void moveScroll(POINT p) {
        int pos = std::clamp<int>(p.y - scrollTrack.top - grip, 0, trackRange());
        scrollTo(MulDiv(pos, maxScroll, trackRange()));
    }
    void begin(POINT p) {
        auto id = hit(p);
        if (id == Action::Scroll && maxScroll) {
            int offset = p.y - scrollTrack.top - MulDiv(scroll, trackRange(), maxScroll);
            grip = offset >= 0 && offset < thumbHeight ? offset : thumbHeight / 2;
            SetCapture(hwnd);
            moveScroll(p);
            return;
        }
        if (id != Action::None) {
            act(id);
            return;
        }
        if (panel != Panel::Empty && PtInRect(&card, p))
            return;
        dismiss();
        start = end = p;
        dragging = true;
        SetCapture(hwnd);
    }
    void finish(POINT p) {
        if (grip >= 0) {
            moveScroll(p);
            grip = -1;
            ReleaseCapture();
            return;
        }
        if (!dragging)
            return;
        dragging = false;
        ReleaseCapture();
        end = p;
        auto r = rectangle();
        select(r.right - r.left >= px(5) && r.bottom - r.top >= px(5) ? Mode::Area : Mode::Word);
    }
    bool render(HDC dc, RECT dirty) { return buffer.render(dc, dirty, *this); }
    bool render(HDC dc) { return render(dc, frame->local()); }
    void paint() {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(hwnd, &ps);
        if (dc && !render(dc, ps.rcPaint))
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        EndPaint(hwnd, &ps);
    }
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && IsWindowVisible(hwnd)) {
                // Don't leave a topmost still image over the desktop after Alt+Tab.
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            if (LOWORD(wp) != WA_INACTIVE && escapeFallback) {
                UnregisterHotKey(hwnd, 1);
                escapeFallback = false;
            }
            break;
        case WM_HOTKEY:
            if (wp == 1)
                DestroyWindow(hwnd);
            return 0;
        case WM_PAINT:
            paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_LBUTTONDOWN:
            begin(p);
            return 0;
        case WM_LBUTTONUP:
            finish(p);
            return 0;
        case WM_LBUTTONDBLCLK:
            if (hit(p) == Action::None && !PtInRect(&card, p)) {
                end = p;
                select(Mode::Sentence);
            }
            return 0;
        case WM_MOUSEMOVE: {
            auto before = hit(cursor);
            cursor = p;
            if (grip >= 0) {
                moveScroll(p);
                return 0;
            }
            if (dragging)
                updateDrag(p);
            else if (before != hit(cursor))
                refreshCard();
            if (panel == Panel::Empty && p.y > frame->height() - px(102))
                hideHint();
            return 0;
        }
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, hit(cursor) != Action::None ? IDC_HAND
                                           : PtInRect(&card, cursor)   ? IDC_ARROW
                                                                       : IDC_CROSS));
            return TRUE;
        case WM_CAPTURECHANGED:
            if (dragging) {
                updateDrag(start);
                dragging = false;
            }
            grip = -1;
            return 0;
        case WM_MOUSEWHEEL:
            if (!maxScroll)
                return 0;
            scrollTo(scroll - GET_WHEEL_DELTA_WPARAM(wp) * 54 / 120);
            return 0;
        case WM_RBUTTONDOWN:
            dismiss();
            return 0;
        case WM_KEYDOWN:
            if (maxScroll && (wp == VK_PRIOR || wp == VK_NEXT || wp == VK_HOME || wp == VK_END)) {
                int page = std::max(24, int((scrollTrack.bottom - scrollTrack.top) / scale) - 22);
                scrollTo(wp == VK_HOME  ? 0
                         : wp == VK_END ? maxScroll
                                        : scroll + (wp == VK_NEXT ? page : -page));
                return 0;
            }
            if (wp == VK_ESCAPE)
                DestroyWindow(hwnd);
            if (wp == 'C' && GetKeyState(VK_CONTROL) < 0)
                copy(Action::Copy);
            if (wp == VK_RETURN && panel == Panel::Local && phrasesEnabled)
                translateText();
            return 0;
        case WM_TIMER:
            if (wp == wordTimer) {
                KillTimer(hwnd, wordTimer);
                if (panel == Panel::Local && requested == Mode::Word && !phrase)
                    translateText(true);
                return 0;
            }
            copied = Action::None;
            KillTimer(hwnd, 1);
            refreshCard();
            return 0;
        case response:
            receive();
            return 0;
        case WM_DESTROY:
            if (escapeFallback)
                UnregisterHotKey(hwnd, 1);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
};
LRESULT CALLBACK dispatch(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    auto ui = reinterpret_cast<Ui*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return ui ? ui->handle(msg, wp, lp) : DefWindowProcW(window, msg, wp, lp);
}
} // namespace
