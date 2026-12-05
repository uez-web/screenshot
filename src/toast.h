#pragma once
#include "floating_card.h"
#include "theme.h"

namespace toast {
enum class Kind { Info, Success, Error };
constexpr ULONGLONG enterMs = 210, holdMs = 2000, leaveMs = 170;
constexpr int margin = 16, gap = 8, fontSize = 14, textLeft = 40, textRight = 14;

struct Item {
    HWND window{};
    HMONITOR monitor{};
    RECT work{};
    SIZE size{};
    ULONGLONG start{}, moved{};
    float fromY{}, targetY{};
    int shownY{};
};

inline std::vector<Item> items;
inline UINT_PTR timer{};

inline LRESULT CALLBACK windowProc(HWND wnd, UINT message, WPARAM key, LPARAM value) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(wnd, message, key, value);
}

inline float position(const Item &item, ULONGLONG now) {
    if (now >= item.start + enterMs + holdMs) {
        const float t = float(now - item.start - enterMs - holdMs) / leaveMs;
        return item.targetY - 18 * t * t;
    }
    const float remain = 1.0f - std::min(1.0f, float(now - item.moved) / enterMs);
    return item.targetY + (item.fromY - item.targetY) * remain * remain * remain;
}

inline void advance(ULONGLONG now) {
    for (auto &item : items)
        if (now >= item.start + enterMs + holdMs + leaveMs) DestroyWindow(item.window);
    items.erase(std::remove_if(items.begin(), items.end(), [&](const Item &item) {
        return now >= item.start + enterMs + holdMs + leaveMs;
    }), items.end());

    for (size_t i = items.size(); i-- > 0;) {
        auto &item = items[i];
        if (now < item.start + enterMs + holdMs) {
            float target = float(item.work.bottom - margin - item.size.cy);
            for (size_t newer = i + 1; newer < items.size(); ++newer)
                if (items[newer].monitor == item.monitor && now < items[newer].start + enterMs + holdMs)
                    target -= items[newer].size.cy + gap;
            if (target != item.targetY) {
                item.fromY = position(item, now);
                item.targetY = target;
                item.moved = now;
            }
        }
        const int y = int(std::lround(position(item, now))) - floating_card::shadowInset;
        if (y != item.shownY) {
            item.shownY = y;
            SetWindowPos(item.window, nullptr,
                         (item.work.left + item.work.right - item.size.cx) / 2 - floating_card::shadowInset,
                         y, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
        }
    }
    if (items.empty() && timer) {
        KillTimer(nullptr, timer);
        timer = 0;
    }
}

inline void CALLBACK tick(HWND, UINT, UINT_PTR id, DWORD) {
    if (id == timer) advance(GetTickCount64());
}

inline void paintIcon(Gdiplus::Graphics &g, Kind kind, Gdiplus::Color color, float y) {
    using namespace Gdiplus;
    Pen pen(color, 1.5f);
    pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    g.DrawEllipse(&pen, 13.0f, y - 8, 16.0f, 16.0f);
    if (kind == Kind::Success) {
        const PointF check[] = {{17, y}, {20, y + 3}, {25, y - 3}};
        g.DrawLines(&pen, check, ARRAYSIZE(check));
    } else if (kind == Kind::Error) {
        g.DrawLine(&pen, 21.0f, y - 4, 21.0f, y + 1);
        g.DrawLine(&pen, 21.0f, y + 4, 21.0f, y + 4.2f);
    } else {
        g.DrawLine(&pen, 21.0f, y - 4, 21.0f, y - 3.8f);
        g.DrawLine(&pen, 21.0f, y - 0.5f, 21.0f, y + 4);
    }
}

inline void show(HWND source, const wchar_t *message, Kind kind = Kind::Info) {
    if (!message || !*message) return;
    HWND anchor = source && IsWindowVisible(source) ? source : GetForegroundWindow();
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR monitor = anchor ? MonitorFromWindow(anchor, MONITOR_DEFAULTTONEAREST) :
                               MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    const HINSTANCE app = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance = app;
    wc.lpfnWndProc = windowProc;
    wc.lpszClassName = L"SCREEN.Toast";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;

    using namespace Gdiplus;
    Font font(L"Microsoft YaHei UI", fontSize, FontStyleRegular, UnitPixel);
    StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisWord);
    format.SetFormatFlags(StringFormatFlagsLineLimit);
    const int maxWidth = std::min(440L, info.rcWork.right - info.rcWork.left - 2 * margin);
    if (maxWidth <= textLeft + textRight) return;
    RectF measured{};
    {
        Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Graphics graphics(&scratch);
        const RectF limit(0, 0, float(maxWidth - textLeft - textRight), 100);
        graphics.MeasureString(message, -1, &font, limit, &format, &measured);
    }
    const SIZE size{std::clamp<LONG>(LONG(std::ceil(measured.Width)) + textLeft + textRight, textLeft + textRight + 1, maxWidth),
                    std::max(42L, LONG(std::ceil(measured.Height)) + 22)};
    HWND wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                               wc.lpszClassName, message, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, app, nullptr);
    if (!wnd) return;
    const POINT start{(info.rcWork.left + info.rcWork.right - size.cx) / 2 - floating_card::shadowInset,
                      info.rcWork.bottom - floating_card::shadowInset};
    Color surface, foreground;
    surface.SetFromCOLORREF(theme::primary);
    foreground.SetFromCOLORREF(theme::background);
    format.SetLineAlignment(StringAlignmentCenter);
    if (!floating_card::update(wnd, start, size, [&](Graphics &graphics) {
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        paintIcon(graphics, kind, foreground, size.cy / 2.f);
        SolidBrush ink(foreground);
        graphics.DrawString(message, -1, &font, {float(textLeft), 8, float(size.cx - textLeft - textRight),
                                                 float(size.cy - 16)}, &format, &ink);
    }, surface)) {
        DestroyWindow(wnd);
        return;
    }
    const auto now = GetTickCount64();
    try {
        items.push_back({wnd, monitor, info.rcWork, size, now, now, float(info.rcWork.bottom),
                         float(info.rcWork.bottom), start.y});
    } catch (...) {
        DestroyWindow(wnd);
        return;
    }
    if (!timer) timer = SetTimer(nullptr, 0, 15, tick);
    if (!timer) {
        items.pop_back();
        DestroyWindow(wnd);
        return;
    }
    ShowWindow(wnd, SW_SHOWNOACTIVATE);
    advance(now);
}

inline void shutdown() {
    for (const auto &item : items) DestroyWindow(item.window);
    items.clear();
    if (timer) KillTimer(nullptr, timer);
    timer = 0;
}

struct HideDuringCapture {
    std::vector<HWND> hidden;

    explicit HideDuringCapture(const RECT &region) {
        for (const auto &item : items) {
            RECT window{}, overlap{};
            if (IsWindowVisible(item.window) && GetWindowRect(item.window, &window) &&
                IntersectRect(&overlap, &region, &window)) {
                hidden.push_back(item.window);
                ShowWindow(item.window, SW_HIDE);
            }
        }
    }

    ~HideDuringCapture() {
        for (HWND wnd : hidden) ShowWindow(wnd, SW_SHOWNOACTIVATE);
    }
};
}
