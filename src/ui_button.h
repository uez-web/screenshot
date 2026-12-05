#pragma once

#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace ui_button {
using namespace Gdiplus;

constexpr int textButtonPadding = 14;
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
    float d = radius < 0 ? std::min(w, h) : std::min({w, h, radius * 2});
    GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    g.FillPath(&brush, &path);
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

inline void buttonLabel(Graphics &g, const wchar_t *text, RECT r, Color color, FontStyle style = FontStyleBold) {
    constexpr float size = textButtonFontSize;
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

inline int textButtonWidth(const wchar_t *text, FontStyle style) {
    FontFamily font(L"Microsoft YaHei UI");
    GraphicsPath glyphs;
    RectF bounds;
    if (glyphs.AddString(text, -1, &font, style, textButtonFontSize, PointF(0, 0),
                         StringFormat::GenericTypographic()) != Ok ||
        glyphs.GetBounds(&bounds) != Ok || bounds.IsEmptyArea())
        return int(std::wcslen(text) * textButtonFontSize) + 2 * textButtonPadding;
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

inline LRESULT CALLBACK trackHover(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR hot) {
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
