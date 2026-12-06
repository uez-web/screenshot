#pragma once

#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace ui_button {
using namespace Gdiplus;
constexpr float iconScale = 0.8f;
constexpr float iconStrokeWidth = 1.95f;

class IconPen : public Pen {
public:
    IconPen(Color color, float width = iconStrokeWidth) : Pen(color, width) {
        SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        SetLineJoin(LineJoinRound);
    }
};

inline void roundedRectPath(GraphicsPath &path, RectF bounds, float radius) {
    const float d = std::min({bounds.Width, bounds.Height, 2 * radius});
    path.AddArc(bounds.X, bounds.Y, d, d, 180, 90);
    path.AddArc(bounds.GetRight() - d, bounds.Y, d, d, 270, 90);
    path.AddArc(bounds.GetRight() - d, bounds.GetBottom() - d, d, d, 0, 90);
    path.AddArc(bounds.X, bounds.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
}

inline void drawRoundedIconRect(Graphics &g, const IconPen &pen, RectF bounds, float radius) {
    GraphicsPath path;
    roundedRectPath(path, bounds, radius);
    g.DrawPath(&pen, &path);
}

inline void drawCloseIcon(Graphics &g, Color color, float x, float y, float scale) {
    IconPen pen(color, iconStrokeWidth * scale);
    const float half = 5 * scale;
    g.DrawLine(&pen, x - half, y - half, x + half, y + half);
    g.DrawLine(&pen, x + half, y - half, x - half, y + half);
}

constexpr int textButtonPadding = 14;
constexpr int textButtonHeight = 26;
constexpr float textButtonFontSize = 13;

inline RectF bounds(RECT r) {
    return {float(r.left), float(r.top), float(r.right - r.left), float(r.bottom - r.top)};
}

struct Style {
    Color background;
    Color foreground;
    float radius = -1;
};

struct State {
    bool hovered = false;
    bool pressed = false;
    bool enabled = true;
};

inline void fillCapsule(Graphics &g, Brush &brush, float x, float y, float w, float h, float radius = -1) {
    GraphicsPath path;
    roundedRectPath(path, {x, y, w, h}, radius < 0 ? std::min(w, h) / 2 : radius);
    g.FillPath(&brush, &path);
}

inline void drawMosaicIcon(Graphics &g, const IconPen &pen, Color color) {
    drawRoundedIconRect(g, pen, {2, 2, 16, 16}, 2.5f);
    SolidBrush tile(color);
    for (int row = 0; row < 4; ++row)
        for (int col = row % 2; col < 4; col += 2)
            fillCapsule(g, tile, 2.8f + col * 4, 2.8f + row * 4, 2.4f, 2.4f, 0.65f);
}

inline void drawChevronDown(Graphics &g, Color color, float x, float y) {
    IconPen pen(color, 1.4f);
    const PointF points[] = {{x - 3.5f, y - 2}, {x, y + 1.5f}, {x + 3.5f, y - 2}};
    g.DrawLines(&pen, points, ARRAYSIZE(points));
}

inline void paintButtonShadow(Graphics &graphics, RectF bounds, Color ink) {
    // Paint progressively denser, smaller layers behind the opaque capsule.
    constexpr BYTE opacity[] = {1, 1, 1, 1, 1, 2, 2, 2, 3, 3};
    for (int i = 0; i < int(ARRAYSIZE(opacity)); ++i) {
        const float spread = float(ARRAYSIZE(opacity) - i);
        SolidBrush shadow(Color(opacity[i], ink.GetR(), ink.GetG(), ink.GetB()));
        fillCapsule(graphics, shadow, bounds.X - spread, bounds.Y + 2 - spread,
                           bounds.Width + 2 * spread, bounds.Height + 2 * spread);
    }
}

inline void buttonLabel(Graphics &g, const wchar_t *text, RECT r, Color color, FontStyle style = FontStyleBold,
                        float size = textButtonFontSize) {
    FontFamily font(L"Microsoft YaHei UI");
    GraphicsPath glyphs;
    RectF inkBounds;
    if (glyphs.AddString(text, -1, &font, style, size, PointF(0, 0),
                         StringFormat::GenericTypographic()) != Ok ||
        glyphs.GetBounds(&inkBounds) != Ok || inkBounds.IsEmptyArea()) {
        Font fallback(&font, size, style, UnitPixel);
        StringFormat format;
        format.SetAlignment(StringAlignmentCenter);
        format.SetLineAlignment(StringAlignmentCenter);
        SolidBrush ink(color);
        g.DrawString(text, -1, &fallback, bounds(r), &format, &ink);
        return;
    }
    Matrix offset;
    offset.Translate((r.left + r.right - inkBounds.Width) / 2 - inkBounds.X,
                     (r.top + r.bottom - inkBounds.Height) / 2 - inkBounds.Y);
    glyphs.Transform(&offset);
    SolidBrush ink(color);
    const auto saved = g.Save();
    g.SetSmoothingMode(SmoothingModeHighQuality);
    g.FillPath(&ink, &glyphs);
    g.Restore(saved);
}

inline int textButtonWidth(const wchar_t *text, FontStyle style, float size = textButtonFontSize) {
    FontFamily font(L"Microsoft YaHei UI");
    GraphicsPath glyphs;
    RectF bounds;
    if (glyphs.AddString(text, -1, &font, style, size, PointF(0, 0),
                         StringFormat::GenericTypographic()) != Ok ||
        glyphs.GetBounds(&bounds) != Ok || bounds.IsEmptyArea())
        return int(std::wcslen(text) * size) + 2 * textButtonPadding;
    return int(std::ceil(bounds.Width)) + 2 * textButtonPadding;
}

template <typename Content>
inline void paint(Graphics &g, RectF r, Style style, State state, Content content) {
    if (r.IsEmptyArea()) return;
    const auto saved = g.Save();
    g.SetSmoothingMode(SmoothingModeHighQuality);
    auto fill = [&](Color color) {
        SolidBrush brush(color);
        if (style.radius != 0) fillCapsule(g, brush, r.X, r.Y, r.Width, r.Height, style.radius);
        else g.FillRectangle(&brush, r);
    };
    if (style.background.GetA()) fill(style.background);
    const Color ink = style.foreground;
    if (state.enabled && (state.hovered || state.pressed))
        fill(Color(state.pressed ? 36 : 20, ink.GetR(), ink.GetG(), ink.GetB()));
    content(state.enabled ? ink : Color(112, ink.GetR(), ink.GetG(), ink.GetB()));
    g.Restore(saved);
}

inline void paintText(Graphics &g, RECT r, Style style, State state, const wchar_t *text,
                      FontStyle weight = FontStyleBold) {
    paint(g, bounds(r), style, state, [&](Color ink) { buttonLabel(g, text, r, ink, weight); });
}

template <typename Painter>
inline void paintBufferedControl(const DRAWITEMSTRUCT &item, COLORREF background, Painter paint) {
    using namespace Gdiplus;
    const int w = item.rcItem.right - item.rcItem.left, h = item.rcItem.bottom - item.rcItem.top;
    HDC buffer = CreateCompatibleDC(item.hDC);
    constexpr int sampling = 3;
    HBITMAP surface = buffer ? CreateCompatibleBitmap(item.hDC, w * sampling, h * sampling) : nullptr;
    const auto previous = surface ? SelectObject(buffer, surface) : nullptr;
    const RECT bounds = previous ? RECT{0, 0, w, h} : item.rcItem;
    HDC dc = previous ? buffer : item.hDC;
    SetDCBrushColor(dc, background);
    const RECT area = previous ? RECT{0, 0, w * sampling, h * sampling} : bounds;
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    {
        Graphics graphics(dc);
        if (previous) graphics.ScaleTransform(sampling, sampling);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        paint(graphics, bounds);
    }
    if (previous) {
        const int saved = SaveDC(item.hDC);
        SetStretchBltMode(item.hDC, HALFTONE);
        SetBrushOrgEx(item.hDC, 0, 0, nullptr);
        StretchBlt(item.hDC, item.rcItem.left, item.rcItem.top, w, h, buffer, 0, 0,
                   w * sampling, h * sampling, SRCCOPY);
        if (saved) RestoreDC(item.hDC, saved);
        SelectObject(buffer, previous);
    }
    if (surface) DeleteObject(surface);
    if (buffer) DeleteDC(buffer);
}

inline LRESULT CALLBACK trackHover(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR hot) {
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_MOUSEMOVE && !hot) {
        TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, hwnd};
        if (TrackMouseEvent(&event) && SetWindowSubclass(hwnd, trackHover, id, 1))
            InvalidateRect(hwnd, nullptr, FALSE);
    } else if ((message == WM_MOUSELEAVE || (message == WM_SHOWWINDOW && !wp)) && hot) {
        SetWindowSubclass(hwnd, trackHover, id, 0);
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, trackHover, id);
    }
    return DefSubclassProc(hwnd, message, wp, lp);
}

inline void trackNativeButton(HWND hwnd) {
    if (hwnd) SetWindowSubclass(hwnd, trackHover, 1, 0);
}

inline State nativeState(const DRAWITEMSTRUCT &item) {
    DWORD_PTR hot = 0;
    GetWindowSubclass(item.hwndItem, trackHover, 1, &hot);
    return {hot != 0 || (item.itemState & ODS_HOTLIGHT) != 0, (item.itemState & ODS_SELECTED) != 0,
            (item.itemState & ODS_DISABLED) == 0};
}
}
