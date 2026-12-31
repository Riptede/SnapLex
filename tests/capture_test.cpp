#include "frame.h"
#include "ocr.h"
#include "config.h"
#include <winrt/base.h>
#include <iostream>
#include <chrono>
LRESULT CALLBACK example(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg != WM_PAINT)
        return DefWindowProcW(window, msg, wp, lp);
    PAINTSTRUCT ps{};
    auto dc = BeginPaint(window, &ps);
    FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(WHITE_BRUSH));
    auto font = CreateFontW(-32, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0,
                            L"Segoe UI");
    auto old = SelectObject(dc, font);
    TextOutW(dc, 40, 40, L"They gave up.", 13);
    SelectObject(dc, old);
    DeleteObject(font);
    EndPaint(window, &ps);
    return 0;
}
int wmain(int argc, wchar_t**) try {
    config::dpi();
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (argc > 1) {
        auto start = GetTickCount64();
        auto shot = screen::capture();
        std::cout << "Monitor: " << shot.width() << "x" << shot.height() << " " << GetTickCount64() - start
                  << " ms\n";
        return 0;
    }
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = example;
    wc.lpszClassName = L"TrayTranslate.Example";
    RegisterClassW(&wc);
    HWND window = CreateWindowW(wc.lpszClassName, L"OCR sample", WS_POPUP | WS_VISIBLE, 80, 80, 400, 150,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (!window)
        return 1;
    UpdateWindow(window);
    auto start = GetTickCount64();
    auto shot = screen::capture(window);
    std::cout << "Capture: " << GetTickCount64() - start << " ms, " << shot.width() << "x" << shot.height()
              << "\n";
    DestroyWindow(window);
    auto words = screen::recognize(shot.pixels.data(), shot.width() * 4, shot.local());
    for (auto& w : words)
        if (w.text == L"gave")
            return 0;
    return 2;
} catch (winrt::hresult_error const& e) {
    std::wcerr << std::hex << e.code().value << L" " << e.message().c_str() << std::endl;
    return 3;
}
