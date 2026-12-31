#include "ocr.h"
#include <algorithm>
#include <stdexcept>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Media.Ocr.h>
namespace screen {
using namespace winrt::Windows;
using namespace Graphics::Imaging;
using namespace Media::Ocr;

Words recognize(const unsigned char* pixels, int stride, RECT region, int zoom, bool enhance) {
    const int w = (region.right - region.left) * zoom;
    const int h = (region.bottom - region.top) * zoom;
    const int limit = static_cast<int>(OcrEngine::MaxImageDimension());
    if (w < 1 || h < 1 || w > limit || h > limit)
        throw std::invalid_argument("OCR image size");
    auto engine = OcrEngine::TryCreateFromLanguage(Globalization::Language(L"en-US"));
    if (!engine)
        throw std::runtime_error("English OCR unavailable");
    Storage::Streams::Buffer buffer(w * h * 4);
    buffer.Length(buffer.Capacity());
    auto dst = buffer.data();
    for (int y = 0; y < h; ++y) {
        const auto src = pixels + (region.top + y / zoom) * stride + region.left * 4;
        if (zoom == 1 && !enhance) {
            memcpy(dst + y * w * 4, src, w * 4);
            continue;
        }
        for (int x = 0; x < w; ++x) {
            auto pixel = src + (x / zoom) * 4;
            auto target = dst + (y * w + x) * 4;
            if (enhance) {
                int gray = (pixel[0] + 2 * pixel[1] + pixel[2]) / 4;
                target[0] = target[1] = target[2] =
                    static_cast<unsigned char>(std::clamp(gray * 2 - 128, 0, 255));
                target[3] = 255;
            } else
                memcpy(target, pixel, 4);
        }
    }
    auto bitmap = SoftwareBitmap::CreateCopyFromBuffer(buffer, BitmapPixelFormat::Bgra8, w, h,
                                                       BitmapAlphaMode::Ignore);
    auto result = engine.RecognizeAsync(bitmap).get();
    Words words;
    int row = 0;
    for (auto const& line : result.Lines()) {
        for (auto const& word : line.Words()) {
            auto b = word.BoundingRect();
            RECT r{region.left + LONG(b.X / zoom), region.top + LONG(b.Y / zoom),
                   region.left + LONG((b.X + b.Width) / zoom), region.top + LONG((b.Y + b.Height) / zoom)};
            words.push_back({std::wstring(word.Text()), r, row});
        }
        ++row;
    }
    return words;
}
} // namespace screen
