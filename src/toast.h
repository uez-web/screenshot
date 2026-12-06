#pragma once
#include "floating_card.h"
#include "ui_button.h"
#include "theme.h"

namespace toast {
enum class Kind { Info, Success, Error };
constexpr ULONGLONG enterMs = 210, holdMs = 2000, leaveMs = 170;
constexpr int margin = 16, gap = 12, fontSize = 14, textLeft = 40, textRight = 14;
constexpr int checkFrames = 10;
constexpr ULONGLONG checkDuration = 200;
constexpr floating_card::ShadowStyle shadowStyle{32, 30, 36, 15, 20};

struct Item {
    HWND window{};
    HWND anchor{};
    HMONITOR monitor{};
    RECT work{};
    SIZE size{};
    ULONGLONG start{}, moved{};
    float fromY{}, targetY{};
    POINT shown{};
    Kind kind{};
    std::wstring message;
    int checkFrame{};
};

inline std::vector<Item> items;
inline UINT_PTR timer{};
inline HWND applicationWindow{};
inline bool render(const Item &item, POINT at, int checkFrame);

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
    const auto expired = [now](const Item &item) {
        return now >= item.start + enterMs + holdMs + leaveMs ||
               (item.anchor && (!IsWindowVisible(item.anchor) || IsIconic(item.anchor)));
    };
    for (auto &item : items)
        if (expired(item)) DestroyWindow(item.window);
    items.erase(std::remove_if(items.begin(), items.end(), expired), items.end());

    for (size_t i = items.size(); i-- > 0;) {
        auto &item = items[i];
        if (now < item.start + enterMs + holdMs) {
            float target = margin;
            for (size_t newer = i + 1; newer < items.size(); ++newer)
                if (items[newer].anchor == item.anchor && (item.anchor || items[newer].monitor == item.monitor) &&
                    now < items[newer].start + enterMs + holdMs)
                    target += items[newer].size.cy + gap;
            if (target != item.targetY) {
                item.fromY = position(item, now);
                item.targetY = target;
                item.moved = now;
            }
        }
        RECT area = item.work;
        if (item.anchor) GetWindowRect(item.anchor, &area);
        const LONG inset = shadowStyle.inset;
        const POINT next{(area.left + area.right - item.size.cx) / 2 - inset,
                         area.top + std::lround(position(item, now)) - inset};
        if (next.x != item.shown.x || next.y != item.shown.y || !EqualRect(&area, &item.work)) {
            const LONG w = item.size.cx + 2 * inset, h = item.size.cy + 2 * inset;
            const LONG top = std::clamp(area.top - next.y, 0L, h);
            const LONG bottom = std::clamp(area.bottom - next.y, top, h);
            if (HRGN clip = CreateRectRgn(0, top, w, bottom))
                if (!SetWindowRgn(item.window, clip, FALSE)) DeleteObject(clip);
            item.work = area;
            item.shown = next;
            SetWindowPos(item.window, nullptr, next.x, next.y, 0, 0,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
        }
        if (item.kind == Kind::Success && item.checkFrame < checkFrames) {
            const int frame = int(std::min(checkDuration, now - item.start) * checkFrames / checkDuration);
            if (frame != item.checkFrame && render(item, next, frame)) item.checkFrame = frame;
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

inline void paintIcon(Gdiplus::Graphics &g, Kind kind, Gdiplus::Color color, float y, float progress) {
    using namespace Gdiplus;
    ui_button::IconPen pen(color, 1.5f);
    if (kind == Kind::Success) {
        SolidBrush circle(color);
        g.FillEllipse(&circle, 12.0f, y - 9, 18.0f, 18.0f);
        if (progress <= 0) return;
        Color white;
        white.SetFromCOLORREF(theme::background);
        pen.SetColor(white);
        pen.SetWidth(1.8f);
        const PointF start(16.5f, y), elbow(19.5f, y + 3), end(25.5f, y - 3.5f);
        constexpr float turn = 0.34f;
        if (progress <= turn) {
            const float t = progress / turn;
            g.DrawLine(&pen, start, PointF(start.X + (elbow.X - start.X) * t, start.Y + (elbow.Y - start.Y) * t));
        } else {
            const float t = (progress - turn) / (1 - turn);
            const PointF check[] = {start, elbow,
                {elbow.X + (end.X - elbow.X) * t, elbow.Y + (end.Y - elbow.Y) * t}};
            g.DrawLines(&pen, check, ARRAYSIZE(check));
        }
        return;
    }
    g.DrawEllipse(&pen, 13.0f, y - 8, 16.0f, 16.0f);
    if (kind == Kind::Error) {
        g.DrawLine(&pen, 21.0f, y - 4, 21.0f, y + 1);
        g.DrawLine(&pen, 21.0f, y + 4, 21.0f, y + 4.2f);
    } else {
        g.DrawLine(&pen, 21.0f, y - 4, 21.0f, y - 3.8f);
        g.DrawLine(&pen, 21.0f, y - 0.5f, 21.0f, y + 4);
    }
}

inline bool render(const Item &item, POINT at, int checkFrame) {
    using namespace Gdiplus;
    Color surface, foreground;
    surface.SetFromCOLORREF(theme::background);
    foreground.SetFromCOLORREF(theme::primary);
    Font font(L"Microsoft YaHei UI", fontSize, FontStyleRegular, UnitPixel);
    StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisWord);
    format.SetFormatFlags(StringFormatFlagsLineLimit);
    format.SetLineAlignment(StringAlignmentCenter);
    return floating_card::update(item.window, at, item.size, [&](Graphics &graphics) {
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        paintIcon(graphics, item.kind, foreground, item.size.cy / 2.f, float(checkFrame) / checkFrames);
        SolidBrush ink(foreground);
        graphics.DrawString(item.message.c_str(), -1, &font,
                            {float(textLeft), 8, float(item.size.cx - textLeft - textRight),
                             float(item.size.cy - 16)}, &format, &ink);
    }, surface, true, floating_card::radius, shadowStyle);
}

inline void show(HWND source, const wchar_t *message, Kind kind = Kind::Info) {
    if (!message || !*message) return;
    HWND anchor = applicationWindow && IsWindowVisible(applicationWindow) && !IsIconic(applicationWindow) ?
                  applicationWindow : nullptr;
    HWND reference = anchor ? anchor : source && IsWindowVisible(source) ? source : GetForegroundWindow();
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR monitor = reference ? MonitorFromWindow(reference, MONITOR_DEFAULTTONEAREST) :
                               MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    RECT area = info.rcWork;
    if (anchor) GetWindowRect(anchor, &area);
    const HINSTANCE app = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance = app;
    wc.lpfnWndProc = windowProc;
    wc.lpszClassName = L"VeilShot.Toast";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;

    using namespace Gdiplus;
    Font font(L"Microsoft YaHei UI", fontSize, FontStyleRegular, UnitPixel);
    StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisWord);
    format.SetFormatFlags(StringFormatFlagsLineLimit);
    const int maxWidth = std::min(440L, area.right - area.left - 2 * margin);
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
    const DWORD style = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
    HWND wnd = CreateWindowExW(style | (anchor ? 0 : WS_EX_TOPMOST), wc.lpszClassName, message,
                               WS_POPUP, 0, 0, 0, 0, anchor, nullptr, app, nullptr);
    if (!wnd) return;
    const float entryY = float(-size.cy - shadowStyle.inset);
    const POINT start{(area.left + area.right - size.cx) / 2 - shadowStyle.inset,
                      area.top + LONG(entryY) - shadowStyle.inset};
    const auto now = GetTickCount64();
    try {
        Item item{wnd, anchor, monitor, area, size, now, now, entryY, entryY, {start.x, start.y - 1}, kind, message};
        if (!render(item, start, 0)) {
            DestroyWindow(wnd);
            return;
        }
        items.push_back(std::move(item));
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
    advance(now);
    if (IsWindow(wnd)) ShowWindow(wnd, SW_SHOWNOACTIVATE);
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
