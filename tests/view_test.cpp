#include "view.h"
#include <psapi.h>
#include <iostream>
#include <fstream>
#include <chrono>
#include <atomic>
namespace {
constexpr int W = 1024, H = 720;
struct Canvas {
    HDC dc;
    HBITMAP image;
    HGDIOBJ old;
    BITMAPINFO info{};
    void* bits{};
    Canvas() {
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
        dc = CreateCompatibleDC(nullptr);
        image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        old = SelectObject(dc, image);
    }
    ~Canvas() {
        SelectObject(dc, old);
        DeleteObject(image);
        DeleteDC(dc);
    }
    std::shared_ptr<screen::Frame> sample() {
        RECT r{0, 0, W, H};
        SetDCBrushColor(dc, RGB(239, 242, 246));
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        auto font = CreateFontW(-30, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                ANTIALIASED_QUALITY, 0, L"Segoe UI");
        SetBkMode(dc, TRANSPARENT);
        auto previous = SelectObject(dc, font);
        std::wstring text = L"They gave up before sunset.";
        TextOutW(dc, 100, 80, text.c_str(), int(text.size()));
        GdiFlush();
        SelectObject(dc, previous);
        DeleteObject(font);
        auto shot = std::make_shared<Frame>();
        shot->bounds = {-W, 0, 0, H};
        shot->pixels.assign((BYTE*)bits, (BYTE*)bits + W * H * 4);
        return shot;
    }
    void save(const char* name) {
        GdiFlush();
        constexpr DWORD offset = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        BITMAPFILEHEADER header{0x4d42, offset + W * H * 4, 0, 0, offset};
        std::ofstream file(name, std::ios::binary);
        file.write((char*)&header, sizeof header);
        file.write((char*)&info.bmiHeader, sizeof info.bmiHeader);
        file.write((char*)bits, W * H * 4);
    }
};
bool wait(Ui& ui, Panel target) {
    auto start = GetTickCount64();
    while (ui.panel != target && GetTickCount64() - start < 14000) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        if (ui.panel == Panel::Error)
            return false;
        Sleep(1);
    }
    return ui.panel == target;
}
template <typename F> bool until(F ready) {
    auto start = GetTickCount64();
    while (!ready() && GetTickCount64() - start < 4000) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        Sleep(1);
    }
    return ready();
}
int compareProviders(Ui& ui, HDC dc) {
    using profile::Engine;
    struct Stats {
        std::atomic<int> words{}, phrases{};
        std::atomic<bool> release{}, invalid{};
    };
    auto stats = std::make_shared<Stats>();
    ui.jobs = std::make_unique<Jobs>(
        ui.hwnd, ui.frame, [stats](const Query& q, const std::function<bool()>& cancelled) -> std::wstring {
            if (q.withEmail)
                stats->invalid = true;
            if (q.text == L"gave") {
                ++stats->words;
                if (q.engine == Engine::Memory)
                    stats->invalid = true;
                return q.engine == Engine::Cloudflare ? L"дал" : L"отдал";
            }
            if (q.text != L"They gave up before sunset.")
                stats->invalid = true;
            ++stats->phrases;
            if (q.engine == Engine::Cloudflare) {
                while (!stats->release && !cancelled())
                    Sleep(1);
                throw translate::Error{L"Лимит сервиса"};
            }
            return q.engine == Engine::Lara ? L"До заката они сдались." : L"Они сдались до заката.";
        });
    ui.routes.bits = 7 + 16 + 32;
    ui.begin({187, 96});
    ui.finish({187, 96});
    if (!wait(ui, Panel::Confirm) || ui.original() != L"gave" ||
        ui.notice.find(L"MyMemory") != std::wstring::npos || stats->words || stats->phrases)
        return 51;
    ui.act(Action::Accept);
    if (!until([&] {
            return ui.wordResults.size() == 2 && !ui.wordResults[0].pending() &&
                   !ui.wordResults[1].pending();
        }) ||
        ui.panel != Panel::Local || !ui.render(dc) || ui.copyText(Action::CopyFirst) != L"дал" ||
        ui.copyText(Action::CopySecond) != L"отдал" || ui.entry().term != L"give" || stats->words != 2)
        return 52;
    ui.act(Action::Translate);
    if (!until([&] {
            return ui.variants.size() == 3 && !ui.variants[0].pending() && !ui.variants[2].pending();
        }) ||
        !ui.variants[1].pending() || ui.panel != Panel::Translated || !ui.render(dc))
        return 53;
    stats->release = true;
    if (!until([&] { return !ui.variants[1].pending(); }) || ui.variants[1].error.empty() ||
        !ui.render(dc) || ui.copyText(Action::CopyFirst) != L"Они сдались до заката." ||
        !ui.copyText(Action::CopySecond).empty() ||
        ui.copyText(Action::CopyThird) != L"До заката они сдались." || stats->phrases != 3)
        return 54;
    ui.act(Action::Translate);
    if (!until([&] {
            for (auto& item : ui.variants)
                if (item.pending())
                    return false;
            return true;
        }) ||
        stats->phrases != 4)
        return 55;
    ui.act(Action::BackToWord);
    if (!ui.showWords() || ui.panel != Panel::Local || ui.copyText(Action::CopySecond) != L"отдал")
        return 56;
    ui.dismiss();
    stats->release = false;
    ui.begin({187, 96});
    ui.finish({187, 96});
    SendMessageW(ui.hwnd, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(187, 96));
    if (!until([&] { return stats->phrases == 5; }) || stats->words != 2)
        return 57;
    ui.dismiss();
    stats->release = true;
    ui.routes.bits = 0;
    ui.begin({70, 55});
    ui.finish({590, 130});
    if (!until([&] { return ui.panel == Panel::Error; }) || stats->invalid || stats->phrases != 5 ||
        ui.result.error.find(L"выключен") == std::wstring::npos)
        return 58;
    return 0;
}
void metrics(const char* label) {
    DWORD count{};
    GetProcessHandleCount(GetCurrentProcess(), &count);
    PROCESS_MEMORY_COUNTERS_EX memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&memory, sizeof memory);
    std::cout << label << " private=" << memory.PrivateUsage << " peak_ws=" << memory.PeakWorkingSetSize
              << " handles=" << count << " GDI=" << GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS)
              << std::endl;
}
// A metafile records all operations on the destination DC, even if the final pixels look correct.
bool oneTransfer(Ui& ui, RECT dirty) {
    auto dc = CreateEnhMetaFileW(nullptr, nullptr, nullptr, nullptr);
    if (!dc)
        return false;
    bool painted = ui.render(dc, dirty);
    auto file = CloseEnhMetaFile(dc);
    ENHMETAHEADER header{};
    GetEnhMetaFileHeader(file, sizeof header, &header);
    DeleteEnhMetaFile(file);
    // Header, one completed bitmap, end of file.
    if (!painted || header.nRecords != 3)
        std::cerr << "Painted=" << painted << " records=" << header.nRecords << '\n';
    return painted && header.nRecords == 3;
}
int redraw(Ui& ui, Canvas& surface) {
    Canvas full;
    auto window = ui.hwnd;
    // Windows tracks dirty rectangles only for visible windows. Keep this test outside all monitors.
    SetWindowPos(window, nullptr, GetSystemMetrics(SM_XVIRTUALSCREEN) - W - 64, 0, 0, 0,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE | SWP_SHOWWINDOW);
    auto compare = [&] {
        RECT dirty{};
        if (!GetUpdateRect(window, &dirty, FALSE) ||
            (dirty.right - dirty.left >= W && dirty.bottom - dirty.top >= H)) {
            std::cerr << "Expected a partial update, got " << dirty.left << "," << dirty.top << " - "
                      << dirty.right << "," << dirty.bottom << '\n';
            return false;
        }
        ValidateRect(window, nullptr);
        if (!oneTransfer(ui, dirty) || !ui.render(surface.dc, dirty) || !ui.render(full.dc))
            return false;
        GdiFlush();
        // GDI+ rounds antialiased contours and gradients slightly differently at a shifted origin.
        auto a = static_cast<const BYTE*>(surface.bits), b = static_cast<const BYTE*>(full.bits);
        for (int i = 0; i < W * H * 4; ++i) {
            if (std::abs(a[i] - b[i]) > 8) {
                std::cerr << "Repaint mismatch at " << i / 4 % W << ", " << i / 4 / W << " dpi=" << ui.dpi
                          << '\n';
                return false;
            }
        }
        return true;
    };
    auto move = [&](POINT p) { SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y)); };
    for (int i = 0; i < 12; ++i)
        ui.result.entries.phrase.meanings += L"\nТест прокрутки";
    for (int dpi : {96, 120, 144, 192}) {
        ui.dpi = dpi;
        ui.cursor = {};
        ui.showPanel(Panel::Local);
        ui.expanded = true;
        if (!oneTransfer(ui, ui.frame->local()) || !ui.render(surface.dc) || !ui.maxScroll)
            return 30;
        ValidateRect(window, nullptr);
        for (auto b : ui.buttons)
            if (b.action == Action::Copy) {
                move({b.bounds.left + 4, b.bounds.top + 4});
                break;
            }
        if (ui.hit(ui.cursor) != Action::Copy || !compare())
            return 31;
        move({0, 0});
        if (!compare())
            return 32;
        for (int delta : {-120, -120, 120, 120}) {
            SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), 0);
            if (!compare())
                return 33;
        }
    }
    ui.begin({252, 180});
    if (!ui.render(surface.dc))
        return 34;
    ValidateRect(window, nullptr);
    for (POINT p : {POINT{455, 251}, POINT{260, 203}, POINT{-11, 22}, POINT{191, 737}, POINT{95, 180},
                    POINT{935, 520}}) {
        move(p);
        if (!compare())
            return 35;
    }
    ReleaseCapture();
    if (ui.dragging || !compare())
        return 36;
    return 0;
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    bool online = argc == 2 && wcscmp(argv[1], L"--online") == 0;
    bool quick = argc == 2 && wcscmp(argv[1], L"--cycle") == 0;
    bool preview = argc == 2 && wcscmp(argv[1], L"--preview") == 0;
    bool layout = argc == 2 && wcscmp(argv[1], L"--layout") == 0;
    config::dpi();
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = dispatch;
    cls.lpszClassName = L"TrayTranslate.Offscreen";
    RegisterClassW(&cls);
    auto window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, cls.lpszClassName, L"", WS_POPUP, 0,
                                  0, W, H, nullptr, nullptr, cls.hInstance, nullptr);
    if (!window)
        return 1;
    Canvas surface;
    Ui ui;
    ui.init(window, surface.sample());
    if (argc == 2 && wcscmp(argv[1], L"--browser") == 0) {
        std::ifstream input("build/test-page.bgra", std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(ui.frame->pixels.data()), W * H * 4))
            return 10;
        screen::Words words;
        RECT known{};
        auto selection = screen::selectWord(*ui.frame, {151, 108}, words, known);
        auto phrase = dict::lookup(selection).phrase;
        std::wcout << selection.text << L" / " << phrase.term << std::endl;
        if (selection.text != L"They gave up before sunset." || phrase.term != L"give up")
            return 11;
        auto subtitle = screen::selectRegion(*ui.frame, {70, 545, 950, 680});
        std::wcout << subtitle.text << std::endl;
        if (subtitle.text != L"We will run out of time.")
            return 12;
        DestroyWindow(window);
        return 0;
    }
    ui.consent = false;
    SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)&ui);
    if (argc == 2 && wcscmp(argv[1], L"--compare") == 0) {
        auto status = compareProviders(ui, surface.dc);
        DestroyWindow(window);
        return status;
    }
    constexpr auto point = MAKELPARAM(187, 96);
    auto click = [&] {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, point);
        SendMessageW(window, WM_LBUTTONUP, 0, point);
    };
    metrics("start");
    auto t = GetTickCount64();
    if (preview) {
        ui.render(surface.dc);
        surface.save("build/hint.bmp");
    }
    click();
    if (!wait(ui, Panel::Local) || ui.entry().term != L"give up")
        return 2;
    std::cout << "First local result: " << GetTickCount64() - t << " ms\n";
    ui.render(surface.dc);
    if (argc == 2 && wcscmp(argv[1], L"--redraw") == 0) {
        int status = redraw(ui, surface);
        DestroyWindow(window);
        return status;
    }
    if (layout) {
        auto inside = [&](Action id) {
            for (auto button : ui.buttons)
                if (button.action == id) {
                    auto r = button.bounds;
                    return ui.hit({(r.left + r.right) / 2, (r.top + r.bottom) / 2}) == id;
                }
            return false;
        };
        for (int dpi : {96, 120, 144, 192}) {
            ui.dpi = dpi;
            for (POINT corner : {POINT{4, 5}, POINT{1015, 5}, POINT{4, 717}, POINT{1019, 716}}) {
                ui.anchor = corner;
                ui.selection = {corner.x - 2, corner.y - 2, corner.x + 2, corner.y + 2};
                ui.render(surface.dc);
                if (ui.card.left < 0 || ui.card.top < 0 || ui.card.right > W || ui.card.bottom > H ||
                    PtInRect(&ui.card, corner))
                    return 20;
                if (!inside(Action::Translate) || !inside(Action::Copy) || !inside(Action::More) ||
                    !inside(Action::Toggle) || !inside(Action::Close))
                    return 21;
                ui.act(Action::More);
                ui.render(surface.dc);
                if (!ui.expanded || ui.card.bottom > H)
                    return 22;
                ui.act(Action::More);
            }
        }
        ui.dpi = 120;
        ui.result.translated = L"Они сдались до заката.";
        ui.showPanel(Panel::Translated);
        ui.render(surface.dc);
        if (!inside(Action::CopyOriginal) || !inside(Action::Copy) || !inside(Action::BackToWord))
            return 23;
        if (ui.copyText(Action::CopyOriginal) != L"They gave up before sunset." ||
            ui.copyText(Action::Copy) != ui.result.translated)
            return 24;
        ui.act(Action::BackToWord);
        if (ui.panel != Panel::Local || !ui.phrase)
            return 25;
        for (int i = 0; i < 55; ++i)
            ui.result.translated += L" И отправились домой.";
        ui.showPanel(Panel::Translated);
        ui.render(surface.dc);
        if (!ui.maxScroll || ui.card.bottom > H)
            return 26;
        auto bar = ui.scrollTrack;
        POINT original{ui.card.right - ui.px(Cards::pad + 15), bar.top + ui.px(13)};
        if (ui.hit(original) != Action::CopyOriginal)
            return 29;
        ui.begin({bar.left + 3, bar.top + 2});
        ui.finish({bar.left + 3, bar.bottom});
        ui.render(surface.dc);
        if (ui.scroll != ui.maxScroll || inside(Action::CopyOriginal) ||
            ui.hit(original) == Action::CopyOriginal)
            return 27;
        SendMessageW(window, WM_KEYDOWN, VK_HOME, 0);
        if (ui.scroll != 0)
            return 28;
        ui.render(surface.dc);
        if (!inside(Action::Copy) || !inside(Action::CopyOriginal))
            return 37;
        DestroyWindow(window);
        return 0;
    }
    if (quick) {
        SendMessageW(window, WM_KEYDOWN, VK_ESCAPE, 0);
        return IsWindow(window) ? 9 : 0;
    }
    if (online || preview)
        surface.save("build/phrase.bmp");
    if (preview) {
        ui.act(Action::More);
        ui.render(surface.dc);
        surface.save("build/expanded.bmp");
    }
    ui.act(Action::Toggle);
    if (ui.entry().term != L"give")
        return 3;
    if (preview) {
        ui.render(surface.dc);
        surface.save("build/word.bmp");
    }
    ui.dismiss();
    if (argc == 2 && wcscmp(argv[1], L"--offline") == 0) {
        ui.engine = profile::Engine::Opus;
        // A clean distribution has no weights. Test offline routing without downloading anything.
        auto local = models::lookup(models::selected());
        if (!local || models::Library{}.state(*local) != models::Status::Installed) {
            ui.jobs =
                std::make_unique<Jobs>(window, ui.frame, [](const Query& q, const std::function<bool()>&) {
                    if (q.engine != profile::Engine::Opus || q.text != L"They gave up before sunset.")
                        throw translate::Error{L"Wrong offline route"};
                    return L"Они сдались до заката.";
                });
        }
        SendMessageW(window, WM_LBUTTONDBLCLK, MK_LBUTTON, point);
        if (!wait(ui, Panel::Translated) || ui.result.translated.find(L"сдались") == std::wstring::npos)
            return 40;
        if (!ui.render(surface.dc))
            return 41;
        metrics("OPUS");
        ui.dismiss();
        ui.begin({70, 55});
        ui.finish({590, 130});
        if (!wait(ui, Panel::Translated) || ui.result.translated.find(L"сдались") == std::wstring::npos)
            return 42;
        DestroyWindow(window);
        return 0;
    }
    SendMessageW(window, WM_LBUTTONDBLCLK, MK_LBUTTON, point);
    if (!wait(ui, Panel::Confirm) || ui.result.selection.text != L"They gave up before sunset.")
        return 4;
    ui.render(surface.dc);
    if (online || preview)
        surface.save("build/confirm.bmp");
    ui.act(Action::Cancel);
    ui.begin({70, 55});
    ui.finish({590, 130});
    if (!wait(ui, Panel::Confirm) || ui.result.selection.text != L"They gave up before sunset.")
        return 5;
    if (preview) {
        ui.result.translated = L"Они сдались до заката.";
        ui.showPanel(Panel::Translated);
        ui.render(surface.dc);
        surface.save("build/online.bmp");
        ui.result.error = L"Удалось прочитать только часть текста. Попробуйте выделить строку целиком.";
        ui.showPanel(Panel::Error);
        ui.render(surface.dc);
        surface.save("build/error.bmp");
        DestroyWindow(window);
        return 0;
    }
    if (online) {
        ui.consent = true;
        ui.translateText();
        if (!wait(ui, Panel::Translated) || ui.result.translated.find(L"сдались") == std::wstring::npos)
            return 6;
        ui.render(surface.dc);
        surface.save("build/online.bmp");
        t = GetTickCount64();
        ui.translateText();
        if (!wait(ui, Panel::Translated))
            return 7;
        std::cout << "Cached: " << GetTickCount64() - t << " ms\n";
    }
    ui.dismiss();
    metrics("warm");
    for (int i = 0; i < 100; ++i) {
        ui.begin({10, 10});
        ui.finish({11, 11});
        ui.dismiss();
        click();
        if (!wait(ui, Panel::Local) || ui.entry().term != L"give up")
            return 8;
        ui.render(surface.dc);
        ui.dismiss();
    }
    metrics("100 selections");
    SendMessageW(window, WM_KEYDOWN, VK_ESCAPE, 0);
    return IsWindow(window) ? 9 : 0;
}
