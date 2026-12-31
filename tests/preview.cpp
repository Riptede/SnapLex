// Render the actual controls using a fixed, public test sentence. No capture or online requests.
#include "cards.h"
#include "popup.h"
#include "launcher.h"
#include <filesystem>
#include <iostream>
namespace {
using namespace overlay;
using namespace art;
constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
void drawSheet(Painter& p, popup::Menu& sheet, int x, int y, float scale) {
    auto s = p.save();
    p.origin(x * scale, y * scale, scale);
    p.shadow({0, 0, sheet.width, sheet.height()}, 20, 18);
    sheet.draw(p);
    p.restore(s);
}
void drawCard(Painter& p, Cards& cards, int x, int y) {
    cards.anchor = {cards.px(x + 26), cards.px(y - 16) - 1};
    cards.buttons.clear();
    cards.drawCard(p, {});
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    if (argc != 2)
        return 1;
    Cards cards;
    cards.frame = std::make_shared<screen::Frame>();
    cards.frame->bounds = {0, 0, 2300, 1160};
    cards.scale = 1.5f;
    auto& s = cards.result.selection;
    s.text = L"They gave up before sunset.";
    s.words = {{L"They"}, {L"gave"}, {L"up"}, {L"before"}, {L"sunset."}};
    s.focus = 1;
    cards.result.entries = dict::lookup(s);
    cards.phrase = true;
    cards.result.translated = L"Они сдались до заката.";
    popup::Menu sheet;
    sheet.hotkey = L"Ctrl + Alt + Q";
    std::filesystem::path out = argv[1];
    launcher::Panel ui;
    ui.rows = {{L"They gave up before sunset.", L"Они сдались до захода солнца.", L"OPUS-MT",
                L"30.12.2026  20:12"},
               {L"give up", L"сдаваться, уступать", L"Словарь", L"30.12.2026  20:10"},
               {L"We will run out of time.", L"У нас закончится время.", L"MyMemory", L"30.12.2026  19:52"},
               {L"Sit on the river bank.", L"Сядьте на берегу реки.", L"OPUS-MT", L"30.12.2026  19:48"}};
    ui.filter(L"");
    for (auto page : {launcher::History, launcher::Providers, launcher::Neural, launcher::Detail}) {
        ui.page = page;
        ui.provider = profile::Engine::Memory;
        ui.routes = {1 + 2 + 8 + 32};
        ui.selected = 0;
        Bitmap screen(ui.W, ui.H, PixelFormat32bppRGB);
        {
            Painter p(screen);
            ui.draw(p);
            if (page == launcher::History)
                p.label(L"Поиск по истории", ui.search, 15, muted);
            if (page == launcher::Providers) {
                p.label(L"name@example.com", ui.identity, 15, muted);
            }
        }
        if (screen.Save((out / (L"launcher" + std::to_wstring(page) + L".png")).c_str(), &png) != Ok)
            return 4;
    }
    ui.page = launcher::Neural;
    auto modelPreview = [&](const std::wstring& name) {
        Bitmap screen(ui.W, ui.H, PixelFormat32bppRGB);
        {
            Painter p(screen);
            ui.draw(p);
        }
        return screen.Save((out / name).c_str(), &png) == Ok;
    };
    for (int i = 0; i < models::modelCount; ++i) {
        ui.toggleModelInfo(i);
        if (!modelPreview(L"details-" + std::to_wstring(i) + L".png"))
            return 8;
    }
    ui.expandedModel = -1;
    ui.installed = {models::Status::Installed, models::Status::Installed, models::Status::Absent};
    ui.local = true;
    ui.active = models::Kind::Small;
    ui.downloading = 2;
    ui.received = 128000000;
    if (!modelPreview(L"model-progress.png"))
        return 7;
    ui.toggleModelInfo(2);
    if (!modelPreview(L"details-progress.png"))
        return 9;
    ui.toggleModelInfo(2);
    ui.downloading = -1;
    ui.toggleModelInfo(0);
    if (!modelPreview(L"details-ready.png"))
        return 10;
    ui.toggleModelInfo(0);
    ui.local = false;
    ui.active = models::Kind::None;
    using profile::Engine;
    for (auto engine : {Engine::Cloudflare, Engine::Lara}) {
        ui.page = launcher::Providers;
        ui.provider = engine;
        ui.saved = ui.allowed = true;
        Bitmap screen(ui.W, ui.H, PixelFormat32bppRGB);
        {
            Painter p(screen);
            ui.draw(p);
            p.label(L"Сохранённый ключ", ui.key, 15, muted);
        }
        if (screen.Save((out / (engine == Engine::Cloudflare ? L"cloudflare.png" : L"lara.png")).c_str(),
                        &png) != Ok)
            return 5;
    }
    Bitmap gallery(2040, 696, PixelFormat32bppRGB);
    {
        Painter p(gallery);
        p.gradient({-5, -5, 2050, 706}, 0xf1f1fc, 0xe5ebfa, 1);
        drawSheet(p, sheet, 42, 52, cards.scale);
        cards.panel = Panel::Local;
        drawCard(p, cards, 454, 60);
        cards.panel = Panel::Translated;
        drawCard(p, cards, 904, 74);
    }
    if (gallery.Save((out / L"SnapLex-preview.png").c_str(), &png) != Ok)
        return 2;
    Bitmap compare(1410, 927, PixelFormat32bppRGB);
    {
        Painter p(compare);
        p.gradient({-3, -3, 1416, 933}, 0xf1f1fc, 0xe5ebfa, 1);
        cards.panel = Panel::Local;
        cards.phrase = false;
        cards.wordText = L"gave";
        cards.wordResults = {{Engine::Memory, L"дал"}, {Engine::Lara, L"отдали"}};
        drawCard(p, cards, 28, 33);
        cards.panel = Panel::Translated;
        cards.variants = {{Engine::Memory, L"Они сдались до заката."},
                          {Engine::Cloudflare, L"Они сдались до захода солнца."},
                          {Engine::Lara, L"Они сдались ещё до заката."}};
        drawCard(p, cards, 498, 33);
    }
    if (compare.Save((out / L"comparison.png").c_str(), &png) != Ok)
        return 6;
    Bitmap details(1860, 790, PixelFormat32bppRGB);
    {
        Painter p(details);
        p.fill({0, 0, 1860, 790}, 0xf0f2fa);
        sheet.page = popup::Page::Help;
        drawSheet(p, sheet, 24, 36, cards.scale);
        sheet.page = popup::Page::Keys;
        drawSheet(p, sheet, 430, 36, cards.scale);
        sheet.page = popup::Page::Main;
        sheet.allowed = true;
        sheet.startup = true;
        drawSheet(p, sheet, 836, 36, cards.scale);
    }
    return details.Save((out / L"settings.png").c_str(), &png) == Ok ? 0 : 3;
}
