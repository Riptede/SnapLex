#include "design.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <cstdint>

// Build-time only. PNG frames let Explorer, the notification area and MSIX share the same artwork.
using namespace art;
namespace fs = std::filesystem;
constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
bool image(const fs::path& path, int size) {
    Bitmap b(size, size, PixelFormat32bppARGB);
    {
        Painter p(b);
        p.origin(0, 0, size / 128.f);
        p.gradient({0, 0, 128, 128}, 0x5341c8, 0x446af3, 30);
        if (size < 32)
            p.logo(10, 10, 108);
        else
            p.logo(16, 16, 96);
    }
    return b.Save(path.c_str(), &png) == Ok;
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 2)
        return 1;
    Runtime run;
    fs::path dir(argv[1]);
    fs::create_directories(dir);
    if (!image(dir / L"Icon.png", 44) || !image(dir / L"Tile.png", 150) || !image(dir / L"Store.png", 50))
        return 2;
    constexpr int sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
    std::vector<std::string> frames;
    std::ofstream out(dir / L"SnapLex.ico", std::ios::binary);
    auto write = [&](uint32_t number, int bytes) {
        out.write(reinterpret_cast<const char*>(&number), bytes);
    };
    write(0, 2);
    write(1, 2);
    write(uint32_t(std::size(sizes)), 2);
    uint32_t offset = 6 + 16 * std::size(sizes);
    for (int size : sizes) {
        auto path = dir / (std::to_wstring(size) + L".png");
        if (!image(path, size))
            return 3;
        std::ifstream input(path, std::ios::binary);
        auto& data =
            frames.emplace_back(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        write(size % 256, 1);
        write(size % 256, 1);
        write(0, 2);
        write(1, 2);
        write(32, 2);
        write(uint32_t(data.size()), 4);
        write(offset, 4);
        offset += uint32_t(data.size());
    }
    for (auto& data : frames)
        out << data;
    return out ? 0 : 4;
}
