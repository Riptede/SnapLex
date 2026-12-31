#pragma once
#include "cards.h"
#include <new>

namespace overlay {
// One scratch surface per snapshot. The OCR thread only reads the original frame.
class BackBuffer {
    std::unique_ptr<BYTE[]> pixels;
    size_t capacity{};

  public:
    bool render(HDC dc, RECT dirty, Cards& ui) {
        const auto& shot = *ui.frame;
        auto bounds = shot.local();
        RECT area{};
        if (!IntersectRect(&area, &dirty, &bounds))
            return true;
        int w = area.right - area.left, h = area.bottom - area.top;
        size_t stride = size_t(w) * 4, bytes = stride * h;
        if (bytes > capacity) {
            // Grow in chunks so a drag doesn't require a new allocation for every pixel.
            constexpr size_t chunk = 256 * 1024;
            capacity = (bytes + chunk - 1) / chunk * chunk;
            pixels.reset();
            pixels.reset(new (std::nothrow) BYTE[capacity]);
            if (!pixels) {
                capacity = 0;
                return false;
            }
        }

        for (int y = 0; y < h; ++y) {
            auto src = shot.pixels.data() + (size_t(area.top + y) * shot.width() + area.left) * 4;
            memcpy(pixels.get() + y * stride, src, stride);
        }
        {
            Gdiplus::Bitmap bitmap(w, h, int(stride), PixelFormat32bppRGB, pixels.get());
            if (bitmap.GetLastStatus() != Gdiplus::Ok)
                return false;
            art::Painter painter(bitmap);
            painter.origin(-float(area.left), -float(area.top), 1);
            ui.draw(painter);
        }

        // This is the only write to the window. Never present a bare screenshot between layers.
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        int lines = SetDIBitsToDevice(dc, area.left, area.top, w, h, 0, 0, 0, h, pixels.get(), &info,
                                      DIB_RGB_COLORS);
        // Keep small card buffers, but don't hold a second monitor-sized image while reading.
        if (!ui.dragging && capacity > 4 * 1024 * 1024) {
            pixels.reset();
            capacity = 0;
        }
        return lines != int(GDI_ERROR) && (lines != 0 || !RectVisible(dc, &area));
    }
};
} // namespace overlay
