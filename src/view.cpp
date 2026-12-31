#include "view.h"
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR args, int) try {
    config::dpi();
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    auto shot = std::make_shared<screen::Frame>(screen::capture());
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = dispatch;
    cls.lpszClassName = L"TrayTranslate.Frame";
    cls.style = CS_DBLCLKS;
    RegisterClassW(&cls);
    auto window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, cls.lpszClassName, config::title,
                                  WS_POPUP, shot->bounds.left, shot->bounds.top, shot->width(),
                                  shot->height(), nullptr, nullptr, instance, nullptr);
    winrt::check_bool(window != nullptr);
    Ui ui;
    ui.init(window, shot, true);
    SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)&ui);
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(window);
    // Some games retain keyboard focus until the first click. Esc must still close the snapshot.
    if (GetForegroundWindow() != window)
        ui.escapeFallback = RegisterHotKey(window, 1, MOD_NOREPEAT, VK_ESCAPE) != FALSE;
    UpdateWindow(window);
    if (wcscmp(args, L"--probe") == 0) {
        bool focused = GetForegroundWindow() == window;
        bool fallback = ui.escapeFallback;
        bool visible = IsWindowVisible(window);
        if (focused)
            SendMessageW(window, WM_KEYDOWN, VK_ESCAPE, 0);
        else
            SendMessageW(window, WM_HOTKEY, 1, 0);
        return !visible ? 4 : !focused && !fallback ? 2 : IsWindow(window) ? 3 : 0;
    }
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
} catch (...) {
    if (wcscmp(args, L"--probe") == 0)
        return 1;
    MessageBoxW(nullptr,
                L"Не удалось захватить экран. Попробуйте оконный режим без рамок. Некоторые окна защищены "
                L"от захвата.",
                config::title, MB_ICONWARNING | MB_TOPMOST);
    return 1;
}
