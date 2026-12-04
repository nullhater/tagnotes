#include "WorkspaceStyle.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>

namespace tagnotes::style {
namespace {

Gdiplus::Color color(COLORREF value) {
    return Gdiplus::Color(GetRValue(value), GetGValue(value), GetBValue(value));
}

} // namespace

TagColors tagColors(std::wstring_view tag) {
    static constexpr std::array<TagColors, 5> choices{{
        {rgb(0x6E9A63), rgb(0xE6EEDF), rgb(0x385735)},
        {rgb(0xA68AB8), rgb(0xEFE7F4), rgb(0x665078)},
        {rgb(0xCC9173), rgb(0xF6EADF), rgb(0x764B37)},
        {rgb(0x80A6BC), rgb(0xE7EFF3), rgb(0x345D70)},
        {rgb(0xC6A55F), rgb(0xF4EEDE), rgb(0x705C2F)},
    }};
    static constexpr std::array<std::wstring_view, 5> sampleTags{L"работа", L"идеи", L"личное", L"чтение", L"дом"};
    const auto sample = std::ranges::find(sampleTags, tag);
    if (sample != sampleTags.end()) return choices[sample - sampleTags.begin()];

    uint32_t hash = 2166136261u;
    for (wchar_t ch : tag) hash = (hash ^ ch) * 16777619u;
    return choices[hash % choices.size()];
}

WorkspaceStyle::WorkspaceStyle(HINSTANCE instance) {
    Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&graphicsToken, &input, nullptr);
    for (WORD index = 0; index < fonts.size(); ++index) {
        const auto font = FindResourceW(instance, MAKEINTRESOURCEW(101 + index), RT_RCDATA);
        const auto resource = LoadResource(instance, font);
        DWORD count = 0;
        if (resource) {
            fonts[index] = AddFontMemResourceEx(LockResource(resource), SizeofResource(instance, font), nullptr, &count);
        }
    }
}

WorkspaceStyle::~WorkspaceStyle() {
    for (auto font : fonts) if (font) RemoveFontMemResourceEx(font);
    if (graphicsToken) Gdiplus::GdiplusShutdown(graphicsToken);
}

HFONT WorkspaceStyle::font(int pixels, int weight) const {
    const wchar_t* name = L"Segoe UI";
    if (fonts[0]) {
        if (weight == FW_MEDIUM && fonts[1]) name = L"Inter Medium";
        else if (weight == FW_SEMIBOLD && fonts[2]) name = L"Inter SemiBold";
        else name = L"Inter";
    }
    return CreateFontW(-pixels, 0, 0, 0, weight == FW_BOLD ? FW_BOLD : FW_NORMAL,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
}

Canvas::Canvas(HDC dc) : graphics(dc) {
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
}

void Canvas::box(RECT bounds, int radius, COLORREF background, std::optional<COLORREF> border) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    const auto x = static_cast<float>(bounds.left) + (border ? 0.5f : 0.0f);
    const auto y = static_cast<float>(bounds.top) + (border ? 0.5f : 0.0f);
    const auto w = static_cast<float>(bounds.right - bounds.left) - (border ? 1.0f : 0.0f);
    const auto h = static_cast<float>(bounds.bottom - bounds.top) - (border ? 1.0f : 0.0f);
    const float d = std::min({static_cast<float>(radius * 2), w, h});
    Gdiplus::GraphicsPath path;
    if (d <= 0.0f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
    } else {
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
    }
    Gdiplus::SolidBrush fill(color(background));
    graphics.FillPath(&fill, &path);
    if (border) {
        Gdiplus::Pen outline(color(*border), 1.0f);
        graphics.DrawPath(&outline, &path);
    }
}

void Canvas::dot(int x, int y, int size, COLORREF value) {
    Gdiplus::SolidBrush fill(color(value));
    graphics.FillEllipse(&fill, x, y, size, size);
}

void Canvas::icon(Icon name, int x, int y, int size, COLORREF value) {
    const auto state = graphics.Save();
    graphics.TranslateTransform(static_cast<float>(x), static_cast<float>(y));
    graphics.ScaleTransform(size / 24.0f, size / 24.0f);
    Gdiplus::Pen pen(color(value), 1.8f);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    const auto stroke = [&](std::initializer_list<Gdiplus::PointF> points) {
        graphics.DrawLines(&pen, points.begin(), static_cast<int>(points.size()));
    };
    switch (name) {
    case Icon::plus:
        stroke({{12, 4}, {12, 20}});
        stroke({{4, 12}, {20, 12}});
        break;
    case Icon::close:
        stroke({{5, 5}, {19, 19}});
        stroke({{5, 19}, {19, 5}});
        break;
    case Icon::check:
        stroke({{4, 12}, {9, 17}, {20, 6}});
        break;
    case Icon::files:
        stroke({{7, 17}, {4, 17}, {4, 3}, {14, 3}});
        stroke({{9, 7}, {16, 7}, {20, 11}, {20, 21}, {9, 21}, {9, 7}});
        stroke({{16, 7}, {16, 11}, {20, 11}});
        break;
    case Icon::notebook:
        stroke({{19, 9}, {19, 3}, {5, 3}, {5, 21}, {19, 21}, {19, 16}});
        stroke({{3, 7}, {7, 7}});
        stroke({{3, 11}, {7, 11}});
        stroke({{3, 15}, {7, 15}});
        stroke({{10, 17}, {11, 13}, {18, 6}, {21, 9}, {14, 16}, {10, 17}});
        break;
    case Icon::trash:
        stroke({{3, 6}, {21, 6}});
        stroke({{9, 6}, {9, 3}, {15, 3}, {15, 6}});
        stroke({{5, 6}, {6, 21}, {18, 21}, {19, 6}});
        stroke({{10, 10}, {10, 17}});
        stroke({{14, 10}, {14, 17}});
        break;
    case Icon::minimize:
        stroke({{4, 12}, {20, 12}});
        break;
    case Icon::maximize:
        stroke({{4, 4}, {20, 4}, {20, 20}, {4, 20}, {4, 4}});
        break;
    case Icon::restore:
        stroke({{8, 8}, {8, 3}, {21, 3}, {21, 16}, {16, 16}});
        stroke({{3, 8}, {16, 8}, {16, 21}, {3, 21}, {3, 8}});
        break;
    }
    graphics.Restore(state);
}

void text(HDC dc, std::wstring_view value, RECT bounds, HFONT font, COLORREF foreground, UINT alignment) {
    if (value.empty()) return;
    const auto previous = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, foreground);
    DrawTextW(dc, value.data(), static_cast<int>(value.size()), &bounds,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX | alignment);
    SelectObject(dc, previous);
}

int textWidth(HDC dc, std::wstring_view value, HFONT font) {
    const auto previous = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, value.data(), static_cast<int>(value.size()), &size);
    SelectObject(dc, previous);
    return size.cx;
}

} // namespace tagnotes::style
