#pragma once

namespace tray_popup {
using namespace Gdiplus;

enum class Icon { Workbench, Region, Full, Text, Scroll, Settings, Exit };
struct Entry {
    UINT command;
    Icon icon;
    std::wstring label, shortcut;
};

constexpr int padding = 8, rowHeight = 32, groupGap = 9;
constexpr UINT_PTR animationTimer = 1;
constexpr UINT_PTR dismissTimer = 2;
constexpr ULONGLONG animationDuration = 130;
constexpr floating_card::ShadowStyle shadow{32, 29, 23, 15, 12};
inline std::vector<Entry> entries;
inline HWND window;
inline HHOOK outsideClickHook;
inline bool keyboardMenu = true;
inline SIZE body;
inline POINT destination;
inline float scale = 1, width;
inline int selected = -1, pressed = -1, slide;
inline ULONGLONG opened;

inline LRESULT CALLBACK watchOutsideClick(int code, WPARAM message, LPARAM value) {
    if (code == HC_ACTION && window &&
        (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN ||
         message == WM_MBUTTONDOWN || message == WM_XBUTTONDOWN)) {
        const auto &event = *reinterpret_cast<const MSLLHOOKSTRUCT *>(value);
        RECT panel{destination.x + shadow.inset, destination.y + shadow.inset + slide,
                   destination.x + shadow.inset + body.cx, destination.y + shadow.inset + slide + body.cy};
        if (!PtInRect(&panel, event.pt)) PostMessageW(window, WM_CANCELMODE, 0, 0);
    }
    return CallNextHookEx(nullptr, code, message, value);
}

inline float rowTop(int index, int count) {
    return float(padding + index * rowHeight + (index > 0 ? groupGap : 0) +
                 (index >= count - 2 ? groupGap : 0));
}

inline int hitRow(POINT client) {
    const float x = (client.x - shadow.inset) / scale, y = (client.y - shadow.inset) / scale;
    if (x < padding || x >= width - padding) return -1;
    const int count = int(entries.size());
    for (int i = 0; i < count; ++i) {
        const float top = rowTop(i, count);
        if (y >= top && y < top + rowHeight) return i;
    }
    return -1;
}

inline POINT place(RECT iconRect, RECT work, SIZE size, int gap) {
    const LONG left = std::clamp(iconRect.right - size.cx, work.left, std::max(work.left, work.right - size.cx));
    LONG top = iconRect.top - gap - size.cy;
    if (top < work.top && iconRect.bottom + gap + size.cy <= work.bottom) top = iconRect.bottom + gap;
    top = std::clamp(top, work.top, std::max(work.top, work.bottom - size.cy));
    return {left - shadow.inset, top - shadow.inset};
}

inline void drawIcon(Graphics &graphics, Icon icon, Color color) {
    ui_button::IconPen pen(color);
    switch (icon) {
    case Icon::Workbench:
    case Icon::Full:
    case Icon::Scroll:
        ui_button::drawRoundedIconRect(graphics, pen, {2, 3, 16, 14}, 2.5f);
        if (icon == Icon::Workbench) graphics.DrawLine(&pen, 2, 7, 18, 7);
        if (icon == Icon::Scroll) {
            const Point top[] = {{7, 8}, {10, 5}, {13, 8}};
            const Point bottom[] = {{7, 12}, {10, 15}, {13, 12}};
            graphics.DrawLines(&pen, top, ARRAYSIZE(top));
            graphics.DrawLines(&pen, bottom, ARRAYSIZE(bottom));
        }
        break;
    case Icon::Region: image_editor::icon(graphics, image_editor::Screenshot, color); break;
    case Icon::Text: image_editor::icon(graphics, image_editor::Extract, color); break;
    case Icon::Settings: image_editor::icon(graphics, image_editor::SystemSettingsButton, color); break;
    case Icon::Exit: {
        graphics.DrawArc(&pen, 2, 2, 16, 16, -52, 284);
        graphics.DrawLine(&pen, 10, 1, 10, 9);
        break;
    }
    }
}

inline bool render(HWND wnd) {
    POINT position = destination;
    position.y += slide;
    Color white, navy;
    white.SetFromCOLORREF(theme::background);
    navy.SetFromCOLORREF(theme::primary);
    auto paintRows = [&](Graphics &graphics) {
        graphics.SetSmoothingMode(SmoothingModeHighQuality);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const int count = int(entries.size());
        Pen separator(Color(22, navy.GetR(), navy.GetG(), navy.GetB()), 1);
        for (int boundary : {1, count - 2}) {
            const float y = rowTop(boundary, count) - groupGap / 2.f;
            graphics.DrawLine(&separator, 12.f, y, width - 12, y);
        }
        for (int i = 0; i < count; ++i) {
            const float y = rowTop(i, count);
            const auto &entry = entries[i];
            ui_button::paint(graphics, {padding, y, width - 2 * padding, rowHeight},
                             {Color(0, 0, 0, 0), navy, 7}, {i == selected, i == pressed}, [&](Color ink) {
                const auto saved = graphics.Save();
                constexpr float iconSize = 20 * ui_button::iconScale;
                graphics.TranslateTransform(26 - iconSize / 2, y + (rowHeight - iconSize) / 2);
                graphics.ScaleTransform(ui_button::iconScale, ui_button::iconScale);
                drawIcon(graphics, entry.icon, ink);
                graphics.Restore(saved);
                image_editor::label(graphics, entry.label.c_str(), {46, y, width - 62, rowHeight}, 13, ink);
                image_editor::label(graphics, entry.shortcut.c_str(), {46, y, width - 62, rowHeight},
                                    12, ink, StringAlignmentFar);
            });
        }
    };
    return floating_card::update(wnd, position, body, [&](Graphics &graphics) {
        constexpr int sampling = 3;
        Bitmap content(body.cx * sampling, body.cy * sampling, PixelFormat32bppPARGB);
        if (content.GetLastStatus() != Ok) {
            graphics.ScaleTransform(scale, scale);
            paintRows(graphics);
            return;
        }
        {
            Graphics detail(&content);
            detail.Clear(Color(0, 0, 0, 0));
            detail.ScaleTransform(scale * sampling, scale * sampling);
            paintRows(detail);
        }
        graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        ImageAttributes edge;
        edge.SetWrapMode(WrapModeTileFlipXY);
        graphics.DrawImage(&content, Rect(0, 0, body.cx, body.cy), 0, 0,
                           body.cx * sampling, body.cy * sampling, UnitPixel, &edge);
    }, white, true, 10 * scale, shadow);
}

inline void invoke(HWND wnd, int row) {
    const UINT command = entries[row].command;
    const HWND target = GetWindow(wnd, GW_OWNER);
    DestroyWindow(wnd);
    PostMessageW(target, WM_COMMAND, command, 0);
}

inline LRESULT CALLBACK proc(HWND wnd, UINT message, WPARAM key, LPARAM value) {
    switch (message) {
    case WM_ACTIVATE:
        if (keyboardMenu && LOWORD(key) == WA_INACTIVE) DestroyWindow(wnd);
        return 0;
    case WM_MOUSEACTIVATE:
        if (!keyboardMenu) return MA_NOACTIVATE;
        break;
    case WM_NCHITTEST: {
        POINT point{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        ScreenToClient(wnd, &point);
        const RECT panel{shadow.inset, shadow.inset, shadow.inset + body.cx, shadow.inset + body.cy};
        return PtInRect(&panel, point) ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, wnd, 0};
        TrackMouseEvent(&track);
        const int row = hitRow({GET_X_LPARAM(value), GET_Y_LPARAM(value)});
        if (row != selected) {
            selected = row;
            render(wnd);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (selected >= 0 || pressed >= 0) {
            selected = pressed = -1;
            render(wnd);
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        pressed = hitRow({GET_X_LPARAM(value), GET_Y_LPARAM(value)});
        render(wnd);
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        const int row = hitRow({GET_X_LPARAM(value), GET_Y_LPARAM(value)});
        if (row >= 0 && row == pressed) invoke(wnd, row);
        else {
            pressed = -1;
            render(wnd);
        }
        return 0;
    }
    case WM_CANCELMODE:
        DestroyWindow(wnd);
        return 0;
    case WM_KEYDOWN: {
        const int count = int(entries.size());
        if (key == VK_ESCAPE) DestroyWindow(wnd);
        else if ((key == VK_RETURN || key == VK_SPACE) && selected >= 0) invoke(wnd, selected);
        else if (key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END) {
            if (key == VK_HOME) selected = 0;
            else if (key == VK_END) selected = count - 1;
            else if (key == VK_UP) selected = selected <= 0 ? count - 1 : selected - 1;
            else selected = (selected + 1) % count;
            render(wnd);
        }
        return 0;
    }
    case WM_TIMER: {
        if (key == dismissTimer) {
            if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) DestroyWindow(wnd);
            return 0;
        }
        const float remaining = 1 - std::min(1.f, float(GetTickCount64() - opened) / animationDuration);
        slide = int(std::lround(6 * scale * remaining * remaining));
        SetWindowPos(wnd, nullptr, destination.x, destination.y + slide, 0, 0,
                     SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
        if (!slide) KillTimer(wnd, animationTimer);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(wnd, animationTimer);
        KillTimer(wnd, dismissTimer);
        if (outsideClickHook) {
            UnhookWindowsHookEx(outsideClickHook);
            outsideClickHook = nullptr;
        }
        window = nullptr;
        return 0;
    }
    return DefWindowProcW(wnd, message, key, value);
}

inline HWND createWindow(HWND parent, POINT position) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = L"VeilShot.TrayPopup";
    if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    const DWORD style = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                        (keyboardMenu ? 0 : WS_EX_NOACTIVATE);
    return CreateWindowExW(style, type.lpszClassName,
                           app_language::tr(L"VeilShot tray menu"), WS_POPUP, position.x, position.y, 0, 0,
                           parent, nullptr, instance, nullptr);
}

inline void show(HWND parent, RECT iconRect, std::vector<Entry> menu, bool useKeyboard) {
    if (window) DestroyWindow(window);
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromRect(&iconRect, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    RECT work = monitor.rcWork;
    InflateRect(&work, -10, -10);
    if (menu.size() < 3 || IsRectEmpty(&work)) return;
    entries = std::move(menu);
    width = 220;
    for (const auto &entry : entries) {
        const int label = ui_button::textButtonWidth(entry.label.c_str(), FontStyleRegular, 13);
        const int shortcut = ui_button::textButtonWidth(entry.shortcut.c_str(), FontStyleRegular, 12);
        width = std::max(width, float(label + shortcut + 30));
    }
    const int count = int(entries.size());
    const float menuHeight = rowTop(count - 1, count) + rowHeight + padding;
    keyboardMenu = useKeyboard;
    selected = pressed = -1;
    window = createWindow(parent, {work.left, work.top});
    if (!window) return;
    const HWND popup = window;
    using GetWindowDpi = UINT (WINAPI *)(HWND);
    const auto getDpi = reinterpret_cast<GetWindowDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    HDC dc = GetDC(popup);
    const UINT dpi = getDpi ? getDpi(popup) : dc ? UINT(GetDeviceCaps(dc, LOGPIXELSX)) : 96;
    if (dc) ReleaseDC(popup, dc);
    scale = std::min({dpi / 96.f, (work.right - work.left) / width, (work.bottom - work.top) / menuHeight});
    body = {LONG(std::ceil(width * scale)), LONG(std::ceil(menuHeight * scale))};
    destination = place(iconRect, work, body, 8);
    BOOL animate = FALSE;
    SystemParametersInfoW(SPI_GETMENUANIMATION, 0, &animate, 0);
    slide = animate ? int(std::lround(6 * scale)) : 0;
    if (!render(popup)) {
        DestroyWindow(popup);
        return;
    }
    if (!keyboardMenu) {
        // Explorer keeps focus when the menu opens from its overflow flyout.
        outsideClickHook = SetWindowsHookExW(WH_MOUSE_LL, watchOutsideClick, GetModuleHandleW(nullptr), 0);
        if (outsideClickHook) SetTimer(popup, dismissTimer, 30, nullptr);
        else {
            DestroyWindow(popup);
            return;
        }
    }
    ShowWindow(popup, SW_SHOWNOACTIVATE);
    if (keyboardMenu) {
        if (!SetForegroundWindow(popup)) {
            DestroyWindow(popup);
            return;
        }
        SetFocus(popup);
    }
    opened = GetTickCount64();
    if (slide && !SetTimer(popup, animationTimer, 15, nullptr)) {
        slide = 0;
        render(popup);
    }
}
}
