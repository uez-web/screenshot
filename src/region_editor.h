#pragma once

namespace region_editor {
using namespace image_editor;
using namespace Gdiplus;

std::unique_ptr<Editor> session;
HMONITOR initialMonitor{};
UINT_PTR generation{};
constexpr UINT toolActivated = WM_APP + 84;
constexpr Tool tools[] = {image_editor::Extract, image_editor::Translate, Pan, Freehand, Highlighter,
                         Outline, Solid, Circle, Line, Arrow, Mosaic, Text, ColorPicker,
                         image_editor::Undo, image_editor::Redo, Clear, CloseWindow, Done};
constexpr int barPadding = 4, barGap = 8;
constexpr int frameShadowSpread = 12;

inline bool active() { return session != nullptr; }

inline RECT panelBounds(RECT area, RECT limits, int *columnsOut = nullptr) {
    constexpr int pitch = preferredButtonWidth + 1;
    const int columns = std::clamp(int((limits.right - limits.left - 2 * barPadding) / pitch),
                                   1, int(ARRAYSIZE(tools)));
    if (columnsOut) *columnsOut = columns;
    const LONG barWidth = columns * pitch + 2 * barPadding;
    const LONG barHeight = ((ARRAYSIZE(tools) + columns - 1) / columns) *
                           (toolSize + 2 * barPadding);
    const LONG left = std::clamp(area.right - barWidth, limits.left, std::max(limits.left, limits.right - barWidth));
    LONG top = area.bottom + barGap;
    if (top + barHeight > limits.bottom) {
        top = area.top - barGap - barHeight;
        if (top < limits.top) top = limits.bottom - barHeight - barGap;
    }
    top = std::clamp(top, limits.top, std::max(limits.top, limits.bottom - barHeight));
    return {left, top, left + barWidth, top + barHeight};
}

inline HMONITOR selectionMonitor(RECT area) {
    const RECT desktop{0, 0, width, height};
    if (initialMonitor && EqualRect(&area, &desktop)) return initialMonitor;
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    OffsetRect(&area, x, y);
    return MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST);
}

inline RECT monitorLimits(RECT area) {
    RECT limits{0, 0, width, height};
    MONITORINFO info{sizeof(info)};
    if (GetMonitorInfoW(selectionMonitor(area), &info)) {
        limits = info.rcWork;
        OffsetRect(&limits, -GetSystemMetrics(SM_XVIRTUALSCREEN), -GetSystemMetrics(SM_YVIRTUALSCREEN));
    }
    return limits;
}

inline const wchar_t *toolLabel(Tool tool) {
    if (tool == Pan) return app_language::tr(L"Move selection");
    if (tool == Done) return app_language::tr(L"Copy and finish");
    return app_language::tr(labels[tool]);
}

inline void syncLayout() {
    EditorScope scope(*session);
    session->canvas = selection;
    session->view = {0, 0, width, height};
    int columns{};
    const RECT bar = panelBounds(selection, monitorLimits(selection), &columns);
    for (int i = 0; i < int(ARRAYSIZE(tools)); ++i) {
        const int x = bar.left + barPadding + (i % columns) * (preferredButtonWidth + 1);
        const int y = bar.top + barPadding + (i / columns) * (toolSize + 2 * barPadding);
        session->buttons[tools[i]] = {x, y, x + preferredButtonWidth, y + toolSize};
        if (session->tooltip) {
            TOOLINFOW tip{sizeof(tip)};
            tip.hwnd = overlay;
            tip.uId = tools[i] + 1;
            tip.rect = session->buttons[tools[i]];
            SendMessageW(session->tooltip, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tip));
        }
    }
}

inline bool open(void (*translate)(bool)) {
    try {
        session = std::make_unique<Editor>();
    } catch (...) {
        return false;
    }
    if (!SetPropW(overlay, editorProperty, session.get())) {
        session.reset();
        return false;
    }
    ++generation;
    POINT cursor{};
    if (GetCursorPos(&cursor)) initialMonitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    session->window = overlay;
    session->selectionMode = true;
    session->hooks.translate = translate;
    session->tool = Pan;
    session->colorIndex = state.colorIndex;
    const HINSTANCE app = GetModuleHandleW(nullptr);
    session->pickerWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        L"VeilShotWorkbenchPicker", app_language::tr(L"VeilShot Options"),
        WS_POPUP, 0, 0, 0, 0, overlay, nullptr, app, nullptr);
    session->tooltip = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP, 0, 0, 0, 0, overlay, nullptr, app, nullptr);
    syncLayout();
    if (session->tooltip)
        for (Tool tool : tools) {
            TOOLINFOW tip{sizeof(tip)};
            tip.hwnd = overlay;
            tip.uId = tool + 1;
            tip.uFlags = TTF_SUBCLASS;
            tip.rect = session->buttons[tool];
            tip.lpszText = const_cast<wchar_t *>(toolLabel(tool));
            SendMessageW(session->tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tip));
        }
    return true;
}

inline void close() {
    if (!session) return;
    {
        EditorScope scope(*session);
        finishTextInput(false);
        closePicker(false);
        if (session->pickerWindow) DestroyWindow(session->pickerWindow);
        if (session->tooltip) DestroyWindow(session->tooltip);
        RemovePropW(overlay, editorProperty);
    }
    session.reset();
    initialMonitor = nullptr;
}

inline bool ensureImage() {
    if (session->image) return true;
    if (!pixels || !image_bounds::pixelBytes(width, height)) return false;
    Bitmap source(width, height, width * 4, PixelFormat32bppRGB, pixels);
    session->image = rasterize(source);
    return session->image != nullptr;
}

inline HGLOBAL exportSelection(bool commitText) {
    if (!session) return flatten();
    EditorScope scope(*session);
    if (commitText) finishTextInput(true);
    if (!session->image || (!session->rasterEdited && session->shapes.empty() && session->annotations.empty()))
        return flatten();
    auto composed = cloneCrop(*session->image, selection);
    if (!composed) return nullptr;
    {
        Graphics graphics(composed.get());
        graphics.TranslateTransform(-float(selection.left), -float(selection.top));
        paintShapes(graphics);
        paintAnnotations(graphics);
    }
    return bitmapToDib(*composed);
}

inline bool toolEnabled(Tool tool) {
    if (tool == image_editor::Undo || tool == image_editor::Redo || tool == Clear) return enabled(tool);
    if (tool == ColorPicker) return session->pickerWindow != nullptr;
    return true;
}

inline Tool shownTool() {
    return panModifierHeld() ? Pan : session->tool;
}

inline void paintFrameShadow(Graphics &graphics, RectF bounds, Color navy) {
    const auto saved = graphics.Save();
    graphics.SetClip(bounds, CombineModeExclude);
    for (int spread = frameShadowSpread; spread > 0; --spread) {
        const float blur = float(spread);
        const BYTE opacity = BYTE(1 + (frameShadowSpread - spread) / 2);
        SolidBrush layer(Color(opacity, navy.GetR(), navy.GetG(), navy.GetB()));
        floating_card::fillRounded(graphics, layer, bounds.X - blur, bounds.Y - blur,
                                   bounds.Width + 2 * blur, bounds.Height + 2 * blur, blur);
    }
    graphics.Restore(saved);
}

inline void paintSelectionFrame(Graphics &graphics, RECT area, Color navy, Color white) {
    const auto frame = ui_button::bounds(area);
    paintFrameShadow(graphics, frame, navy);
    ui_button::IconPen outer(Color(190, navy.GetR(), navy.GetG(), navy.GetB()), 2.5f);
    ui_button::IconPen inner(white, 1.f);
    graphics.DrawRectangle(&outer, frame);
    graphics.DrawRectangle(&inner, frame);
    SolidBrush handle(white);
    for (int i = 0; i < 9; ++i) {
        if (i == 4) continue;
        const auto p = handlePoint(area, i);
        ui_button::fillCapsule(graphics, handle, float(p.x) - 3, float(p.y) - 3, 6, 6, 1.5f);
    }
}

inline void paint(HDC dc, RECT dirty) {
    EditorScope scope(*session);
    const int saved = SaveDC(dc);
    if (saved) IntersectClipRect(dc, dirty.left, dirty.top, dirty.right, dirty.bottom);
    {
        Graphics graphics(dc);
        graphics.SetSmoothingMode(SmoothingModeHighQuality);
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Color navy, white, canvas;
        navy.SetFromCOLORREF(theme::primary);
        white.SetFromCOLORREF(theme::background);
        canvas.SetFromCOLORREF(theme::canvasBackground);
        RECT visible{};
        if (session->image && IntersectRect(&visible, &dirty, &selection)) paintCanvasImage(graphics);
        paintTextEditor(graphics, white);
        paintSelectionFrame(graphics, selection, navy, white);
        const std::wstring dimensionsText = std::to_wstring(selection.right - selection.left) + L" × " +
                                            std::to_wstring(selection.bottom - selection.top);
        RECT badge = dimensions(selection);
        badge.right = badge.left + ui_button::textButtonWidth(dimensionsText.c_str(), FontStyleRegular);
        ui_button::paintText(graphics, badge, {navy, white}, {}, dimensionsText.c_str(), FontStyleRegular);
        const auto bar = ui_button::bounds(panelBounds(selection, monitorLimits(selection)));
        ui_button::paintButtonShadow(graphics, bar, navy);
        SolidBrush rail(canvas);
        ui_button::fillCapsule(graphics, rail, bar.X, bar.Y, bar.Width, bar.Height);
        const Tool shown = shownTool();
        for (Tool tool : tools) {
            const auto box = ui_button::bounds(session->buttons[tool]);
            const bool selected = shown == tool ||
                                  (session->picker != Picker::None && tool == pickerTool(session->picker));
            const bool primary = selected || tool == Done;
            ui_button::paint(graphics, box, {primary ? navy : Color(0, 0, 0, 0), primary ? white : navy},
                {session->hovered == tool, session->pressed == tool, toolEnabled(tool)}, [&](Color ink) {
                    const float glyph = tool == ColorPicker ? float(pickerIconWidth) : 20.f;
                    graphics.TranslateTransform(box.X + (box.Width - glyph * ui_button::iconScale) / 2,
                                                box.Y + (box.Height - 20 * ui_button::iconScale) / 2);
                    graphics.ScaleTransform(ui_button::iconScale, ui_button::iconScale);
                    if (tool == Done) {
                        ui_button::IconPen pen(ink);
                        const Point check[] = {{3, 10}, {8, 15}, {17, 5}};
                        graphics.DrawLines(&pen, check, ARRAYSIZE(check));
                    } else icon(graphics, tool, ink);
                });
        }
    }
    if (saved) RestoreDC(dc, saved);
}
}
