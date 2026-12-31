#include "launcher.h"
#include <windowsx.h>
#include <commctrl.h>
#include <winrt/base.h>
#include <dwmapi.h>
#include <atomic>
#include <thread>

namespace launcher {
constexpr auto clsName = L"SnapLex.Launcher";
HWND resident() {
    return FindWindowW(L"SnapLex.Resident", config::title);
}
std::wstring value(HWND field) {
    std::wstring s(GetWindowTextLengthW(field) + 1, L'\0');
    s.resize(GetWindowTextW(field, s.data(), int(s.size())));
    return s;
}
bool copy(HWND window, const std::wstring& text) {
    auto len = (text.size() + 1) * sizeof(wchar_t);
    auto mem = GlobalAlloc(GMEM_MOVEABLE, len);
    if (!mem)
        return false;
    bool ok = false;
    if (auto ptr = GlobalLock(mem)) {
        memcpy(ptr, text.c_str(), len);
        GlobalUnlock(mem);
        if (OpenClipboard(window)) {
            ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
            CloseClipboard();
        }
    }
    if (!ok)
        GlobalFree(mem);
    return ok;
}
struct App : Panel {
    profile::Store store;
    HWND hwnd{}, find{}, secret{}, area{};
    HFONT font{};
    float zoom = 1;
    int pressed{};
    bool initialized = false;
    models::Library library;
    std::atomic<uint64_t> downloaded{};
    std::atomic<bool> finished{};
    std::wstring installError;
    bool closing = false;
    std::jthread worker;
    ~App() {
        if (font)
            DeleteObject(font);
    }
    int px(int n) const { return int(std::lround(n * zoom)); }
    void invalidate() { InvalidateRect(hwnd, nullptr, FALSE); }
    void warn(const wchar_t* text) { MessageBoxW(hwnd, text, config::title, MB_ICONWARNING); }
    void report(std::wstring msg) {
        status = std::move(msg);
        SetTimer(hwnd, 1, 2600, nullptr);
        invalidate();
    }
    void readModels() {
        active = models::selected();
        local = active != models::Kind::None;
        for (int i = 0; i < models::modelCount; i++)
            installed[i] = library.state(models::catalog[i]);
    }
    bool switchModel(models::Kind next) {
        if (next != models::Kind::None && !models::runtime()) {
            warn(L"Не найдены библиотеки. Восстановите папку opus из архива приложения.");
            return false;
        }
        if (!models::choose(next)) {
            warn(L"Не удалось сохранить настройку.");
            return false;
        }
        readModels();
        invalidate();
        return true;
    }
    void modelAction(int index, bool erase) {
        auto& spec = models::catalog[index];
        auto state = library.state(spec);
        if (erase) {
            if (state != models::Status::Installed)
                return;
            bool isActive = active == spec.kind;
            std::wstring question = L"Удалить " + std::wstring(spec.name) + L" с компьютера? Освободится " +
                                    std::to_wstring(spec.megabytes()) + L" МБ.";
            if (isActive)
                question += L"\n\nЛокальный режим отключится. Снова будут действовать настройки "
                            L"онлайн-переводчиков.";
            if (MessageBoxW(hwnd, question.c_str(), config::title,
                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                return;
            if (!library.erase(spec)) {
                readModels();
                warn(L"Не удалось удалить модель. Закройте открытый снимок и повторите попытку.");
            } else {
                if (isActive)
                    switchModel(models::Kind::None);
                readModels();
                report(L"Модель удалена.");
            }
        } else if (state == models::Status::Installed) {
            auto next = active == spec.kind ? models::Kind::None : spec.kind;
            if (switchModel(next))
                report(local ? L"Локальная модель выбрана. Она загрузится при переводе фразы."
                             : L"Снова действуют настройки раздела «Переводчики».");
        } else if (downloading < 0) {
            if (!models::runtime()) {
                warn(L"Для работы моделей восстановите папку opus из архива приложения.");
                return;
            }
            downloading = index;
            downloaded = 0;
            received = 0;
            finished = false;
            cancelling = false;
            installError.clear();
            try {
                if (!SetTimer(hwnd, 2, 100, nullptr))
                    throw std::runtime_error("timer");
                worker = std::jthread([this, index](std::stop_token stop) {
                    try {
                        library.install(models::catalog[index], stop,
                                        [this](uint64_t bytes) { downloaded = bytes; });
                    } catch (const models::Error& e) {
                        installError = e.message;
                    } catch (...) {
                        installError = L"Не удалось установить модель.";
                    }
                    finished = true;
                });
            } catch (...) {
                KillTimer(hwnd, 2);
                downloading = -1;
                warn(L"Не удалось запустить загрузку.");
            }
        }
        invalidate();
    }
    void progress() {
        if (downloading < 0)
            return;
        if (!finished) {
            auto bytes = downloaded.load();
            if (bytes != received) {
                received = bytes;
                if (page == Neural)
                    invalidate();
            }
            return;
        }
        KillTimer(hwnd, 2);
        worker.join();
        int index = downloading;
        downloading = -1;
        readModels();
        invalidate();
        if (closing) {
            DestroyWindow(hwnd);
            return;
        }
        if (installError.empty()) {
            report(active == models::catalog[index].kind ? L"Модель восстановлена."
                   : local ? L"Модель установлена. Чтобы сменить модель, нажмите «Выбрать»."
                           : L"Модель установлена. Для перевода без сети нажмите «Включить».");
        } else if (cancelling)
            report(L"Установка отменена.");
        else
            warn(installError.c_str());
    }
    void cancelInstall() {
        if (downloading < 0)
            return;
        cancelling = true;
        worker.request_stop();
        invalidate();
    }
    void reload() {
        auto old = offset;
        try {
            rows = store.history();
            historyError = false;
        } catch (...) {
            rows.clear();
            historyError = true;
        }
        filter(value(find));
        if (!filtered.empty())
            offset = std::min(old, int((filtered.size() - 1) / count) * count);
        recording = profile::recording();
        invalidate();
    }
    void layout(int dpi, RECT suggested) {
        MONITORINFO m{sizeof m};
        GetMonitorInfoW(MonitorFromRect(&suggested, MONITOR_DEFAULTTONEAREST), &m);
        auto work = m.rcWork;
        zoom = std::min(
            {dpi / 96.f, (work.right - work.left - 14.f) / W, (work.bottom - work.top - 14.f) / H});
        int left = suggested.left, top = suggested.top;
        if (!initialized) {
            left = (work.left + work.right - px(W)) / 2;
            top = (work.top + work.bottom - px(H)) / 2;
        }
        SetWindowPos(hwnd, nullptr, left, top, px(W), px(H), SWP_NOZORDER | SWP_NOACTIVATE);
        auto shape = CreateRoundRectRgn(0, 0, px(W) + 1, px(H) + 1, px(33), px(33));
        if (!SetWindowRgn(hwnd, shape, TRUE))
            DeleteObject(shape);
        auto prev = font;
        font = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                           0, L"Segoe UI");
        auto pos = [&](HWND field, Box b) {
            SendMessageW(field, WM_SETFONT, WPARAM(font), FALSE);
            MoveWindow(field, px(b.x), px(b.y + 1), px(b.w), px(b.h - 1), TRUE);
        };
        pos(find, search);
        pos(secret, key);
        pos(area, identity);
        if (prev)
            DeleteObject(prev);
    }
    void selectPage(int id) {
        page = id;
        expandedModel = -1;
        status.clear();
        hover = None;
        targets.clear();
        scroll = 0;
        SetFocus(hwnd);
        if (page == History)
            reload();
        bool credentials = page == Providers && provider != Engine::Memory;
        SetWindowTextW(secret, L"");
        SendMessageW(secret, EM_EMPTYUNDOBUFFER, 0, 0);
        if (page == Providers) {
            auto info = store.account(provider);
            saved = info.valid(provider);
            withEmail = profile::useEmail();
            allowed = config::read(profile::consentKey(provider)) == 1;
            SetWindowTextW(area, info.id.c_str());
            SendMessageW(area, EM_EMPTYUNDOBUFFER, 0, 0);
            SendMessageW(area, EM_SETCUEBANNER, FALSE,
                         LPARAM(provider == Engine::Memory       ? L"name@example.com"
                                : provider == Engine::Cloudflare ? L"Идентификатор аккаунта Cloudflare"
                                                                 : L"Идентификатор ключа Lara Translate"));
            SendMessageW(secret, EM_SETCUEBANNER, FALSE,
                         LPARAM(saved                            ? L"Сохранённый ключ"
                                : provider == Engine::Cloudflare ? L"Введите токен"
                                                                 : L"Введите секретный ключ"));
        }
        ShowWindow(find, page == History ? SW_SHOW : SW_HIDE);
        ShowWindow(secret, credentials ? SW_SHOW : SW_HIDE);
        ShowWindow(area, page == Providers ? SW_SHOW : SW_HIDE);
        invalidate();
    }
    void init(HWND window) {
        hwnd = window;
        auto edit = [&](DWORD flags, int maxLen, const wchar_t* hint) {
            auto h = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | WS_TABSTOP | flags, 0, 0,
                                     1, 1, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!h)
                throw std::runtime_error("editor");
            SendMessageW(h, EM_SETLIMITTEXT, maxLen, 0);
            SendMessageW(h, EM_SETCUEBANNER, FALSE, LPARAM(hint));
            return h;
        };
        find = edit(0, 200, L"Поиск по истории");
        secret = edit(ES_PASSWORD, 512, L"Введите ключ API");
        area = edit(0, 254, L"");
        readModels();
        routes = profile::Routes::read();
        RECT bounds{};
        GetWindowRect(hwnd, &bounds);
        layout(GetDpiForWindow(hwnd), bounds);
        selectPage(History);
        initialized = true;
    }
    bool saveAccount() {
        bool memory = provider == Engine::Memory;
        auto existing = store.account(provider);
        profile::Account next{value(secret), value(area)};
        if (next.key.empty() && !memory)
            next.key = existing.key;
        if (!next.valid(provider)) {
            warn(memory ? L"Введите действующий адрес электронной почты."
                 : provider == Engine::Cloudflare
                     ? L"Проверьте Account ID (32 символа от 0 до 9 и от A до F) и токен Workers AI."
                     : L"Введите Access Key ID и Access Key Secret из кабинета Lara Translate.");
            return false;
        }
        bool changed = next.id != existing.id || next.key != existing.key;
        if (changed || (memory && !withEmail)) {
            if (!config::save(profile::consentKey(provider), 0)) {
                warn(L"Не удалось обновить разрешение.");
                return false;
            }
            allowed = false;
        }
        if (changed && !store.save(provider, next)) {
            warn(L"Не удалось сохранить данные в профиле Windows.");
            return false;
        }
        if (memory && !config::save(L"MyMemoryEmail", 1)) {
            warn(L"Не удалось включить почту.");
            return false;
        }
        selectPage(Providers);
        return true;
    }
    void toggleSource(bool word) {
        bool on = !routes.enabled(provider, word);
        if (on && provider != Engine::Memory &&
            (!saved || !value(secret).empty() || value(area) != store.account(provider).id))
            if (!saveAccount())
                return;
        auto updated = routes;
        updated.set(provider, word, on);
        if (!updated.save()) {
            warn(L"Не удалось изменить настройки перевода.");
            return;
        }
        routes = updated;
        if (local)
            report(L"Настройка сохранена. Для онлайн-перевода выключите локальный режим.");
    }
    void act(int id) {
        if (id == None || closing)
            return;
        status.clear();
        if (id >= ModelInfo && id < ModelInfo + models::modelCount && page == Neural) {
            toggleModelInfo(id - ModelInfo);
            hover = id;
            invalidate();
            return;
        }
        if (id >= ModelAction && id < ModelAction + models::modelCount) {
            modelAction(id - ModelAction, false);
            return;
        }
        if (id >= ModelDelete && id < ModelDelete + models::modelCount) {
            modelAction(id - ModelDelete, true);
            return;
        }
        if (id >= Row0 && id < Row0 + count && offset + id - Row0 < int(filtered.size())) {
            selected = filtered[offset + id - Row0];
            selectPage(Detail);
            return;
        }
        switch (id) {
        case Close:
            if (downloading >= 0) {
                if (!cancelling &&
                    MessageBoxW(hwnd,
                                L"Отменить установку и закрыть лаунчер? Для продолжения загрузки можно "
                                L"свернуть окно.",
                                config::title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                    return;
                if (downloading >= 0) {
                    closing = true;
                    cancelInstall();
                    return;
                }
            }
            DestroyWindow(hwnd);
            return;
        case Minimize:
            ShowWindow(hwnd, SW_MINIMIZE);
            return;
        case Capture:
            if (auto tray = resident()) {
                ShowWindow(hwnd, downloading >= 0 ? SW_MINIMIZE : SW_HIDE);
                DwmFlush();
                DWORD pid{};
                GetWindowThreadProcessId(tray, &pid);
                AllowSetForegroundWindow(pid);
                PostMessageW(tray, WM_COMMAND, 100, 0);
                if (downloading < 0)
                    DestroyWindow(hwnd);
            } else
                warn(L"Переводчик в трее не запущен. Откройте SnapLexTray.exe.");
            return;
        case History:
        case Back:
            selectPage(History);
            break;
        case Providers:
            selectPage(Providers);
            break;
        case Neural:
            readModels();
            selectPage(Neural);
            break;
        case Previous:
            offset = std::max(0, offset - count);
            break;
        case Next:
            if (offset + count < int(filtered.size()))
                offset += count;
            break;
        case Record:
            if (config::save(L"History", !recording))
                recording = !recording;
            else
                warn(L"Не удалось сохранить настройку.");
            break;
        case Clear:
            if (MessageBoxW(hwnd, L"Удалить все переводы из истории на этом компьютере?",
                            L"Очистить историю", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                if (!store.clear())
                    warn(L"Не удалось очистить историю.");
                SetWindowTextW(find, L"");
                reload();
            }
            break;
        case CopyResult:
        case CopySource:
            if (copy(hwnd, id == CopyResult ? rows[selected].translation : rows[selected].original))
                report(L"Скопировано в буфер обмена");
            else
                warn(L"Не удалось скопировать текст.");
            break;
        case DisableMissing:
            switchModel(models::Kind::None);
            break;
        case CancelDownload:
            cancelInstall();
            break;
        case Memory:
        case Cloudflare:
        case Lara:
            if (provider != Engine(id - Memory)) {
                provider = Engine(id - Memory);
                selectPage(Providers);
            }
            break;
        case Words:
        case Phrases:
            toggleSource(id == Words);
            break;
        case Email:
            if (withEmail) {
                if (config::save(L"MyMemoryEmail", 0)) {
                    withEmail = false;
                    report(L"Отправка адреса выключена. Почта сохранена на компьютере.");
                } else
                    warn(L"Не удалось отключить почту.");
                break;
            }
            [[fallthrough]];
        case Choose:
            if (saveAccount())
                report(provider == Engine::Memory
                           ? L"Почта сохранена. Она будет отправляться только в MyMemory."
                       : (routes.enabled(provider, true) || routes.enabled(provider, false))
                           ? L"Ключ сохранён."
                           : L"Ключ сохранён. Включите перевод слов или фраз выше.");
            break;
        case Reset:
            if (config::save(profile::consentKey(provider), 0)) {
                allowed = false;
                report(L"При следующем переводе потребуется разрешение.");
            } else
                warn(L"Не удалось сбросить доступ.");
            break;
        case Forget: {
            bool memory = provider == Engine::Memory;
            if (MessageBoxW(hwnd,
                            memory ? L"Удалить сохранённый адрес MyMemory?"
                                   : L"Удалить сохранённый ключ этого сервиса?",
                            config::title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                break;
            auto updated = routes;
            if (!memory) {
                updated.set(provider, true, false);
                updated.set(provider, false, false);
            }
            if (!config::save(profile::consentKey(provider), 0) ||
                !(memory ? config::save(L"MyMemoryEmail", 0) : updated.save())) {
                warn(L"Не удалось отключить доступ.");
                break;
            }
            routes = updated;
            bool removed = store.forget(provider);
            selectPage(Providers);
            if (removed)
                report(L"Данные удалены с этого компьютера.");
            else
                warn(L"Не удалось удалить данные.");
            break;
        }
        }
        invalidate();
    }
    int at(POINT v) const { return hit(int(std::floor(v.x / zoom)), int(std::floor(v.y / zoom))); }
    void cycle(bool back) {
        if (targets.empty())
            return;
        int n = int(targets.size());
        int index = back ? 0 : -1;
        for (int i = 0; i < n; i++)
            if (targets[i].second == hover)
                index = i;
        hover = targets[(index + n + (back ? -1 : 1)) % n].second;
        invalidate();
    }
    LRESULT message(UINT msg, WPARAM wp, LPARAM lp) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (msg) {
        case WM_NCHITTEST:
            ScreenToClient(hwnd, &pt);
            return at(pt) == None && (pt.y < px(90) || pt.x < px(side)) ? HTCAPTION : HTCLIENT;
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE) {
                if (page == History)
                    reload();
                if (page == Providers) {
                    allowed = config::read(profile::consentKey(provider)) == 1;
                    invalidate();
                }
            }
            break;
        case WM_DPICHANGED:
            layout(HIWORD(wp), *reinterpret_cast<RECT*>(lp));
            return 0;
        case WM_COMMAND:
            if ((HWND)lp == find && HIWORD(wp) == EN_CHANGE) {
                filter(value(find));
                invalidate();
            }
            return 0;
        case WM_CTLCOLOREDIT:
            SetTextColor(HDC(wp), RGB(32, 40, 76));
            SetBkColor(HDC(wp), RGB(255, 255, 255));
            return LRESULT(GetStockObject(WHITE_BRUSH));
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dc = BeginPaint(hwnd, &ps);
            auto back = CreateCompatibleDC(dc);
            auto bmp = CreateCompatibleBitmap(dc, px(W), px(H));
            auto old = SelectObject(back, bmp);
            {
                Painter p(back);
                p.origin(0, 0, zoom);
                draw(p);
            }
            BitBlt(dc, 0, 0, px(W), px(H), back, 0, 0, SRCCOPY);
            SelectObject(back, old);
            DeleteObject(bmp);
            DeleteDC(back);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (hover != at(pt)) {
                hover = at(pt);
                invalidate();
                TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&track);
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && HWND(wp) == hwnd) {
                POINT cursor{};
                GetCursorPos(&cursor);
                ScreenToClient(hwnd, &cursor);
                SetCursor(LoadCursorW(nullptr, at(cursor) == None ? IDC_ARROW : IDC_HAND));
                return TRUE;
            }
            break;
        case WM_MOUSELEAVE:
            hover = 0;
            invalidate();
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            pressed = at(pt);
            if (pressed)
                SetCapture(hwnd);
            return 0;
        case WM_LBUTTONUP: {
            auto id = pressed;
            pressed = 0;
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (id == at(pt))
                act(id);
            return 0;
        }
        case WM_CAPTURECHANGED:
            pressed = 0;
            return 0;
        case WM_MOUSEWHEEL:
            if (page == History)
                act(GET_WHEEL_DELTA_WPARAM(wp) < 0 ? Next : Previous);
            if (page == Detail) {
                scroll = std::clamp(scroll - GET_WHEEL_DELTA_WPARAM(wp) * 60 / 120, 0, limit);
                invalidate();
            }
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_RETURN || wp == VK_SPACE)
                act(hover);
            if (wp == VK_DOWN || wp == VK_UP)
                cycle(wp == VK_UP);
            if (wp == VK_NEXT || wp == VK_PRIOR) {
                if (page == History)
                    act(wp == VK_NEXT ? Next : Previous);
                if (page == Detail) {
                    scroll = std::clamp(scroll + (wp == VK_NEXT ? 300 : -300), 0, limit);
                    invalidate();
                }
            }
            return 0;
        case WM_CLOSE:
            act(Close);
            return 0;
        case WM_TIMER:
            if (wp == 2) {
                progress();
                return 0;
            }
            KillTimer(hwnd, 1);
            status.clear();
            invalidate();
            return 0;
        case WM_DESTROY:
            if (worker.joinable())
                worker.request_stop();
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
};
LRESULT CALLBACK dispatch(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto app = reinterpret_cast<App*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (app && app->initialized)
        return app->message(msg, wp, lp);
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace launcher

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) try {
    using namespace launcher;
    config::dpi();
    if (auto other = FindWindowW(clsName, config::title)) {
        if (IsIconic(other))
            ShowWindow(other, SW_RESTORE);
        SetForegroundWindow(other);
        return 0;
    }
    if (!resident() && !config::start(L"SnapLexTray.exe")) {
        MessageBoxW(nullptr, L"Не удалось запустить SnapLexTray.exe.", config::title, MB_ICONERROR);
        return 1;
    }
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    Runtime runtime;
    App app;
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = dispatch;
    cls.lpszClassName = clsName;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
    cls.style = CS_DROPSHADOW;
    RegisterClassW(&cls);
    POINT pt{};
    GetCursorPos(&pt);
    auto hwnd = CreateWindowExW(WS_EX_APPWINDOW, clsName, config::title,
                                WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, pt.x, pt.y, 1, 1,
                                nullptr, nullptr, instance, nullptr);
    if (!hwnd)
        return 2;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)&app);
    app.init(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    UpdateWindow(hwnd);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) {
                if (app.page == Neural && app.expandedModel >= 0)
                    app.act(ModelInfo + app.expandedModel);
                else
                    app.act(app.page == Detail ? Back : Close);
                continue;
            }
            if (msg.wParam == VK_TAB) {
                bool shift = GetKeyState(VK_SHIFT) < 0;
                if (msg.hwnd == app.area && IsWindowVisible(app.secret) && !shift)
                    SetFocus(app.secret);
                else if (msg.hwnd == app.secret && shift)
                    SetFocus(app.area);
                else if (msg.hwnd == hwnd && app.hover == None && IsWindowVisible(app.area))
                    SetFocus(app.area);
                else if (msg.hwnd == hwnd && app.hover == None && IsWindowVisible(app.find))
                    SetFocus(app.find);
                else {
                    SetFocus(hwnd);
                    app.cycle(shift);
                }
                continue;
            }
            if (msg.wParam == VK_RETURN && (msg.hwnd == app.area || msg.hwnd == app.secret)) {
                app.act(Choose);
                continue;
            }
            if (msg.wParam == 'F' && GetKeyState(VK_CONTROL) < 0 && app.page == History) {
                SetFocus(app.find);
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
} catch (...) {
    MessageBoxW(nullptr, L"Не удалось открыть лаунчер.", config::title, MB_ICONWARNING);
    return 3;
}
