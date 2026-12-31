#include "ocr.h"
#include <winrt/base.h>
#include <iostream>
#include <appmodel.h>
struct Sample {
    const wchar_t* label;
    const wchar_t* text;
    const wchar_t* expected;
    int size;
    bool dark;
};
int wmain() try {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    UINT32 length{};
    std::wcout << L"Package identity: "
               << (GetCurrentPackageFullName(&length, nullptr) == ERROR_INSUFFICIENT_BUFFER) << '\n';
    constexpr int W = 940, H = 152;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
    void* bits{};
    auto dc = CreateCompatibleDC(nullptr);
    auto bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !bmp)
        return 2;
    auto old = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    const Sample samples[] = {
        {L"web", L"The bank is closed today.", L"bank", 30, false},
        {L"dialog", L"They gave up before sunset.", L"gave", 28, true},
        {L"subtitles", L"Reach the river bank\nbefore we run out of time.", L"before", 24, true},
        {L"menu", L"Open inventory", L"inventory", 15, false}};
    bool passed = true;
    for (auto s : samples) {
        for (int y = 0; y < H; ++y) {
            int c = s.dark ? (y % 17 + 22) : 255;
            RECT strip{0, y, W, y + 1};
            SetDCBrushColor(dc, RGB(c, c, s.dark ? c + 32 : c));
            FillRect(dc, &strip, (HBRUSH)GetStockObject(DC_BRUSH));
        }
        auto font = CreateFontW(-s.size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                ANTIALIASED_QUALITY, 0, L"Segoe UI");
        auto original = SelectObject(dc, font);
        SetTextColor(dc, s.dark ? RGB(252, 252, 252) : 0);
        RECT area{58, 36, W, H};
        DrawTextW(dc, s.text, -1, &area, DT_LEFT | DT_NOPREFIX);
        GdiFlush();
        auto words =
            screen::recognize((unsigned char*)bits, W * 4, {30, 12, W - 10, H}, s.size < 17 ? 2 : 1);
        std::wcout << s.label << L": ";
        bool found = false;
        for (auto& w : words) {
            auto b = w.box;
            std::wcout << w.text << L"[" << b.left << L"," << b.top << L"] ";
            if (w.text == s.expected && b.left >= 50 && b.top >= 30 && b.right > b.left && b.bottom > b.top)
                found = true;
        }
        std::wcout << std::endl;
        passed &= found;
        SelectObject(dc, original);
        DeleteObject(font);
    }
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    return passed ? 0 : 1;
} catch (winrt::hresult_error const& e) {
    std::wcerr << std::hex << e.code().value << L" " << e.message().c_str() << std::endl;
    return 3;
} catch (std::exception const& e) {
    std::cerr << e.what() << std::endl;
    return 4;
}
