#pragma once
#include "config.h"
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>

namespace art {
using namespace Gdiplus;
using Tint = unsigned;
constexpr Tint ink = 0x171d3e, textColor = 0x2a304f, muted = 0x646b87, line = 0xe9eaf4, white = 0xffffff,
               purple = 0x5449cf, violet = 0x4438bf, pale = 0xf0efff, mint = 0xe8faf4, green = 0x09795e;
struct Runtime {
    ULONG_PTR token{};
    Runtime() {
        GdiplusStartupInput input;
        GdiplusStartup(&token, &input, nullptr);
    }
    ~Runtime() {
        if (token)
            GdiplusShutdown(token);
    }
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
};
struct Box {
    int x, y, w, h;
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
    Box inset(int n) const { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
    RectF area() const { return {float(x), float(y), float(w), float(h)}; }
};
enum class Weight { Normal, Medium, Bold };
enum class Symbol {
    None,
    Copy,
    Check,
    Arrow,
    Close,
    Down,
    Up,
    Back,
    Mouse,
    Doubled,
    Area,
    Keys,
    Globe,
    Again,
    Shield,
    Info,
    Power,
    Leave,
    Next,
    History,
    Chip,
    Minus,
    Trash,
    Download,
    Search
};
inline Color color(Tint c, int a = 255) {
    return Color((c & 0xffffff) | (unsigned(a) << 24));
}
inline void roundPath(GraphicsPath& p, Box r, int radius) {
    auto d = std::min({2 * radius, r.w, r.h});
    if (d <= 1) {
        p.AddRectangle(r.area());
        return;
    }
    p.AddArc(r.x, r.y, d, d, 180, 90);
    p.AddArc(r.right() - d, r.y, d, d, 270, 90);
    p.AddArc(r.right() - d, r.bottom() - d, d, d, 0, 90);
    p.AddArc(r.x, r.bottom() - d, d, d, 90, 90);
    p.CloseFigure();
}
class Painter {
    Graphics g;
    FontFamily normal{L"Segoe UI"}, medium{L"Segoe UI Semibold"};
    const FontFamily* face(Weight weight) const {
        return weight == Weight::Medium && medium.IsAvailable() ? &medium : &normal;
    }

  public:
    explicit Painter(HDC dc) : g(dc) { configure(); }
    explicit Painter(Bitmap& b) : g(&b) { configure(); }
    void configure() {
        g.SetPageUnit(UnitPixel);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    }
    GraphicsState save() { return g.Save(); }
    void restore(GraphicsState s) { g.Restore(s); }
    void origin(float x, float y, float scale) {
        g.TranslateTransform(x, y);
        g.ScaleTransform(scale, scale);
    }
    void clip(Box b) { g.SetClip(b.area(), CombineModeIntersect); }
    void fill(Box r, Tint c, int radius = 0, int alpha = 255) {
        if (r.w <= 0 || r.h <= 0)
            return;
        SolidBrush b(color(c, alpha));
        if (!radius) {
            g.FillRectangle(&b, r.area());
            return;
        }
        GraphicsPath path;
        roundPath(path, r, radius);
        g.FillPath(&b, &path);
    }
    void border(Box r, Tint c, int radius, float thick = 1, int alpha = 255) {
        if (r.w <= 0 || r.h <= 0)
            return;
        Pen p(color(c, alpha), thick);
        GraphicsPath path;
        roundPath(path, r, radius);
        g.DrawPath(&p, &path);
    }
    void gradient(Box r, Tint left, Tint right, int radius) {
        GraphicsPath path;
        roundPath(path, r, radius);
        LinearGradientBrush brush(Point(r.x - 1, r.y - 1), Point(r.right() + 1, r.bottom() + 1),
                                  color(left), color(right));
        g.FillPath(&brush, &path);
    }
    void shadow(Box r, int radius, int depth = 14) {
        // Thin, translucent contours give a soft edge without blurring the full screenshot.
        for (int i = depth; i > 0; --i) {
            auto b = r.inset(-i);
            b.y += depth / 3;
            border(b, 0x24205f, radius + i, 1.35f, 1 + int(26.f * std::pow(1.f - float(i) / depth, 2.f)));
        }
        auto b = r.inset(-1);
        b.y += depth / 3;
        fill(b, 0x24205f, radius, 22);
    }
    void stroke(int x1, int y1, int x2, int y2, Tint c, float thickness = 1, int alpha = 255) {
        Pen p(color(c, alpha), thickness);
        p.SetStartCap(LineCapRound);
        p.SetEndCap(LineCapRound);
        g.DrawLine(&p, x1, y1, x2, y2);
    }
    int measure(const std::wstring& text, int size, int width, Weight weight = Weight::Normal) {
        if (text.empty())
            return 0;
        Font f(face(weight), float(size), weight == Weight::Bold ? FontStyleBold : FontStyleRegular,
               UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoClip);
        RectF rect;
        g.MeasureString(text.c_str(), int(text.size()), &f, RectF(0, 0, float(width), 1000000), &fmt,
                        &rect);
        return int(std::ceil(rect.Height));
    }
    int width(const std::wstring& text, int size, Weight weight = Weight::Normal) {
        Font f(face(weight), float(size), weight == Weight::Bold ? FontStyleBold : FontStyleRegular,
               UnitPixel);
        RectF rect;
        g.MeasureString(text.c_str(), int(text.size()), &f, PointF(0, 0),
                        StringFormat::GenericTypographic(), &rect);
        return int(std::ceil(rect.Width));
    }
    void label(const std::wstring& text, Box r, int size, Tint c, Weight weight = Weight::Normal,
               bool center = false, bool wrap = false) {
        if (text.empty() || r.w <= 0 || r.h <= 0)
            return;
        Font f(face(weight), float(size), weight == Weight::Bold ? FontStyleBold : FontStyleRegular,
               UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(wrap ? 0 : StringFormatFlagsNoWrap);
        fmt.SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        if (center)
            fmt.SetAlignment(StringAlignmentCenter);
        SolidBrush brush(color(c));
        g.DrawString(text.c_str(), int(text.size()), &f, r.area(), &fmt, &brush);
    }
    void paragraphs(const std::wstring& s, Box r, int size, Tint c, Weight weight = Weight::Normal) {
        label(s, {r.x, r.y, r.w, r.h + 3}, size, c, weight, false, true);
    }
    void symbol(Symbol shape, int x, int y, Tint c, int size = 18) {
        auto state = save();
        origin(float(x) - size / 2.f, float(y) - size / 2.f, size / 20.f);
        Pen pen(color(c), 1.75f);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        pen.SetLineJoin(LineJoinRound);
        auto mark = [&](std::initializer_list<Point> points) {
            g.DrawLines(&pen, points.begin(), int(points.size()));
        };
        switch (shape) {
        case Symbol::Close:
            mark({{5, 5}, {15, 15}});
            mark({{5, 15}, {15, 5}});
            break;
        case Symbol::Copy:
            border({7, 7, 10, 11}, c, 2, 1.7f);
            mark({{4, 13}, {2, 13}, {2, 2}, {12, 2}, {12, 4}});
            break;
        case Symbol::Check:
            mark({{3, 10}, {8, 15}, {17, 5}});
            break;
        case Symbol::Arrow:
            mark({{3, 10}, {17, 10}});
            mark({{11, 4}, {17, 10}, {11, 16}});
            break;
        case Symbol::Back:
            mark({{3, 10}, {17, 10}});
            mark({{9, 4}, {3, 10}, {9, 16}});
            break;
        case Symbol::Next:
            mark({{8, 5}, {13, 10}, {8, 15}});
            break;
        case Symbol::History:
            g.DrawArc(&pen, 2, 2, 16, 16, 205, 303);
            mark({{2, 2}, {2, 7}, {7, 7}});
            mark({{10, 6}, {10, 10}, {13, 12}});
            break;
        case Symbol::Chip:
            border({4, 4, 12, 12}, c, 3, 1.7f);
            border({8, 8, 4, 4}, c, 1, 1.6f);
            for (int k : {7, 13}) {
                mark({{k, 1}, {k, 4}});
                mark({{k, 16}, {k, 19}});
                mark({{1, k}, {4, k}});
                mark({{16, k}, {19, k}});
            }
            break;
        case Symbol::Minus:
            mark({{4, 10}, {16, 10}});
            break;
        case Symbol::Trash:
            mark({{2, 5}, {18, 5}});
            mark({{7, 5}, {7, 2}, {13, 2}, {13, 5}});
            mark({{4, 5}, {5, 18}, {15, 18}, {16, 5}});
            mark({{8, 9}, {8, 14}});
            mark({{12, 9}, {12, 14}});
            break;
        case Symbol::Search:
            g.DrawEllipse(&pen, 2, 2, 12, 12);
            mark({{13, 13}, {18, 18}});
            break;
        case Symbol::Power:
            g.DrawArc(&pen, 2, 2, 16, 16, -55, 290);
            mark({{10, 1}, {10, 9}});
            break;
        case Symbol::Leave:
            mark({{9, 3}, {3, 3}, {3, 17}, {9, 17}});
            mark({{9, 10}, {18, 10}});
            mark({{14, 6}, {18, 10}, {14, 14}});
            break;
        case Symbol::Info:
            g.DrawEllipse(&pen, 2, 2, 16, 16);
            mark({{10, 9}, {10, 14}});
            fill({9, 5, 2, 2}, c, 1);
            break;
        case Symbol::Download:
            mark({{10, 2}, {10, 13}});
            mark({{5, 8}, {10, 13}, {15, 8}});
            mark({{3, 13}, {3, 17}, {17, 17}, {17, 13}});
            break;
        case Symbol::Down:
            mark({{5, 8}, {10, 13}, {15, 8}});
            break;
        case Symbol::Up:
            mark({{5, 12}, {10, 7}, {15, 12}});
            break;
        case Symbol::Mouse:
            border({4, 1, 12, 18}, c, 6, 1.7f);
            mark({{10, 5}, {10, 8}});
            break;
        case Symbol::Doubled:
            mark({{5, 5}, {9, 18}, {11, 12}, {17, 10}, {5, 5}});
            mark({{3, 1}, {4, 2}});
            mark({{9, 1}, {8, 3}});
            mark({{1, 9}, {3, 8}});
            break;
        case Symbol::Area:
            mark({{2, 7}, {2, 3}, {6, 3}});
            mark({{14, 3}, {18, 3}, {18, 7}});
            mark({{2, 13}, {2, 17}, {6, 17}});
            mark({{14, 17}, {18, 17}, {18, 13}});
            break;
        case Symbol::Globe:
            g.DrawEllipse(&pen, 2, 2, 16, 16);
            g.DrawEllipse(&pen, 7, 2, 6, 16);
            mark({{2, 10}, {18, 10}});
            break;
        case Symbol::Keys:
            border({1, 4, 18, 12}, c, 2, 1.6f);
            mark({{6, 13}, {14, 13}});
            for (int v : {4, 8, 12, 16})
                fill({v - 1, 7, 2, 2}, c, 1);
            break;
        case Symbol::Again:
            g.DrawArc(&pen, 3, 3, 14, 14, -150, 291);
            mark({{3, 2}, {3, 7}, {8, 7}});
            break;
        case Symbol::Shield:
            mark({{10, 1}, {17, 4}, {17, 10}, {15, 14}, {10, 18}, {5, 14}, {3, 10}, {3, 4}, {10, 1}});
            mark({{7, 9}, {9, 11}, {13, 7}});
            break;
        default:
            break;
        }
        restore(state);
    }
    // The same overlapping speech bubbles are used for the header, taskbar and package icon.
    void logo(int x, int y, int side) {
        auto s = save();
        origin(float(x), float(y), side / 36.f);
        SolidBrush back(color(0x70efd0)), front(color(white));
        fill({11, 10, 24, 20}, 0x70efd0, 7);
        const Point tailB[] = {{23, 28}, {30, 35}, {30, 26}};
        g.FillPolygon(&back, tailB, 3);
        fill({1, 2, 25, 21}, white, 7);
        const Point tailA[] = {{6, 20}, {6, 28}, {14, 21}};
        g.FillPolygon(&front, tailA, 3);
        stroke(8, 10, 19, 10, purple, 2.3f);
        stroke(8, 15, 15, 15, purple, 2.3f);
        restore(s);
    }
    void header(int width, int height = 58, int radius = 20) {
        Box top{0, 0, width, height + radius};
        gradient(top, 0x5540bf, 0x476ff1, radius);
        auto s = save();
        GraphicsPath bounds;
        roundPath(bounds, top, radius);
        g.SetClip(&bounds, CombineModeIntersect);
        GraphicsPath a;
        a.AddBezier(0, height / 2, width / 4, height + 44, width * 4 / 10, -54, width * 7 / 10, 30);
        a.AddBezier(width * 7 / 10, 30, width * 8 / 10, 63, width * 9 / 10, 48, width + 1, 14);
        a.AddLine(width + 1, 14, width + 1, height + radius);
        a.AddLine(width + 1, height + radius, 0, height + radius);
        a.CloseFigure();
        SolidBrush dark(color(0x251895, 54));
        g.FillPath(&dark, &a);
        GraphicsPath b;
        b.AddBezier(width / 5, -2, width * 5 / 10, height + 86, width * 6 / 10, -4, width + 4, 9);
        b.AddLine(width + 4, 9, width + 4, -2);
        b.CloseFigure();
        SolidBrush light(color(0xcacaff, 35));
        g.FillPath(&light, &b);
        restore(s);
        logo(19, (height - 30) / 2, 30);
        label(config::title, {58, 0, 110, height}, 20, white, Weight::Bold);
    }
    void flag(int x, int y, bool english) {
        auto s = save();
        origin(float(x), float(y), 1);
        fill({-1, -1, 20, 20}, white, 10, 125);
        GraphicsPath circle;
        circle.AddEllipse(0, 0, 18, 18);
        g.SetClip(&circle, CombineModeIntersect);
        fill({0, 0, 18, 18}, white);
        if (english) {
            for (int i = 0; i < 18; i += 3)
                fill({0, i, 18, 2}, 0xe64c62);
            fill({0, 0, 9, 10}, 0x25488d);
            for (int row = 2; row <= 8; row += 3)
                for (int col = 1; col < 9; col += 3)
                    fill({col, row, 1, 1}, white);
        } else {
            fill({0, 6, 18, 6}, 0x3765d6);
            fill({0, 12, 18, 6}, 0xe24b58);
        }
        restore(s);
    }
    void languages(int x, int y) {
        flag(x, y - 9, true);
        label(L"EN", {x + 25, y - 12, 24, 24}, 13, white, Weight::Medium);
        symbol(Symbol::Arrow, x + 61, y, white, 16);
        flag(x + 80, y - 9, false);
        label(L"RU", {x + 105, y - 12, 25, 24}, 13, white, Weight::Medium);
    }
    void button(Box r, const std::wstring& labelText, bool primary, bool hot, Symbol icon = Symbol::None,
                bool trailing = false) {
        if (primary)
            gradient(r, hot ? 0x4934bd : 0x5844d6, hot ? 0x3c54d4 : 0x4966e7, 12);
        else
            fill(r, hot ? 0xe3e0ff : pale, 12);
        Tint c = primary ? white : violet;
        auto textArea = r;
        if (icon != Symbol::None) {
            int half = std::min(width(labelText, 14, Weight::Medium), r.w - 38) / 2;
            symbol(icon, r.cx() + (trailing ? 1 : -1) * (half + 5), r.cy(), c, 17);
            textArea.w -= 25;
            if (!trailing)
                textArea.x += 25;
        }
        label(labelText, textArea, 14, c, Weight::Medium, true);
    }
};
} // namespace art
