#include "config.h"
#include "profile.h"
#include <shellapi.h>
#include <commctrl.h>
#include "popup.h"
#include <windowsx.h>
#include <memory>
#include <delayimp.h>
namespace {
constexpr auto windowClass = L"TrayTranslate.Resident";
constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto runValue = L"TrayTranslate";
constexpr UINT callback = WM_APP + 10, done = WM_APP + 11;
constexpr int captureId = 100, startId = 102, exitId = 103, consentId = 105;
constexpr WORD defaultKey = MAKEWORD('Q', HOTKEYF_CONTROL | HOTKEYF_ALT);
WORD shortcut{};
bool active = false, testing = false, flowTest = false;
HWND owner{}, editor{}, keyControl{};
HANDLE process{}, watch{};
HICON logo{};
UINT recreated{};
NOTIFYICONDATAW icon{sizeof icon};
void warn(const wchar_t* text) {
    MessageBoxW(editor ? editor : owner, text, config::title, MB_OK | MB_ICONWARNING | MB_TOPMOST);
}
bool bind(WORD key, int id = 1) {
    BYTE f = HIBYTE(key);
    return LOBYTE(key) && (f & (HOTKEYF_CONTROL | HOTKEYF_ALT | HOTKEYF_SHIFT)) &&
           RegisterHotKey(owner, id,
                          MOD_NOREPEAT | ((f & HOTKEYF_CONTROL) ? MOD_CONTROL : 0) |
                              ((f & HOTKEYF_SHIFT) ? MOD_SHIFT : 0) | ((f & HOTKEYF_ALT) ? MOD_ALT : 0),
                          LOBYTE(key));
}
std::wstring describe() {
    if (!active)
        return L"Не назначено";
    std::wstring result;
    if (HIBYTE(shortcut) & HOTKEYF_CONTROL)
        result += L"Ctrl + ";
    if (HIBYTE(shortcut) & HOTKEYF_ALT)
        result += L"Alt + ";
    if (HIBYTE(shortcut) & HOTKEYF_SHIFT)
        result += L"Shift + ";
    auto c = LOBYTE(shortcut);
    if (c >= 'A' && c <= 'Z')
        return result + wchar_t(c);
    wchar_t name[80]{};
    GetKeyNameTextW((MapVirtualKeyW(c, MAPVK_VK_TO_VSC) << 16) |
                        ((HIBYTE(shortcut) & HOTKEYF_EXT) ? (1 << 24) : 0),
                    name, 80);
    return result + name;
}
HICON makeIcon() {
    int n = GetSystemMetrics(SM_CXSMICON);
    return static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, n, n, LR_DEFAULTCOLOR));
}
bool notify(DWORD action) {
    icon.hWnd = owner;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    icon.hIcon = logo;
    icon.uCallbackMessage = callback;
    wcscpy_s(icon.szTip, (std::wstring(L"Слово   •   ") + describe()).c_str());
    return Shell_NotifyIconW(action, &icon) != FALSE;
}
void releaseWorker() {
    if (watch) {
        UnregisterWaitEx(watch, INVALID_HANDLE_VALUE);
        watch = nullptr;
    }
    if (process) {
        CloseHandle(process);
        process = nullptr;
    }
}
void CALLBACK finished(void* context, BOOLEAN) {
    PostMessageW(static_cast<HWND>(context), done, 0, 0);
}
void capture() {
    if (editor) {
        SetForegroundWindow(editor);
        return;
    }
    if (process) {
        if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT)
            return;
        releaseWorker();
    }
    auto path = config::executable().parent_path() / L"TranslatorView.exe";
    STARTUPINFOW start{sizeof start};
    PROCESS_INFORMATION pi{};
    wchar_t probe[] = L"TranslatorView.exe --probe";
    if (!CreateProcessW(path.c_str(), flowTest ? probe : nullptr, nullptr, nullptr, FALSE, 0, nullptr,
                        nullptr, &start, &pi)) {
        if (flowTest)
            return;
        warn(L"Не удалось открыть TranslatorView.exe. Проверьте, что оба файла лежат в одной папке.");
        return;
    }
    CloseHandle(pi.hThread);
    process = pi.hProcess;
    AllowSetForegroundWindow(pi.dwProcessId);
    if (!RegisterWaitForSingleObject(&watch, process, finished, owner, INFINITE, WT_EXECUTEONLYONCE))
        watch = nullptr;
}
bool autoStart() {
    wchar_t value[32768];
    DWORD bytes = sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER, runKey, runValue, RRF_RT_REG_SZ, nullptr, value, &bytes) ==
           ERROR_SUCCESS;
}
void toggleAutoStart() {
    auto path = L"\"" + config::executable().wstring() + L"\"";
    auto status = autoStart() ? RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, runValue)
                              : RegSetKeyValueW(HKEY_CURRENT_USER, runKey, runValue, REG_SZ, path.c_str(),
                                                DWORD((path.size() + 1) * sizeof(wchar_t)));
    if (status != ERROR_SUCCESS)
        warn(L"Не удалось изменить автозапуск.");
}

std::unique_ptr<art::Runtime> drawing;
popup::Menu panel;
using popup::Item;
using popup::Page;
POINT panelAt{};
HFONT editFont{};
int menuDpi = 96;
bool modal = false;
int pixel(int dip) {
    return MulDiv(dip, menuDpi, 96);
}
void updatePanel(Page next) {
    panel.page = next;
    panel.hover = Item::None;
    panel.targets.clear();
    panel.hotkey = describe();
    panel.startup = autoStart();
    panel.allowed = false;
    for (auto source : profile::cloud)
        if (config::read(profile::consentKey(source)))
            panel.allowed = true;
    MONITORINFO info{sizeof info};
    GetMonitorInfoW(MonitorFromPoint(panelAt, MONITOR_DEFAULTTONEAREST), &info);
    auto work = info.rcWork;
    int w = pixel(panel.width), h = pixel(panel.height());
    int x = std::max<int>(work.left + 6, std::min<int>(work.right - w - 8, panelAt.x - w / 2));
    int y = panelAt.y - h - pixel(9);
    if (y < work.top + 6)
        y = std::min<int>(work.bottom - h - 8, panelAt.y + pixel(10));
    y = std::max<int>(work.top + 6, std::min<int>(work.bottom - h - 8, y));
    SetWindowPos(editor, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    HRGN shape = CreateRoundRectRgn(0, 0, w + 1, h + 1, pixel(38), pixel(38));
    if (!SetWindowRgn(editor, shape, FALSE))
        DeleteObject(shape);
    if (next == Page::Keys) {
        SendMessageW(keyControl, HKM_SETHOTKEY, shortcut, 0);
        ShowWindow(keyControl, SW_SHOW);
        SetFocus(keyControl);
    } else {
        SetFocus(editor);
        ShowWindow(keyControl, SW_HIDE);
    }
    InvalidateRect(editor, nullptr, FALSE);
}
void applyKey() {
    WORD key = WORD(SendMessageW(keyControl, HKM_GETHOTKEY, 0, 0));
    if (!active || key != shortcut) {
        if (active)
            UnregisterHotKey(owner, 1);
        if (!bind(key)) {
            active = bind(shortcut);
            modal = true;
            warn(L"Сочетание занято или не содержит Ctrl, Alt или Shift. Выберите другое.");
            modal = false;
            SetFocus(keyControl);
            return;
        }
        shortcut = key;
        active = true;
        if (!config::save(L"Hotkey", key)) {
            modal = true;
            warn(L"Сочетание действует до выхода из приложения.");
            modal = false;
        }
        notify(NIM_MODIFY);
    }
    updatePanel(Page::Main);
}
void activate(Item id) {
    switch (id) {
    case Item::Close:
        DestroyWindow(editor);
        break;
    case Item::Capture:
        DestroyWindow(editor);
        PostMessageW(owner, WM_COMMAND, captureId, 0);
        break;
    case Item::Launcher:
        DestroyWindow(editor);
        if (!config::start(L"Slovo.exe"))
            warn(L"Не удалось запустить Slovo.exe.");
        break;
    case Item::Keys:
        updatePanel(Page::Keys);
        break;
    case Item::Back:
        updatePanel(Page::Main);
        break;
    case Item::Apply:
        applyKey();
        break;
    case Item::Help:
        updatePanel(Page::Help);
        break;
    case Item::Exit:
        PostMessageW(owner, WM_COMMAND, exitId, 0);
        break;
    case Item::Start:
    case Item::Consent:
        modal = true;
        SendMessageW(owner, WM_COMMAND, id == Item::Start ? startId : consentId, 0);
        modal = false;
        updatePanel(Page::Main);
        break;
    default:
        break;
    }
}
void menuKey(WPARAM key) {
    if (key == VK_ESCAPE) {
        activate(panel.page == Page::Main ? Item::Close : Item::Back);
        return;
    }
    if (key == VK_RETURN || key == VK_SPACE) {
        if (panel.page == Page::Keys && key == VK_RETURN)
            activate(Item::Apply);
        else if (panel.hover != Item::None)
            activate(panel.hover);
        return;
    }
    if (panel.targets.empty())
        return;
    int step = key == VK_UP || (key == VK_TAB && GetKeyState(VK_SHIFT) < 0) ? -1 : 1;
    int count = int(panel.targets.size()), index = 0;
    for (int i = 0; i < count; ++i)
        if (panel.targets[i].item == panel.hover)
            index = i;
    panel.hover = panel.targets[(index + step + count) % count].item;
    InvalidateRect(editor, nullptr, FALSE);
}
LRESULT CALLBACK settings(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto underMouse = [&] {
        return panel.hit(MulDiv(GET_X_LPARAM(lp), 96, menuDpi), MulDiv(GET_Y_LPARAM(lp), 96, menuDpi));
    };
    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !modal && IsWindowVisible(hwnd))
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(hwnd, &ps);
        int w = pixel(panel.width), h = pixel(panel.height());
        auto buffer = CreateCompatibleDC(dc);
        auto bitmap = CreateCompatibleBitmap(dc, w, h);
        auto prev = SelectObject(buffer, bitmap);
        {
            art::Painter p(buffer);
            p.origin(0, 0, menuDpi / 96.f);
            p.fill({0, 0, panel.width, panel.height()}, art::white);
            panel.draw(p);
        }
        BitBlt(dc, 0, 0, w, h, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, prev);
        DeleteObject(bitmap);
        DeleteDC(buffer);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE: {
        auto id = underMouse();
        if (panel.hover != id) {
            panel.hover = id;
            InvalidateRect(hwnd, nullptr, FALSE);
            TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&track);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        panel.hover = Item::None;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && reinterpret_cast<HWND>(wp) == hwnd) {
            SetCursor(LoadCursorW(nullptr, panel.hover == Item::None ? IDC_ARROW : IDC_HAND));
            return TRUE;
        }
        break;
    case WM_LBUTTONUP:
        activate(underMouse());
        return 0;
    case WM_KEYDOWN:
        menuKey(wp);
        return 0;
    case WM_DESTROY:
        editor = nullptr;
        return 0;
    case WM_NCDESTROY:
        if (editFont)
            DeleteObject(editFont);
        editFont = nullptr;
        keyControl = nullptr;
        drawing.reset();
        __FUnloadDelayLoadedDLL2("gdiplus.dll");
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
void menu(Page page = Page::Main) {
    if (editor) {
        SetForegroundWindow(editor);
        updatePanel(page);
        return;
    }
    INITCOMMONCONTROLSEX controls{sizeof controls, ICC_HOTKEY_CLASS};
    InitCommonControlsEx(&controls);
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = settings;
    cls.lpszClassName = L"TrayTranslate.Panel";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.style = CS_DROPSHADOW;
    RegisterClassW(&cls);
    GetCursorPos(&panelAt);
    drawing = std::make_unique<art::Runtime>();
    editor = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, cls.lpszClassName,
                             L"Слово · Перевод с экрана", WS_POPUP | WS_CLIPCHILDREN, panelAt.x, panelAt.y,
                             1, 1, nullptr, nullptr, cls.hInstance, nullptr);
    if (!editor) {
        drawing.reset();
        warn(L"Не удалось открыть меню.");
        return;
    }
    menuDpi = GetDpiForWindow(editor);
    auto r = panel.input;
    keyControl = CreateWindowExW(0, HOTKEY_CLASSW, L"", WS_CHILD | WS_TABSTOP, pixel(r.x), pixel(r.y),
                                 pixel(r.w), pixel(r.h), editor, nullptr, cls.hInstance, nullptr);
    editFont = CreateFontW(-pixel(18), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(keyControl, WM_SETFONT, (WPARAM)editFont, TRUE);
    updatePanel(page);
    SetWindowPos(editor, HWND_TOPMOST, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(editor);
    SetFocus(page == Page::Keys ? keyControl : editor);
    UpdateWindow(editor);
}
LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == callback) {
        if (lp == WM_RBUTTONUP)
            menu();
        else if (lp == WM_LBUTTONUP)
            capture();
        return 0;
    }
    if (msg == WM_HOTKEY) {
        if (editor && panel.page != Page::Keys && !modal)
            DestroyWindow(editor);
        capture();
        return 0;
    }
    if (msg == done) {
        if (process && WaitForSingleObject(process, 0) == WAIT_OBJECT_0)
            releaseWorker();
        return 0;
    }
    if (msg == recreated && recreated) {
        notify(NIM_ADD);
        return 0;
    }
    if (msg == WM_COMMAND) {
        switch (LOWORD(wp)) {
        case captureId:
            capture();
            break;
        case startId:
            toggleAutoStart();
            break;
        case consentId:
            for (auto source : profile::cloud)
                if (!config::save(profile::consentKey(source), 0)) {
                    warn(L"Не удалось сбросить разрешение.");
                    break;
                }
            break;
        case exitId:
            if (auto launch = FindWindowW(L"TrayTranslate.Launcher", config::title))
                PostMessageW(launch, WM_CLOSE, 0, 0);
            DestroyWindow(hwnd);
            break;
        }
        return 0;
    }
    if (msg == WM_DESTROY) {
        if (editor)
            DestroyWindow(editor);
        releaseWorker();
        UnregisterHotKey(hwnd, 1);
        notify(NIM_DELETE);
        DestroyIcon(logo);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR args, int) {
    config::dpi();
    flowTest = wcscmp(args, L"--test-flow") == 0;
    auto menuTest = wcscmp(args, L"--test-menu") == 0;
    testing = menuTest || flowTest || wcscmp(args, L"--test") == 0;
    auto mutex = CreateMutexW(nullptr, FALSE,
                              testing ? L"Local\\TrayTranslate.Test" : L"Local\\TrayTranslate.Resident");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (mutex && !testing)
            config::start(L"Slovo.exe");
        return 0;
    }
    recreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = procedure;
    cls.lpszClassName = windowClass;
    RegisterClassW(&cls);
    owner =
        CreateWindowExW(0, windowClass, config::title, 0, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!owner)
        return 2;
    logo = makeIcon();
    shortcut = testing ? MAKEWORD(VK_F10, HOTKEYF_CONTROL | HOTKEYF_ALT | HOTKEYF_SHIFT)
                       : WORD(config::read(L"Hotkey", defaultKey));
    active = bind(shortcut);
    bool added = notify(NIM_ADD);
    if (menuTest) {
        SendMessageW(owner, callback, 1, WM_RBUTTONUP);
        if (!added || !logo || !IsWindowVisible(editor) || panel.targets.empty())
            return 11;
        auto click = [](Item id) {
            auto actions = panel.targets;
            for (auto& item : actions)
                if (item.item == id) {
                    auto b = item.box;
                    SendMessageW(editor, WM_LBUTTONUP, 0, MAKELPARAM(pixel(b.cx()), pixel(b.cy())));
                    if (editor)
                        UpdateWindow(editor);
                    return true;
                }
            return false;
        };
        if (!click(Item::Keys) || !IsWindowVisible(keyControl) ||
            SendMessageW(keyControl, HKM_GETHOTKEY, 0, 0) != shortcut)
            return 12;
        if (!click(Item::Back) || !click(Item::Help) || panel.page != Page::Help)
            return 13;
        if (!click(Item::Back) || !click(Item::Close) || editor)
            return 14;
        for (int i = 0; i < 3; ++i) {
            SendMessageW(owner, callback, 1, WM_RBUTTONUP);
            if (!click(Item::Close) || editor)
                return 15;
        }
        Sleep(1500);
        DestroyWindow(owner);
        return 0;
    }
    if (flowTest) {
        DWORD status = 99;
        SendMessageW(owner, WM_HOTKEY, 1, 0);
        auto first = process;
        SendMessageW(owner, WM_HOTKEY, 1, 0);
        if (process && process == first && WaitForSingleObject(process, 6000) == WAIT_OBJECT_0)
            GetExitCodeProcess(process, &status);
        DestroyWindow(owner);
        return added && active ? static_cast<int>(status) : 98;
    }
    if (testing) {
        bool conflict = bind(shortcut, 2);
        Sleep(1600);
        DestroyWindow(owner);
        auto rebind = RegisterHotKey(nullptr, 3, MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F10);
        UnregisterHotKey(nullptr, 3);
        return !added ? 3 : !active ? 4 : conflict ? 5 : !rebind ? 6 : 0;
    }
    if (!added) {
        warn(L"Не удалось добавить значок в область уведомлений.");
        DestroyWindow(owner);
        return 3;
    }
    if (!active) {
        warn(L"Сочетание клавиш занято. Выберите другое.");
        menu(Page::Keys);
    }
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (editor && msg.hwnd == keyControl && msg.message == WM_KEYDOWN &&
            (msg.wParam == VK_ESCAPE || msg.wParam == VK_RETURN)) {
            menuKey(msg.wParam);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(mutex);
    return 0;
}
