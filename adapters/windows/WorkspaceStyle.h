#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <array>
#include <optional>
#include <string_view>

namespace tagnotes::style {

constexpr COLORREF rgb(unsigned hex) { return RGB(hex >> 16, hex >> 8, hex); }
constexpr auto paper = rgb(0xFFFEFA);
constexpr auto list = rgb(0xF7F8F2);
constexpr auto side = rgb(0x26362D);
constexpr auto sideInset = rgb(0x36483B);
constexpr auto sideText = rgb(0xF5F8EF);
constexpr auto sideMuted = rgb(0xBCC9BA);
constexpr auto lime = rgb(0xD9EBAF);
constexpr auto limeHover = rgb(0xE6F3C8);
constexpr auto ink = rgb(0x202A23);
constexpr auto muted = rgb(0x5D6B5D);
constexpr auto dim = rgb(0x778374);
constexpr auto line = rgb(0xE0E6DC);
constexpr auto lineStrong = rgb(0xCCD7C9);
constexpr auto accent = rgb(0x3E5E38);
constexpr auto accentDark = rgb(0x34532F);
constexpr auto selected = rgb(0xEAF1E5);
constexpr auto selectedLine = rgb(0xD4E2CD);
constexpr auto danger = rgb(0xA83735);
constexpr auto dangerSoft = rgb(0xF9EBE8);
constexpr auto white = rgb(0xFFFFFF);
constexpr auto overlay = rgb(0x18261C);
constexpr auto draft = rgb(0xAC7939);

struct TagColors { COLORREF dot, fill, text; };
TagColors tagColors(std::wstring_view tag);

enum class Icon { plus, close, check, files, notebook, trash, minimize, maximize, restore };

class WorkspaceStyle {
public:
    explicit WorkspaceStyle(HINSTANCE instance);
    ~WorkspaceStyle();
    WorkspaceStyle(const WorkspaceStyle&) = delete;
    WorkspaceStyle& operator=(const WorkspaceStyle&) = delete;

    HFONT font(int pixels, int weight = FW_NORMAL) const;

private:
    ULONG_PTR graphicsToken = 0;
    std::array<HANDLE, 4> fonts{};
};

class Canvas {
public:
    explicit Canvas(HDC dc);

    void box(RECT rect, int radius, COLORREF background, std::optional<COLORREF> border = std::nullopt);
    void dot(int x, int y, int size, COLORREF color);
    void icon(Icon name, int x, int y, int size, COLORREF color);

private:
    Gdiplus::Graphics graphics;
};

void text(HDC dc, std::wstring_view value, RECT bounds, HFONT font, COLORREF color, UINT alignment = DT_LEFT);
int textWidth(HDC dc, std::wstring_view value, HFONT font);

inline RECT rect(int x, int y, int width, int height) { return {x, y, x + width, y + height}; }

} // namespace tagnotes::style
