#pragma once
#include "ui_button.h"
#include "floating_card.h"
#include <string_view>

namespace image_editor {
using namespace Gdiplus;

enum Tool { Screenshot, Import, Extract, Translate, Pan, Freehand, Outline, Solid, Circle,
            Line, Arrow, Mosaic, Text, ColorPicker, Undo, Redo, Clear, Save, Done,
            MinimizeWindow, MaximizeWindow, CloseWindow, ToolCount };
constexpr const wchar_t *labels[] = {L"截图", L"导入图片", L"提取文案", L"文案翻译",
    L"移动画布", L"画笔", L"空心矩形", L"实心矩形", L"空心圆", L"直线", L"箭头", L"马赛克", L"插入文案", L"颜色",
    L"撤销 (Ctrl+Z)", L"重做 (Ctrl+Y)", L"清除所有编辑", L"保存", L"完成",
    L"最小化", L"最大化 / 还原", L"关闭"};
struct ToolGroup { Tool first, last; };
constexpr ToolGroup toolGroups[] = {{Screenshot, Import}, {Extract, Translate},
                                    {Pan, Pan}, {Freehand, Text}, {ColorPicker, ColorPicker}, {Undo, Clear}};
constexpr COLORREF palette[] = {
    RGB(232, 54, 56), RGB(245, 125, 38), RGB(249, 180, 37), RGB(248, 222, 69),
    RGB(145, 201, 60), RGB(49, 175, 86), RGB(22, 147, 104), RGB(32, 181, 171),
    RGB(48, 188, 230), RGB(52, 135, 245), RGB(54, 81, 202), RGB(116, 78, 211),
    RGB(173, 88, 219), RGB(231, 94, 181), RGB(241, 160, 185), RGB(135, 85, 62),
    RGB(31, 31, 31), RGB(104, 104, 104), RGB(187, 187, 187), RGB(255, 255, 255)
};
constexpr int paletteColumns = 5;
constexpr int swatchSize = 34;
constexpr int palettePadding = 10;
constexpr int pickerIconWidth = 30;
constexpr SIZE paletteSize{paletteColumns * swatchSize + 2 * palettePadding,
                           (ARRAYSIZE(palette) / paletteColumns) * swatchSize + 2 * palettePadding};
constexpr const wchar_t *translationChoices[] = {L"英 → 中", L"中 → 英"};
constexpr int translationRowHeight = 34;
inline SIZE translationSize() {
    static const int rowWidth = std::max(ui_button::textButtonWidth(translationChoices[0], FontStyleBold),
                                         ui_button::textButtonWidth(translationChoices[1], FontStyleBold));
    return {rowWidth + 2 * palettePadding, int(ARRAYSIZE(translationChoices)) * translationRowHeight + 2 * palettePadding};
}
enum class Picker { None, Palette, Translation };
constexpr UINT finishedText = WM_APP + 41;
constexpr int toolbarHeight = 48;
constexpr int toolSize = 26;
constexpr int toolTop = (toolbarHeight - toolSize) / 2;
constexpr int preferredButtonWidth = 38;
constexpr int toolRowPitch = 40;
constexpr int groupPadding = 4;
constexpr int groupVerticalPadding = 2;
constexpr int groupGap = 10;
constexpr int minimumWindowWidth = 1200;
constexpr int minimumWindowHeight = 420;
constexpr int shadowSpread = 28;
constexpr int shadowDrop = 3;
constexpr int footerHeight = 34;
constexpr int footerInset = 12;
constexpr wchar_t saveButtonText[] = L"Save";
constexpr wchar_t doneButtonText[] = L"Done";
constexpr int tile = 14;

struct Hooks {
    void (*capture)();
    void (*newDocument)();
    bool (*done)(HGLOBAL);
};
struct MosaicCell { Rect bounds; Color color; };
struct TextAnnotation {
    std::shared_ptr<GraphicsPath> glyphs;
    std::shared_ptr<const std::wstring> content;
    RectF bounds;
    POINT position{};
    Color ink;
};
constexpr size_t noTextAnnotation = size_t(-1);
constexpr int annotationFontSize = 18;
constexpr wchar_t annotationFontFamily[] = L"Microsoft YaHei UI";
constexpr FontStyle annotationFontStyle = FontStyleRegular;
struct EditPatch {
    Rect region;
    std::vector<DWORD> pixels;
    size_t textIndex{noTextAnnotation};
    TextAnnotation text;
    std::unique_ptr<Bitmap> image;
    std::vector<TextAnnotation> annotations;
    bool clearsCanvas{}, rasterEdited{};
    uint64_t before{}, after{};

    size_t pixelBytes() const {
        return image ? size_t(image->GetWidth()) * image->GetHeight() * sizeof(DWORD) :
                       pixels.size() * sizeof(DWORD);
    }
};
struct Editor {
    Hooks hooks{};
    HWND window{}, output{}, outputCopy{}, tooltip{}, shadow{}, pickerWindow{};
    HFONT outputFont{};
    translation_panel::TextScroll outputScroll;
    HICON logo{};
    SIZE framedSize{}, shadowSize{};
    RECT resizeBounds{};
    POINT resizeStart{};
    WPARAM resizeEdge{};
    bool syncingFrame{}, roundedFrame{};
    std::unique_ptr<Bitmap> image, originalImage, preview;
    bool rasterEdited{};
    std::array<RECT, ToolCount> buttons{};
    RECT canvas{}, view{}, panel{}, panelClose{}, zoomButton{};
    double zoom{}, viewScale{1.0};
    POINT viewOffset{};
    POINT lastPanPoint{};
    bool panning{}, panAltDown{};
    bool rawKeyboardRegistered{};
    unsigned rawAltKeys{};
    int zoomWheelDelta{};
    bool zoomHot{}, zoomPressed{}, panelCloseHot{};
    int toolbarBottom{toolbarHeight};
    Tool tool{Outline};
    size_t colorIndex{};
    int hoveredItem{-1}, translationDirection{};
    Picker picker{Picker::None};
    POINT pickerOrigin{};
    int hovered{-1}, pressed{-1};
    bool dragging{}, dirty{}, panelVisible{};
    POINT anchor{}, current{};
    HWND textInput{};
    HBRUSH textBackdrop{};
    HFONT textFont{};
    int textFontHeight{};
    std::vector<TextAnnotation> annotations;
    size_t movingText{noTextAnnotation};
    size_t editingText{noTextAnnotation};
    Color draftInk;
    POINT textAnchor{}, textDragOffset{}, textPress{};
    RECT textBox{};
    bool draggingText{}, textDragMoved{}, textDragPreview{};
    std::vector<Point> brushPath;
    std::unique_ptr<Bitmap> gestureRaster;
    Rect gestureRasterBounds;
    POINT gestureRasterEnd{};
    size_t gestureRasterSamples{};
    std::vector<MosaicCell> cells;
    std::unordered_set<size_t> cellIds;
    std::deque<EditPatch> undo, redo;
    size_t historyBytes{};
    uint64_t revision{}, savedRevision{}, nextRevision{};
    bool outputIsTranslation{};
    std::thread worker;
    translation::Handle cancel;
    std::mutex mutex;
    std::wstring outputText;
};
inline Editor state;

inline int imageWidth() { return int(state.image->GetWidth()); }
inline int imageHeight() { return int(state.image->GetHeight()); }

inline Color swatchColor(size_t index) {
    COLORREF rgb = palette[index];
    return Color(GetRValue(rgb), GetGValue(rgb), GetBValue(rgb));
}

inline Color annotationColor() { return swatchColor(state.colorIndex); }

inline void fill(HDC dc, const RECT &r, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

inline void paintCanvasBackground(HDC dc, RECT area, POINT gridOrigin) {
    fill(dc, area, theme::canvasBackground);
    static constexpr int spacing = 24;
    static constexpr unsigned gridOpacityPermille = 15;
    constexpr auto channel = [](unsigned shift) {
        const unsigned ink = (theme::primary >> shift) & 255;
        const unsigned base = (theme::canvasBackground >> shift) & 255;
        return (ink * gridOpacityPermille + base * (1000 - gridOpacityPermille) + 500) / 1000;
    };
    constexpr COLORREF grid = RGB(channel(0), channel(8), channel(16));
    auto firstLine = [](LONG start, LONG origin) {
        return start + ((origin - start) % spacing + spacing) % spacing;
    };
    for (LONG x = firstLine(area.left, gridOrigin.x); x < area.right; x += spacing)
        fill(dc, {x, area.top, x + 1, area.bottom}, grid);
    for (LONG y = firstLine(area.top, gridOrigin.y); y < area.bottom; y += spacing)
        fill(dc, {area.left, y, area.right, y + 1}, grid);
}

inline void label(Graphics &g, const wchar_t *text, RectF r, float size, Color color,
                  StringAlignment alignment = StringAlignmentNear, FontStyle style = FontStyleRegular) {
    Font font(L"Microsoft YaHei UI", size, style, UnitPixel);
    StringFormat format;
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetAlignment(alignment);
    SolidBrush ink(color);
    g.DrawString(text, -1, &font, r, &format, &ink);
}

inline std::wstring zoomButtonText() {
    return std::to_wstring(std::max(1L, std::lround(state.viewScale * 100))) + L"%";
}

inline void icon(Graphics &g, Tool tool, Color color) {
    Pen p(color, 1.95f);
    p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    p.SetLineJoin(LineJoinRound);
    SolidBrush brush(color);
    switch (tool) {
    case Screenshot: {
        Point crop[] = {{5, 2}, {5, 15}, {18, 15}};
        Point frame[] = {{2, 5}, {15, 5}, {15, 18}};
        g.DrawLines(&p, crop, ARRAYSIZE(crop));
        g.DrawLines(&p, frame, ARRAYSIZE(frame));
        break;
    }
    case Import: {
        Point frame[] = {{17, 7}, {17, 3}, {2, 3}, {2, 16}, {11, 16}};
        g.DrawLines(&p, frame, ARRAYSIZE(frame));
        g.DrawEllipse(&p, 5, 6, 2, 2);
        Point hill[] = {{3,14},{7,10},{11,13}};
        g.DrawLines(&p, hill, ARRAYSIZE(hill));
        g.DrawLine(&p, 15, 11, 15, 18);
        g.DrawLine(&p, 11.5f, 14.5f, 18.5f, 14.5f);
        break;
    }
    case Extract:
        g.DrawRectangle(&p, 2, 2, 16, 16);
        g.DrawLine(&p, 6, 7, 14, 7);
        g.DrawLine(&p, 6, 10, 14, 10);
        g.DrawLine(&p, 6, 13, 11, 13);
        break;
    case Mosaic:
        g.DrawRectangle(&p, 2, 2, 16, 16);
        for (int y = 0; y < 4; ++y)
            for (int x = y % 2; x < 4; x += 2) g.FillRectangle(&brush, 2 + x * 4, 2 + y * 4, 4, 4);
        break;
    case Translate:
        g.DrawLine(&p, 5, 2, 6, 4);
        g.DrawLine(&p, 1, 5, 11, 5);
        g.DrawLine(&p, 8, 5, 2, 13);
        g.DrawLine(&p, 3, 8, 8, 12);
        g.DrawLine(&p, 10, 18, 14, 8);
        g.DrawLine(&p, 14, 8, 19, 18);
        g.DrawLine(&p, 12, 14, 17, 14);
        break;
    case Pan: {
        g.DrawLine(&p, 2, 10, 18, 10);
        g.DrawLine(&p, 10, 2, 10, 18);
        const Point arrows[][3] = {
            {{6, 6}, {2, 10}, {6, 14}}, {{14, 6}, {18, 10}, {14, 14}},
            {{6, 6}, {10, 2}, {14, 6}}, {{6, 14}, {10, 18}, {14, 14}}
        };
        for (const auto &arrow : arrows) g.DrawLines(&p, arrow, ARRAYSIZE(arrow));
        break;
    }
    case Freehand: {
        Point bristles[] = {{3, 17}, {4, 12}, {7, 10}, {10, 13}, {8, 16}, {3, 17}};
        Point handle[] = {{7, 10}, {15, 2}, {18, 5}, {10, 13}};
        g.DrawLines(&p, handle, ARRAYSIZE(handle));
        g.DrawLines(&p, bristles, ARRAYSIZE(bristles));
        break;
    }
    case Outline: g.DrawRectangle(&p, 3, 4, 14, 12); break;
    case Solid: g.FillRectangle(&brush, 3, 4, 14, 12); break;
    case Circle: g.DrawEllipse(&p, 3, 3, 14, 14); break;
    case Line: g.DrawLine(&p, 4, 16, 16, 4); break;
    case Arrow:
        g.DrawLine(&p, 4, 16, 16, 4);
        g.DrawLine(&p, 10, 4, 16, 4);
        g.DrawLine(&p, 16, 4, 16, 10);
        break;
    case Text:
        g.DrawLine(&p, 3, 4, 17, 4);
        g.DrawLine(&p, 10, 4, 10, 16);
        g.DrawLine(&p, 7, 16, 13, 16);
        break;
    case ColorPicker: {
        SolidBrush swatch(annotationColor());
        g.FillEllipse(&swatch, 0, 2, 16, 16);
        Pen boundary(Color(170, 170, 170), 0.7f);
        g.DrawEllipse(&boundary, 0, 2, 16, 16);
        Point down[] = {{pickerIconWidth - 6, 8}, {pickerIconWidth - 3, 11}, {pickerIconWidth, 8}};
        g.DrawLines(&p, down, ARRAYSIZE(down));
        break;
    }
    case Undo: case Redo: {
        auto x = [tool](int value) { return tool == Undo ? value : 20 - value; };
        Point head[] = {{x(7), 4}, {x(3), 8}, {x(7), 12}};
        g.DrawLines(&p, head, ARRAYSIZE(head));
        g.DrawBezier(&p, x(3), 8, x(12), 8, x(17), 7, x(17), 16);
        break;
    }
    case Clear:
        g.DrawLine(&p, 3, 5, 17, 5);
        g.DrawLine(&p, 7, 2, 13, 2);
        g.DrawLine(&p, 9, 9, 9, 14);
        g.DrawLine(&p, 12, 9, 12, 14);
        {
            Point bin[] = {{5, 5}, {6, 17}, {15, 17}, {16, 5}};
            g.DrawLines(&p, bin, ARRAYSIZE(bin));
        }
        break;
    case MinimizeWindow:
        g.DrawLine(&p, 4, 13, 16, 13);
        break;
    case MaximizeWindow:
        if (IsZoomed(state.window)) {
            Point back[] = {{7, 4}, {16, 4}, {16, 13}};
            g.DrawLines(&p, back, ARRAYSIZE(back));
            g.DrawRectangle(&p, 4, 7, 9, 9);
        } else {
            g.DrawRectangle(&p, 4, 4, 12, 12);
        }
        break;
    case CloseWindow:
        g.DrawLine(&p, 5, 5, 15, 15);
        g.DrawLine(&p, 15, 5, 5, 15);
        break;
    default: break;
    }
}

constexpr int textBoxInset = 10;
constexpr int textBoxVerticalInset = 7;

inline void syncTextInputFont() {
    int fontHeight = -std::max(1, MulDiv(annotationFontSize, state.view.bottom - state.view.top, imageHeight()));
    if (state.textFontHeight == fontHeight) return;
    LOGFONTW settings{};
    wcscpy_s(settings.lfFaceName, annotationFontFamily);
    settings.lfHeight = fontHeight;
    settings.lfWeight = FW_NORMAL;
    settings.lfCharSet = DEFAULT_CHARSET;
    settings.lfOutPrecision = OUT_TT_PRECIS;
    settings.lfQuality = ANTIALIASED_QUALITY;
    HFONT font = CreateFontIndirectW(&settings);
    if (!font) return;
    SendMessageW(state.textInput, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    if (state.textFont) DeleteObject(state.textFont);
    state.textFont = font;
    state.textFontHeight = fontHeight;
}

inline void resetTextBackdrop() {
    if (state.textBackdrop) DeleteObject(state.textBackdrop);
    state.textBackdrop = nullptr;
}

inline void positionTextControl() {
    const RECT &box = state.textBox;
    resetTextBackdrop();
    SetWindowPos(state.textInput, nullptr, box.left + textBoxInset, box.top + textBoxVerticalInset,
                 box.right - box.left - 2 * textBoxInset, box.bottom - box.top - 2 * textBoxVerticalInset,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    InvalidateRect(state.textInput, nullptr, TRUE);
}

inline void placeTextBox(int boxWidth, int boxHeight) {
    const RECT &view = state.view;
    const RECT &canvas = state.canvas;
    int x = view.left + MulDiv(state.textAnchor.x, view.right - view.left, imageWidth());
    int y = view.top + MulDiv(state.textAnchor.y, view.bottom - view.top, imageHeight());
    x = std::clamp(x, int(canvas.left), int(std::max(canvas.left, canvas.right - boxWidth)));
    y = std::clamp(y, int(canvas.top), int(std::max(canvas.top, canvas.bottom - boxHeight)));
    const RECT previous = state.textBox;
    state.textBox = {x, y, x + boxWidth, y + boxHeight};
    if (EqualRect(&previous, &state.textBox)) return;
    if (!state.textDragPreview) positionTextControl();
    InvalidateRect(state.window, &previous, FALSE);
    InvalidateRect(state.window, &state.textBox, FALSE);
}

inline void restoreTextControlAfterDrag() {
    if (!state.textDragPreview) return;
    state.textDragPreview = false;
    positionTextControl();
    ShowWindow(state.textInput, SW_SHOWNA);
    InvalidateRect(state.window, &state.textBox, FALSE);
}

inline void layoutTextInput() {
    if (!state.textInput || IsRectEmpty(&state.view)) return;
    syncTextInputFont();
    const RECT &canvas = state.canvas;
    wchar_t text[1001]{};
    int length = GetWindowTextW(state.textInput, text, ARRAYSIZE(text));
    RECT measured{};
    TEXTMETRICW metrics{};
    HDC dc = GetDC(state.textInput);
    if (dc) {
        auto font = reinterpret_cast<HFONT>(SendMessageW(state.textInput, WM_GETFONT, 0, 0));
        auto previous = font ? SelectObject(dc, font) : nullptr;
        GetTextMetricsW(dc, &metrics);
        if (length) DrawTextW(dc, text, length, &measured, DT_CALCRECT | DT_NOPREFIX | DT_EXPANDTABS);
        if (previous) SelectObject(dc, previous);
        ReleaseDC(state.textInput, dc);
    }
    const int boxWidth = std::clamp(int(measured.right) + 2 * textBoxInset + 4, 100,
                                    int(std::max(100L, canvas.right - canvas.left)));
    const int maxHeight = std::max(40L, canvas.bottom - canvas.top);
    const RECT previous = state.textBox;
    int boxHeight = std::clamp(int(previous.bottom - previous.top), 40, maxHeight);
    if (boxWidth != previous.right - previous.left) {
        // Let the native edit control wrap at the new width before counting lines.
        SetWindowPos(state.textInput, nullptr, 0, 0, boxWidth - 2 * textBoxInset,
                     boxHeight - 2 * textBoxVerticalInset, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    }
    int lines = int(SendMessageW(state.textInput, EM_GETLINECOUNT, 0, 0));
    boxHeight = std::clamp(lines * int(std::max(1L, metrics.tmHeight)) + 2 * textBoxVerticalInset + 2, 40, maxHeight);
    placeTextBox(boxWidth, boxHeight);
    // The native edit paints transparent glyphs over the canvas. Erase old
    // glyphs even when the new text fits in the same box.
    if (EqualRect(&previous, &state.textBox)) InvalidateRect(state.textInput, nullptr, TRUE);
}

inline bool layoutImageView(const POINT *zoomAnchor = nullptr, bool canvasChanged = false) {
    RECT fit{};
    if (state.image) {
        const RECT &viewport = state.canvas;
        const int availableW = std::max(1L, viewport.right - viewport.left);
        const int availableH = std::max(1L, viewport.bottom - viewport.top);
        state.viewScale = state.zoom > 0 ? state.zoom :
            std::min({double(availableW) / imageWidth(), double(availableH) / imageHeight(), 1.0});
        const int w = std::max(1, int(std::lround(imageWidth() * state.viewScale)));
        const int h = std::max(1, int(std::lround(imageHeight() * state.viewScale)));
        const int centerX = (viewport.left + viewport.right - w) / 2;
        const int centerY = (viewport.top + viewport.bottom - h) / 2;
        int left = centerX + state.viewOffset.x, top = centerY + state.viewOffset.y;
        if (zoomAnchor && !IsRectEmpty(&state.view)) {
            left = zoomAnchor->x - MulDiv(zoomAnchor->x - state.view.left, w, state.view.right - state.view.left);
            top = zoomAnchor->y - MulDiv(zoomAnchor->y - state.view.top, h, state.view.bottom - state.view.top);
        }
        left = w > availableW ? std::clamp(left, int(viewport.right - w), int(viewport.left)) : centerX;
        top = h > availableH ? std::clamp(top, int(viewport.bottom - h), int(viewport.top)) : centerY;
        state.viewOffset = {left - centerX, top - centerY};
        fit = {left, top, left + w, top + h};
    }
    if (EqualRect(&fit, &state.view) && !canvasChanged) return false;
    state.preview.reset();
    state.view = fit;
    resetTextBackdrop();
    layoutTextInput();
    if (state.textInput) InvalidateRect(state.textInput, nullptr, TRUE);
    return true;
}

inline void layout(const POINT *zoomAnchor = nullptr) {
    RECT client{};
    GetClientRect(state.window, &client);
    const RECT oldCanvas = state.canvas;
    constexpr int buttonWidth = preferredButtonWidth;
    const int windowControlsLeft = client.right - 8 - 3 * (buttonWidth + 2);
    int x = 46, y = toolTop;
    auto reserveGroup = [&](int w) {
        const int limit = y == toolTop ? windowControlsLeft - groupGap : client.right - 14;
        if (x + w > limit) {
            x = 14;
            y += toolRowPitch;
        }
    };
    for (auto group : toolGroups) {
        reserveGroup((group.last - group.first + 1) * (buttonWidth + 1) + 2 * groupPadding);
        x += groupPadding;
        for (int i = group.first; i <= group.last; ++i) {
            state.buttons[i] = {x, y, x + buttonWidth, y + toolSize};
            x += buttonWidth + 1;
        }
        x += groupPadding + groupGap;
    }
    static const int saveWidth = ui_button::textButtonWidth(saveButtonText, FontStyleRegular);
    static const int doneWidth = ui_button::textButtonWidth(doneButtonText, FontStyleRegular);
    reserveGroup(saveWidth + doneWidth + 6);
    state.buttons[Save] = {x, y, x + saveWidth, y + toolSize};
    x += saveWidth + 6;
    state.buttons[Done] = {x, y, x + doneWidth, y + toolSize};
    state.toolbarBottom = toolbarHeight + y - toolTop;
    x = windowControlsLeft;
    for (int i = MinimizeWindow; i <= CloseWindow; ++i) {
        state.buttons[i] = {x, toolTop, x + buttonWidth, toolTop + toolSize};
        x += buttonWidth + 2;
    }
    state.canvas = {0, state.toolbarBottom, client.right, client.bottom};
    if (state.panelVisible) {
        state.panel = {client.right - 308, state.toolbarBottom, client.right, client.bottom};
        const int right = client.right - translation_panel::panelPadding;
        state.panelClose = {right - 30, state.toolbarBottom + 8, right, state.toolbarBottom + 38};
        state.canvas.right = state.panel.left;
        const int left = state.panel.left + translation_panel::panelPadding;
        constexpr int size = translation_panel::headerButtonSize;
        SetWindowPos(state.outputCopy, nullptr, left, state.toolbarBottom + 7, size, size,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        const RECT body = translation_panel::bodyBounds(state.panel);
        SetWindowPos(state.output, nullptr, body.left, body.top, std::max(1L, body.right - body.left),
                     std::max(1L, body.bottom - body.top), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    layoutImageView(zoomAnchor, !EqualRect(&oldCanvas, &state.canvas));
    const int zoomWidth = ui_button::textButtonWidth(zoomButtonText().c_str(), FontStyleBold);
    state.zoomButton = {footerInset, client.bottom - footerHeight + 4, footerInset + zoomWidth, client.bottom - 4};
    if (state.tooltip) {
        for (UINT_PTR i = 0; i < ToolCount; ++i) {
            TOOLINFOW tip{sizeof(tip)};
            tip.hwnd = state.window;
            tip.uId = i + 1;
            tip.rect = state.buttons[i];
            SendMessageW(state.tooltip, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&tip));
        }
    }
}

inline void setZoom(double scale, const POINT *zoomAnchor = nullptr) {
    state.zoom = scale;
    if (!zoomAnchor) state.viewOffset = {};
    layout(zoomAnchor);
    InvalidateRect(state.window, nullptr, FALSE);
}

inline bool canZoom() {
    return state.image && !state.dragging && !state.draggingText && !state.resizeEdge && !state.panning;
}

inline bool canPan() {
    if (!canZoom()) return false;
    const RECT &viewport = state.canvas;
    return state.view.right - state.view.left > viewport.right - viewport.left ||
           state.view.bottom - state.view.top > viewport.bottom - viewport.top;
}

inline bool isAltKey(WPARAM key) {
    return key == VK_MENU || key == VK_LMENU || key == VK_RMENU;
}

inline bool setRawKeyboardTarget(HWND target) {
    const RAWINPUTDEVICE device{0x01, 0x06, target ? 0u : DWORD(RIDEV_REMOVE), target};
    return RegisterRawInputDevices(&device, 1, sizeof(device)) != FALSE;
}

inline void handleRawPanModifier(const RAWKEYBOARD &keyboard) {
    if (!isAltKey(keyboard.VKey)) return;
    const unsigned key = keyboard.VKey == VK_RMENU ||
                         (keyboard.VKey == VK_MENU && (keyboard.Flags & RI_KEY_E0)) ? 2u : 1u;
    const unsigned previous = state.rawAltKeys;
    if (keyboard.Flags & RI_KEY_BREAK) state.rawAltKeys &= ~key;
    else state.rawAltKeys |= key;
    if (previous != state.rawAltKeys) InvalidateRect(state.window, nullptr, FALSE);
}

inline bool handlePanModifier(UINT message, WPARAM key) {
    if (!isAltKey(key)) return false;
    switch (message) {
        case WM_SYSKEYDOWN: case WM_KEYDOWN:
            if (!state.panAltDown) InvalidateRect(state.window, nullptr, FALSE);
            state.panAltDown = true;
            return true;
        case WM_SYSKEYUP: case WM_KEYUP:
            if (state.panAltDown) InvalidateRect(state.window, nullptr, FALSE);
            state.panAltDown = false;
            return true;
        default: return false;
    }
}

inline bool panModifierHeld() {
    return state.panAltDown || state.rawAltKeys ||
           GetAsyncKeyState(VK_MENU) < 0 || GetAsyncKeyState(VK_LMENU) < 0 ||
           GetAsyncKeyState(VK_RMENU) < 0 || GetKeyState(VK_MENU) < 0;
}

inline void beginCanvasPan(POINT p) {
    state.lastPanPoint = p;
    state.panning = true;
    if (GetFocus() != state.window) SetFocus(state.window);
    if (GetCapture() != state.window) SetCapture(state.window);
    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
    if (state.textInput) {
        state.textDragPreview = true;
        ShowWindow(state.textInput, SW_HIDE);
        InvalidateRect(state.window, &state.textBox, FALSE);
    }
}

inline void moveCanvasPan(POINT p) {
    state.viewOffset.x += p.x - state.lastPanPoint.x;
    state.viewOffset.y += p.y - state.lastPanPoint.y;
    state.lastPanPoint = p;
    if (layoutImageView()) InvalidateRect(state.window, &state.canvas, FALSE);
}

inline void endCanvasPan() {
    if (!state.panning) return;
    state.panning = false;
    state.preview.reset();
    InvalidateRect(state.window, &state.canvas, FALSE);
}

inline bool hitsCanvasImage(POINT p) {
    return PtInRect(&state.canvas, p) && PtInRect(&state.view, p);
}

inline bool drawingTool(Tool tool) {
    return tool >= Pan && tool <= Text;
}

inline void extendBrush(POINT p) {
    if (state.brushPath.empty() || state.brushPath.back().X != p.x || state.brushPath.back().Y != p.y)
        state.brushPath.emplace_back(p.x, p.y);
}

inline void drawGesture(Graphics &g) {
    if (state.tool == Mosaic) {
        for (const auto &cell : state.cells) {
            SolidBrush brush(cell.color);
            g.FillRectangle(&brush, cell.bounds);
        }
        return;
    }
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    const float thickness = std::clamp(float(std::min(imageWidth(), imageHeight())) / 240, 2.0f, 6.0f) + 3.0f;
    Pen pen(annotationColor(), thickness);
    pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    pen.SetLineJoin(LineJoinRound);
    if (state.tool == Freehand) {
        if (state.brushPath.size() > 1) {
            g.DrawLines(&pen, state.brushPath.data(), int(state.brushPath.size()));
        } else if (!state.brushPath.empty()) {
            auto p = state.brushPath.front();
            SolidBrush dot(annotationColor());
            g.FillEllipse(&dot, p.X - thickness / 2, p.Y - thickness / 2, thickness, thickness);
        }
        return;
    }
    const auto a = state.anchor, b = state.current;
    Rect r(std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x), std::abs(a.y - b.y));
    switch (state.tool) {
    case Outline:
        g.DrawRectangle(&pen, r);
        break;
    case Solid: {
        SolidBrush solid(annotationColor());
        if (r.Width > 0 && r.Height > 0) {
            const float radius = std::min(thickness, float(std::min(r.Width, r.Height))) / 2;
            floating_card::fillRounded(g, solid, float(r.X), float(r.Y), float(r.Width), float(r.Height), radius);
        }
        break;
    }
    case Circle: {
        int diameter = std::min(r.Width, r.Height);
        g.DrawEllipse(&pen, a.x - (b.x < a.x ? diameter : 0),
                      a.y - (b.y < a.y ? diameter : 0), diameter, diameter);
        break;
        }
    case Line: case Arrow: {
        g.DrawLine(&pen, int(a.x), int(a.y), int(b.x), int(b.y));
        float dx = float(b.x - a.x), dy = float(b.y - a.y);
        float distance = std::hypot(dx, dy);
        if (state.tool == Arrow && distance > 5.0f) {
            float length = std::min(distance * 0.45f, 7 * thickness);
            PointF back(b.x - dx * length / distance, b.y - dy * length / distance);
            float sx = dy * length * 0.46f / distance, sy = dx * length * 0.46f / distance;
            PointF points[] = {{back.X + sx, back.Y - sy}, {float(b.x), float(b.y)}, {back.X - sx, back.Y + sy}};
            g.DrawLines(&pen, points, ARRAYSIZE(points));
        }
        break;
    }
    default: break;
    }
}

inline void addMosaic(POINT from, POINT to) {
    int steps = std::max<LONG>(1, (std::max(std::abs(to.x - from.x), std::abs(to.y - from.y)) + 4) / 5);
    for (int i = 0; i <= steps; ++i) {
        int x = from.x + MulDiv(to.x - from.x, i, steps);
        int y = from.y + MulDiv(to.y - from.y, i, steps);
        for (int row = std::max(0, y - 6) / tile; row <= std::min(imageHeight() - 1, y + 6) / tile; ++row) {
            for (int col = std::max(0, x - 6) / tile; col <= std::min(imageWidth() - 1, x + 6) / tile; ++col) {
                if (!state.cellIds.insert(size_t(row) * imageWidth() + col).second) continue;
                Rect cell(col * tile, row * tile, std::min(tile, imageWidth() - col * tile),
                          std::min(tile, imageHeight() - row * tile));
                BitmapData data{};
                if (state.image->LockBits(&cell, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) continue;
                unsigned r = 0, g = 0, b = 0;
                for (int yy = 0; yy < cell.Height; ++yy) {
                    auto scan = static_cast<const BYTE *>(data.Scan0) + ptrdiff_t(yy) * data.Stride;
                    for (int xx = 0; xx < cell.Width; ++xx) {
                        b += scan[xx * 4]; g += scan[xx * 4 + 1]; r += scan[xx * 4 + 2];
                    }
                }
                state.image->UnlockBits(&data);
                int count = cell.Width * cell.Height;
                state.cells.push_back({cell, Color(BYTE(r / count), BYTE(g / count), BYTE(b / count))});
            }
        }
    }
}

inline POINT imagePoint(POINT p) {
    int w = state.view.right - state.view.left, h = state.view.bottom - state.view.top;
    return {std::clamp(MulDiv(p.x - state.view.left, imageWidth(), w), 0, imageWidth() - 1),
            std::clamp(MulDiv(p.y - state.view.top, imageHeight(), h), 0, imageHeight() - 1)};
}

inline size_t textAnnotationAt(POINT client) {
    if (state.tool != Text || !hitsCanvasImage(client)) return noTextAnnotation;
    const POINT p = imagePoint(client);
    for (size_t i = state.annotations.size(); i > 0; --i) {
        const auto &text = state.annotations[i - 1];
        RectF bounds = text.bounds;
        bounds.Offset(float(text.position.x), float(text.position.y));
        bounds.Inflate(3, 3);
        if (bounds.Contains(float(p.x), float(p.y))) return i - 1;
    }
    return noTextAnnotation;
}

inline void beginTextDrag(POINT cursor, POINT position) {
    const RECT &view = state.view;
    state.textAnchor = position;
    state.textPress = cursor;
    state.textDragMoved = false;
    state.textDragOffset = {cursor.x - view.left - MulDiv(position.x, view.right - view.left, imageWidth()),
                            cursor.y - view.top - MulDiv(position.y, view.bottom - view.top, imageHeight())};
    state.draggingText = true;
    SetCapture(state.window);
}

inline void invalidateEdit() {
    state.preview.reset();
    state.dirty = state.revision != state.savedRevision;
    InvalidateRect(state.window, nullptr, FALSE);
}

inline bool saveEditPatch(EditPatch patch) {
    patch.before = state.revision;
    patch.after = state.nextRevision + 1;
    try {
        state.undo.push_back(std::move(patch));
    } catch (...) {
        return false;
    }
    for (const auto &undone : state.redo) state.historyBytes -= undone.pixelBytes();
    state.redo.clear();
    state.historyBytes += state.undo.back().pixelBytes();
    constexpr size_t historyBudget = 128 * 1024 * 1024;
    while (state.historyBytes > historyBudget && state.undo.size() > 1) {
        state.historyBytes -= state.undo.front().pixelBytes();
        state.undo.pop_front();
    }
    state.revision = ++state.nextRevision;
    return true;
}

inline std::unique_ptr<Bitmap> cloneCanvasImage(Bitmap &source) {
    std::unique_ptr<Bitmap> clone(source.Clone(Rect(0, 0, imageWidth(), imageHeight()), PixelFormat32bppARGB));
    return clone && clone->GetLastStatus() == Ok ? std::move(clone) : nullptr;
}

inline bool recordEdit(Rect requested, size_t textIndex = noTextAnnotation) {
    Rect region;
    EditPatch patch;
    patch.textIndex = textIndex;
    if (textIndex == noTextAnnotation) {
        if (!Rect::Intersect(region, requested, Rect(0, 0, imageWidth(), imageHeight()))) return false;
        if (!state.originalImage) state.originalImage = cloneCanvasImage(*state.image);
        if (!state.originalImage) return false;
        patch.rasterEdited = state.rasterEdited;
        patch.region = region;
        try {
            patch.pixels.resize(size_t(region.Width) * region.Height);
        } catch (...) {
            return false;
        }
        BitmapData data{};
        if (state.image->LockBits(&region, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) return false;
        for (int y = 0; y < region.Height; ++y) {
            auto row = static_cast<const BYTE *>(data.Scan0) + ptrdiff_t(y) * data.Stride;
            memcpy(patch.pixels.data() + size_t(y) * region.Width, row, size_t(region.Width) * sizeof(DWORD));
        }
        state.image->UnlockBits(&data);
    } else if (textIndex < state.annotations.size()) {
        patch.text = state.annotations[textIndex];
    }
    if (!saveEditPatch(std::move(patch))) return false;
    if (textIndex == noTextAnnotation) state.rasterEdited = true;
    return true;
}

inline void stepHistory(bool redo) {
    auto &from = redo ? state.redo : state.undo;
    auto &to = redo ? state.undo : state.redo;
    if (!state.image || state.dragging || state.draggingText || from.empty()) return;
    try {
        to.emplace_back();
    } catch (...) {
        return;
    }
    auto &patch = from.back();
    if (patch.clearsCanvas) {
        if (patch.image) state.image.swap(patch.image);
        state.annotations.swap(patch.annotations);
        std::swap(state.rasterEdited, patch.rasterEdited);
    } else if (patch.textIndex != noTextAnnotation) {
        if (!patch.text.glyphs) {
            patch.text = std::move(state.annotations.back());
            state.annotations.pop_back();
        } else if (patch.textIndex == state.annotations.size()) {
            // Undo removes the last annotation and keeps capacity for redo.
            state.annotations.push_back(std::move(patch.text));
        } else {
            std::swap(patch.text, state.annotations[patch.textIndex]);
        }
    } else {
        BitmapData data{};
        if (state.image->LockBits(&patch.region, ImageLockModeRead | ImageLockModeWrite,
                                  PixelFormat32bppARGB, &data) != Ok) {
            to.pop_back();
            return;
        }
        for (int y = 0; y < patch.region.Height; ++y) {
            auto row = reinterpret_cast<DWORD *>(static_cast<BYTE *>(data.Scan0) + ptrdiff_t(y) * data.Stride);
            std::swap_ranges(row, row + patch.region.Width,
                             patch.pixels.data() + size_t(y) * patch.region.Width);
        }
        state.image->UnlockBits(&data);
        std::swap(state.rasterEdited, patch.rasterEdited);
    }
    state.revision = redo ? patch.after : patch.before;
    to.back() = std::move(patch);
    from.pop_back();
    invalidateEdit();
}

inline Rect gestureBounds() {
    if (state.tool == Mosaic) {
        Rect area;
        for (const auto &cell : state.cells) {
            if (area.IsEmptyArea()) area = cell.bounds;
            else Rect::Union(area, area, cell.bounds);
        }
        return area;
    }
    POINT a = state.anchor, b = state.current;
    int left = std::min(a.x, b.x), top = std::min(a.y, b.y);
    int right = std::max(a.x, b.x), bottom = std::max(a.y, b.y);
    if (state.tool == Freehand) {
        if (state.brushPath.empty()) return {};
        for (const auto &point : state.brushPath) {
            left = std::min(left, point.X); right = std::max(right, point.X);
            top = std::min(top, point.Y); bottom = std::max(bottom, point.Y);
        }
    } else if (a.x == b.x && a.y == b.y) {
        return {};
    }
    // Include the widest arrowhead, rounded caps and anti-aliased edges.
    constexpr int padding = 40;
    return {left - padding, top - padding,
            right - left + 2 * padding + 1, bottom - top + 2 * padding + 1};
}

inline bool updateGestureRaster() {
    const Rect imageArea(0, 0, imageWidth(), imageHeight());
    const size_t samples = state.brushPath.size() + state.cells.size();
    if (state.gestureRaster && state.gestureRasterSamples == samples &&
        state.gestureRasterEnd.x == state.current.x && state.gestureRasterEnd.y == state.current.y)
        return true;
    if (!state.gestureRaster) {
        state.gestureRaster.reset(state.image->Clone(imageArea, PixelFormat32bppARGB));
        if (!state.gestureRaster || state.gestureRaster->GetLastStatus() != Ok) {
            state.gestureRaster.reset();
            return false;
        }
    }
    // Redraw from the original pixels so anti-aliased edges do not accumulate.
    Graphics raster(state.gestureRaster.get());
    const Rect &previous = state.gestureRasterBounds;
    if (!previous.IsEmptyArea()) {
        const auto saved = raster.Save();
        raster.SetCompositingMode(CompositingModeSourceCopy);
        raster.SetInterpolationMode(InterpolationModeNearestNeighbor);
        raster.SetPixelOffsetMode(PixelOffsetModeHalf);
        raster.DrawImage(state.image.get(), previous, previous.X, previous.Y,
                         previous.Width, previous.Height, UnitPixel);
        raster.Restore(saved);
    }
    drawGesture(raster);
    Rect::Intersect(state.gestureRasterBounds, gestureBounds(), imageArea);
    state.gestureRasterSamples = samples;
    state.gestureRasterEnd = state.current;
    state.preview.reset();
    return true;
}

inline void clearGestureRaster() {
    if (!state.gestureRaster) return;
    state.gestureRaster.reset();
    state.gestureRasterBounds = {};
    state.preview.reset();
}

inline std::unique_ptr<Bitmap> rasterize(Bitmap &input) {
    if (input.GetLastStatus() != Ok || !image_bounds::pixelBytes(input.GetWidth(), input.GetHeight()))
        return {};
    int w = int(input.GetWidth()), h = int(input.GetHeight());
    auto result = std::make_unique<Bitmap>(w, h, PixelFormat32bppARGB);
    Graphics copy(result.get());
    copy.SetCompositingMode(CompositingModeSourceCopy);
    if (copy.DrawImage(&input, Rect(0, 0, w, h), 0, 0, w, h, UnitPixel) != Ok) return {};
    return result;
}

inline void paintAnnotations(Graphics &graphics, bool preview = false) {
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    for (size_t i = 0; i < state.annotations.size(); ++i) {
        if (preview && state.editingText == i) continue;
        const auto &text = state.annotations[i];
        const POINT position = preview && state.movingText == i ? state.textAnchor : text.position;
        auto saved = graphics.Save();
        graphics.TranslateTransform(float(position.x), float(position.y));
        SolidBrush ink(text.ink);
        graphics.FillPath(&ink, text.glyphs.get());
        graphics.Restore(saved);
    }
}

inline std::unique_ptr<Bitmap> flattenAnnotations() {
    auto result = cloneCanvasImage(*state.image);
    if (!result) return {};
    Graphics graphics(result.get());
    paintAnnotations(graphics);
    return result;
}

inline HGLOBAL exportImage(bool whiteBackground = false) {
    if (!state.image) return nullptr;
    auto flattened = state.annotations.empty() ? nullptr : flattenAnnotations();
    if (!state.annotations.empty() && !flattened) return nullptr;
    Bitmap *image = flattened ? flattened.get() : state.image.get();
    int w = imageWidth(), h = imageHeight();
    DWORD bytes = image_bounds::pixelBytes(w, h);
    HGLOBAL dib = GlobalAlloc(GHND, sizeof(BITMAPINFOHEADER) + size_t(bytes));
    if (!dib) return nullptr;
    auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
    Rect area(0, 0, w, h);
    BitmapData source{};
    if (!header || image->LockBits(&area, ImageLockModeRead, PixelFormat32bppARGB, &source) != Ok) {
        if (header) GlobalUnlock(dib);
        GlobalFree(dib);
        return nullptr;
    }
    *header = {sizeof(*header), w, h, 1, 32, BI_RGB, bytes};
    BYTE *target = reinterpret_cast<BYTE *>(header + 1);
    for (int y = 0; y < h; ++y) {
        const BYTE *src = static_cast<const BYTE *>(source.Scan0) + ptrdiff_t(y) * source.Stride;
        auto row = target + size_t(h - 1 - y) * w * 4;
        memcpy(row, src, size_t(w) * 4);
        if (whiteBackground) {
            for (int x = 0; x < w; ++x, row += 4) {
                unsigned alpha = row[3];
                for (int channel = 0; channel < 3; ++channel)
                    row[channel] = BYTE((row[channel] * alpha + 127) / 255 + 255 - alpha);
                row[3] = 255;
            }
        }
    }
    image->UnlockBits(&source);
    GlobalUnlock(dib);
    return dib;
}

inline void finishTextInput(bool commit);

inline bool allowReplace() {
    finishTextInput(true);
    return !state.dirty || MessageBoxW(state.window, L"当前图片还有未保存的编辑，继续吗？",
                                       L"SCREEN 图片工作台", MB_OKCANCEL | MB_ICONQUESTION) == IDOK;
}

inline void hidePanel() {
    if (state.cancel.h) SetEvent(state.cancel.h);
    state.panelVisible = state.panelCloseHot = false;
    ShowWindow(state.output, SW_HIDE);
    ShowWindow(state.outputCopy, SW_HIDE);
    layout();
    InvalidateRect(state.window, nullptr, FALSE);
}

inline void replace(std::unique_ptr<Bitmap> image) {
    finishTextInput(false);
    if ((state.dragging || state.draggingText || state.panning) && GetCapture() == state.window) ReleaseCapture();
    state.dragging = false;
    clearGestureRaster();
    state.preview.reset();
    state.image = std::move(image);
    state.originalImage.reset();
    state.rasterEdited = false;
    state.zoom = 0;
    state.viewOffset = {};
    state.zoomWheelDelta = 0;
    state.zoomHot = state.zoomPressed = false;
    state.annotations.clear();
    state.undo.clear();
    state.redo.clear();
    state.historyBytes = 0;
    state.revision = state.savedRevision = state.nextRevision = 0;
    state.dirty = false;
    hidePanel();
}

inline void show() {
    if (IsIconic(state.window)) ShowWindow(state.window, SW_RESTORE);
    else ShowWindow(state.window, SW_SHOW);
    SetForegroundWindow(state.window);
}

inline bool openDib(HGLOBAL dib, bool confirm = true) {
    if (confirm && !allowReplace()) return false;
    auto header = static_cast<const BITMAPINFOHEADER *>(GlobalLock(dib));
    if (!header) return false;
    std::unique_ptr<Bitmap> image;
    DWORD bytes = image_bounds::dibBytes(*header);
    if (bytes && bytes <= GlobalSize(dib)) {
        int stride = header->biWidth * 4;
        auto top = reinterpret_cast<const BYTE *>(header + 1) + size_t(header->biHeight - 1) * stride;
        Bitmap source(header->biWidth, header->biHeight, -stride, PixelFormat32bppARGB, const_cast<BYTE *>(top));
        image = rasterize(source);
    }
    GlobalUnlock(dib);
    if (!image) return false;
    replace(std::move(image));
    show();
    return true;
}

inline void importImage() {
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = state.window;
    dialog.lpstrFilter = L"图片文件\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0所有文件\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = ARRAYSIZE(path);
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    Bitmap file(path, FALSE);
    auto image = rasterize(file);
    if (!image) {
        toast::show(state.window, L"无法打开这张图片，或图片尺寸超出支持范围。", toast::Kind::Error);
        return;
    }
    if (!allowReplace()) return;
    state.hooks.newDocument();
    replace(std::move(image));
}

inline void save() {
    wchar_t path[MAX_PATH] = L"SCREEN.png";
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = state.window;
    dialog.lpstrFilter = L"PNG 图像\0*.png\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = ARRAYSIZE(path);
    dialog.lpstrDefExt = L"png";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) return;
    HGLOBAL image = exportImage();
    if (image && savePng(image, path)) {
        state.savedRevision = state.revision;
        state.dirty = false;
        toast::show(state.window, L"图片已保存。", toast::Kind::Success);
    }
    else toast::show(state.window, L"无法保存图片。", toast::Kind::Error);
    if (image) GlobalFree(image);
}

inline void applyText(POINT p, const std::wstring &text, Color ink, size_t index = noTextAnnotation,
                      std::shared_ptr<GraphicsPath> editedGlyphs = {}) {
    if (text.empty()) return;
    FontFamily family(annotationFontFamily);
    if (index != noTextAnnotation) {
        const auto &existing = state.annotations[index];
        if (*existing.content == text && existing.ink.GetValue() == ink.GetValue() &&
            existing.position.x == p.x && existing.position.y == p.y) return;
    }
    TextAnnotation annotation;
    try {
        annotation.glyphs = std::move(editedGlyphs);
        if (!annotation.glyphs) {
            annotation.glyphs = std::make_shared<GraphicsPath>();
            if (annotation.glyphs->AddString(text.c_str(), -1, &family, annotationFontStyle, annotationFontSize,
                                             PointF(), StringFormat::GenericTypographic()) != Ok) return;
        }
        if (annotation.glyphs->GetBounds(&annotation.bounds) != Ok || annotation.bounds.IsEmptyArea()) return;
        annotation.content = std::make_shared<const std::wstring>(text);
        annotation.position = p;
        annotation.ink = ink;
        if (index == noTextAnnotation) state.annotations.push_back(std::move(annotation));
    } catch (...) {
        return;
    }
    if (index == noTextAnnotation) {
        if (!recordEdit({}, state.annotations.size() - 1)) {
            state.annotations.pop_back();
            return;
        }
        state.undo.back().text = {};
    } else {
        if (!recordEdit({}, index)) return;
        state.annotations[index] = std::move(annotation);
    }
    invalidateEdit();
}

inline void applyText(POINT p, const std::wstring &text) {
    applyText(p, text, annotationColor());
}

inline std::shared_ptr<GraphicsPath> draftTextGlyphs(HWND input, std::wstring_view text) {
    if (text.empty() || !state.textFont || IsRectEmpty(&state.view)) return {};
    RECT format{};
    SendMessageW(input, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&format));
    TEXTMETRICW metrics{};
    HDC dc = GetDC(input);
    if (!dc) return {};
    auto previous = SelectObject(dc, state.textFont);
    const bool measured = GetTextMetricsW(dc, &metrics) != FALSE;
    if (previous) SelectObject(dc, previous);
    ReleaseDC(input, dc);
    if (!measured) return {};

    FontFamily family(annotationFontFamily);
    const UINT16 em = family.GetEmHeight(annotationFontStyle);
    if (!em) return {};
    const float fontSize = float(-state.textFontHeight);
    const float fontAscent = fontSize * family.GetCellAscent(annotationFontStyle) / em;
    const int lineCount = int(SendMessageW(input, EM_GETLINECOUNT, 0, 0));
    auto glyphs = std::make_shared<GraphicsPath>();
    for (int line = 0; line < lineCount; ++line) {
        const auto start = SendMessageW(input, EM_LINEINDEX, line, 0);
        if (start < 0 || size_t(start) >= text.size()) break;
        const auto next = SendMessageW(input, EM_LINEINDEX, line + 1, 0);
        auto content = text.substr(size_t(start), next < 0 ? text.size() : size_t(next - start));
        while (!content.empty() && (content.back() == L'\r' || content.back() == L'\n')) content.remove_suffix(1);
        if (content.empty()) continue;
        const float top = format.top + line * metrics.tmHeight + metrics.tmAscent - fontAscent;
        if (glyphs->AddString(content.data(), int(content.size()), &family, annotationFontStyle, fontSize,
                              PointF(float(format.left), top), StringFormat::GenericTypographic()) != Ok)
            return {};
    }
    const float sx = float(imageWidth()) / (state.view.right - state.view.left);
    const float sy = float(imageHeight()) / (state.view.bottom - state.view.top);
    const float x = (state.textBox.left + textBoxInset - state.view.left) * sx - state.textAnchor.x;
    const float y = (state.textBox.top + textBoxVerticalInset - state.view.top) * sy - state.textAnchor.y;
    Matrix transform(sx, 0, 0, sy, x, y);
    if (glyphs->Transform(&transform) != Ok) return {};
    return glyphs;
}

inline void finishTextInput(bool commit) {
    HWND input = state.textInput;
    if (!input) return;
    wchar_t text[1001]{};
    std::shared_ptr<GraphicsPath> glyphs;
    if (commit) {
        const int length = GetWindowTextW(input, text, ARRAYSIZE(text));
        try {
            glyphs = draftTextGlyphs(input, std::wstring_view(text, length));
        } catch (...) {
            // Keep the existing text conversion available if outline allocation fails.
        }
    }
    state.textInput = nullptr;
    state.draggingText = false;
    state.textDragPreview = false;
    if (GetCapture() == state.window) ReleaseCapture();
    DestroyWindow(input);
    if (state.textFont) DeleteObject(state.textFont);
    state.textFont = nullptr;
    state.textFontHeight = 0;
    resetTextBackdrop();
    InvalidateRect(state.window, &state.textBox, FALSE);
    InvalidateRect(state.window, &state.buttons[Clear], FALSE);
    state.textBox = {};
    size_t editing = state.editingText;
    state.editingText = noTextAnnotation;
    if (editing != noTextAnnotation) InvalidateRect(state.window, &state.view, FALSE);
    if (commit && state.image) applyText(state.textAnchor, text, state.draftInk, editing, std::move(glyphs));
}

inline void clearCanvasEdits() {
    if (state.rasterEdited || !state.annotations.empty()) {
        EditPatch patch;
        patch.clearsCanvas = true;
        patch.rasterEdited = state.rasterEdited;
        if (state.rasterEdited) {
            patch.image = cloneCanvasImage(*state.originalImage);
            if (!patch.image) return;
        }
        if (!saveEditPatch(std::move(patch))) return;
        auto &saved = state.undo.back();
        if (saved.image) state.image.swap(saved.image);
        state.annotations.swap(saved.annotations);
        state.rasterEdited = false;
    }
    finishTextInput(false);
    invalidateEdit();
}

inline HBRUSH textBackdropBrush(HDC dc);

inline LRESULT CALLBACK textInputProcedure(HWND wnd, UINT msg, WPARAM key, LPARAM value,
                                            UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND && wnd == state.textInput) {
        HDC dc = reinterpret_cast<HDC>(key);
        if (HBRUSH backdrop = textBackdropBrush(dc)) {
            RECT area{};
            POINT origin{};
            GetClientRect(wnd, &area);
            SetBrushOrgEx(dc, 0, 0, &origin);
            FillRect(dc, &area, backdrop);
            SetBrushOrgEx(dc, origin.x, origin.y, nullptr);
            return 1;
        }
    }
    if ((msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || msg == WM_KEYDOWN || msg == WM_KEYUP) && isAltKey(key))
        return SendMessageW(state.window, msg, key, value);
    if (msg == WM_MOUSEWHEEL) {
        POINT cursor{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        RECT input{};
        GetWindowRect(wnd, &input);
        if (!PtInRect(&input, cursor)) return SendMessageW(state.window, msg, key, value);
    }
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
        POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        MapWindowPoints(wnd, state.window, &p, 1);
        if (panModifierHeld()) return SendMessageW(state.window, WM_LBUTTONDOWN, key, MAKELPARAM(p.x, p.y));
        SetFocus(wnd);
        beginTextDrag(p, state.textAnchor);
        return 0;
    }
    if (msg == WM_SETTEXT) {
        auto result = DefSubclassProc(wnd, msg, key, value);
        layoutTextInput();
        return result;
    }
    if (msg == WM_KEYDOWN && (key == VK_ESCAPE || (key == VK_RETURN && GetKeyState(VK_CONTROL) < 0))) {
        finishTextInput(key == VK_RETURN);
        SetFocus(state.window);
        return 0;
    }
    return DefSubclassProc(wnd, msg, key, value);
}

inline void insertText(POINT p, size_t editing = noTextAnnotation) {
    if (state.textInput) {
        SetFocus(state.textInput);
        return;
    }
    state.textInput = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                     0, 0, 0, 0, state.window, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!state.textInput) return;
    if (!SetWindowSubclass(state.textInput, textInputProcedure, 1, 0)) {
        finishTextInput(false);
        return;
    }
    state.textAnchor = p;
    state.editingText = editing;
    state.draftInk = editing == noTextAnnotation ? annotationColor() : state.annotations[editing].ink;
    SendMessageW(state.textInput, EM_SETLIMITTEXT, 1000, 0);
    SendMessageW(state.textInput, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    if (editing != noTextAnnotation) {
        SetWindowTextW(state.textInput, state.annotations[editing].content->c_str());
        const auto length = state.annotations[editing].content->size();
        SendMessageW(state.textInput, EM_SETSEL, length, LPARAM(length));
        InvalidateRect(state.window, &state.view, FALSE);
    }
    layoutTextInput();
    ShowWindow(state.textInput, SW_SHOW);
    SetFocus(state.textInput);
    InvalidateRect(state.window, &state.textBox, FALSE);
    InvalidateRect(state.window, &state.buttons[Clear], FALSE);
}

inline void startOCR(bool extract, bool english) {
    if (state.worker.joinable()) return;
    HGLOBAL dib = exportImage(true);
    if (!dib) return;
    state.cancel.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!state.cancel.h) { GlobalFree(dib); return; }
    state.outputIsTranslation = !extract;
    EnableWindow(state.outputCopy, FALSE);
    SetWindowTextW(state.output, L"识别中…");
    state.panelVisible = true;
    layout();
    ShowWindow(state.output, SW_SHOW);
    ShowWindow(state.outputCopy, SW_SHOWNA);
    InvalidateRect(state.window, nullptr, FALSE);
    try {
        state.worker = std::thread([dib, extract, english, event = state.cancel.h, wnd = state.window] {
            std::wstring result;
            try {
                auto operation = extract ? translation::Operation::Extract : translation::Operation::Translate;
                result = translation::processText(dib, translation::directory(), english, operation, nullptr, event);
            } catch (...) {}
            GlobalFree(dib);
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                state.outputText = std::move(result);
            }
            PostMessageW(wnd, finishedText, 0, 0);
        });
    } catch (...) {
        GlobalFree(dib);
        state.cancel.close();
        SetWindowTextW(state.output, L"无法启动离线识别。");
    }
}

inline void selectColor(size_t index) {
    if (index >= ARRAYSIZE(palette)) return;
    state.colorIndex = index;
    InvalidateRect(state.window, &state.buttons[ColorPicker], FALSE);
    if (state.textInput) {
        state.draftInk = annotationColor();
        InvalidateRect(state.window, &state.textBox, FALSE);
        InvalidateRect(state.textInput, nullptr, TRUE);
    }
}

inline int swatchAt(POINT p) {
    int x = p.x - floating_card::shadowInset - palettePadding;
    int y = p.y - floating_card::shadowInset - palettePadding;
    if (x < 0 || y < 0 || x >= paletteColumns * swatchSize ||
        y >= (int(ARRAYSIZE(palette)) / paletteColumns) * swatchSize) return -1;
    return (y / swatchSize) * paletteColumns + x / swatchSize;
}

inline int translationItemAt(POINT p) {
    LONG x = p.x - floating_card::shadowInset, y = p.y - floating_card::shadowInset - palettePadding;
    if (x < palettePadding || x >= translationSize().cx - palettePadding || y < 0 ||
        y >= translationSize().cy - 2 * palettePadding) return -1;
    return y / translationRowHeight;
}

inline Tool pickerTool(Picker picker) { return picker == Picker::Palette ? ColorPicker : Translate; }

inline bool paintPicker() {
    SIZE size = state.picker == Picker::Palette ? paletteSize : translationSize();
    return floating_card::update(state.pickerWindow, state.pickerOrigin, size, [](Graphics &graphics) {
        Color textColor;
        textColor.SetFromCOLORREF(theme::background);
        if (state.picker == Picker::Translation) {
            for (int i = 0; i < int(ARRAYSIZE(translationChoices)); ++i) {
                LONG y = palettePadding + i * translationRowHeight;
                RECT r{palettePadding, y, translationSize().cx - palettePadding, y + translationRowHeight};
                ui_button::paintText(graphics, r, {Color(0, 0, 0, 0), textColor, 7},
                                     {i == state.hoveredItem}, translationChoices[i]);
            }
            return;
        }
        for (int i = 0; i < int(ARRAYSIZE(palette)); ++i) {
            float x = float(palettePadding + i % paletteColumns * swatchSize);
            float y = float(palettePadding + i / paletteColumns * swatchSize);
            ui_button::paint(graphics, {x + 1, y + 1, swatchSize - 2, swatchSize - 2},
                             {Color(0, 0, 0, 0), textColor, 7}, {i == state.hoveredItem}, [&](Color) {
                auto color = swatchColor(i);
                SolidBrush swatch(color);
                graphics.FillEllipse(&swatch, x + 6, y + 6, 22.0f, 22.0f);
                if (size_t(i) == state.colorIndex) {
                    int luminance = 54 * color.GetR() + 183 * color.GetG() + 19 * color.GetB();
                    Pen check(luminance > 152 * 256 ? Color(26, 26, 26) : Color(255, 255, 255), 1.5f);
                    check.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
                    PointF points[] = {{x + 12, y + 17}, {x + 16, y + 21}, {x + 22, y + 14}};
                    graphics.DrawLines(&check, points, ARRAYSIZE(points));
                }
            });
        }
    });
}

inline void closePicker(bool focusEditor) {
    if (state.picker == Picker::None) return;
    Tool pickerButton = pickerTool(state.picker);
    state.picker = Picker::None;
    if (GetCapture() == state.pickerWindow) ReleaseCapture();
    ShowWindow(state.pickerWindow, SW_HIDE);
    InvalidateRect(state.window, &state.buttons[pickerButton], FALSE);
    if (focusEditor) SetFocus(state.window);
}

inline void acceptPickerItem(int index) {
    Picker picker = state.picker;
    closePicker(true);
    if (picker == Picker::Palette) selectColor(index);
    else if (picker == Picker::Translation) {
        state.translationDirection = index;
        startOCR(false, index == 0);
    }
}

inline LRESULT CALLBACK pickerProc(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
    auto itemAt = [&]() { return state.picker == Picker::Palette ? swatchAt(p) : translationItemAt(p); };
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(wnd, nullptr); return 0;
    case WM_ACTIVATE:
        if (LOWORD(key) == WA_INACTIVE) closePicker(false);
        return 0;
    case WM_CAPTURECHANGED: closePicker(false); return 0;
    case WM_RBUTTONDOWN: closePicker(true); return 0;
    case WM_MOUSEMOVE: {
        if (state.picker == Picker::None) return 0;
        int index = itemAt();
        if (index != state.hoveredItem) {
            state.hoveredItem = index;
            paintPicker();
        }
        SetCursor(LoadCursorW(nullptr, index >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_LBUTTONDOWN: {
        if (state.picker == Picker::None) return 0;
        int index = itemAt();
        if (index >= 0) acceptPickerItem(index);
        else closePicker(false);
        return 0;
    }
    case WM_KEYDOWN: {
        if (state.picker == Picker::None) return 0;
        if (key == VK_ESCAPE) {
            closePicker(true);
            return 0;
        }
        const bool colors = state.picker == Picker::Palette;
        int index = state.hoveredItem;
        if (index < 0) index = colors ? int(state.colorIndex) : state.translationDirection;
        if (key == VK_RETURN || key == VK_SPACE) {
            acceptPickerItem(index);
            return 0;
        }
        if (colors && key == VK_LEFT && index % paletteColumns > 0) --index;
        else if (colors && key == VK_RIGHT && index % paletteColumns < paletteColumns - 1) ++index;
        else if (key == VK_UP) index -= colors ? paletteColumns : 1;
        else if (key == VK_DOWN) index += colors ? paletteColumns : 1;
        state.hoveredItem = std::clamp(index, 0, int(colors ? ARRAYSIZE(palette) : ARRAYSIZE(translationChoices)) - 1);
        paintPicker();
        return 0;
    }
    }
    return DefWindowProcW(wnd, msg, key, value);
}

inline void showPicker(Picker picker) {
    if (state.picker != Picker::None) {
        bool same = state.picker == picker;
        closePicker(same);
        if (same) return;
    }
    const Tool tool = pickerTool(picker);
    RECT button = state.buttons[tool];
    POINT top{(button.left + button.right) / 2, button.top}, bottom{top.x, button.bottom};
    ClientToScreen(state.window, &top);
    ClientToScreen(state.window, &bottom);
    RECT work = capture_cards::workArea(MonitorFromPoint(bottom, MONITOR_DEFAULTTONEAREST));
    constexpr LONG inset = floating_card::shadowInset;
    SIZE size = picker == Picker::Palette ? paletteSize : translationSize();
    LONG w = size.cx + 2 * inset, h = size.cy + 2 * inset;
    LONG x = std::clamp(bottom.x - w / 2, work.left, std::max(work.left, work.right - w));
    LONG y = bottom.y + 6 - inset;
    if (y + h > work.bottom) y = top.y - 6 - size.cy - inset;
    y = std::clamp(y, work.top, std::max(work.top, work.bottom - h));
    state.pickerOrigin = {x, y};
    state.hoveredItem = picker == Picker::Palette ? int(state.colorIndex) : state.translationDirection;
    state.picker = picker;
    if (!paintPicker()) {
        state.picker = Picker::None;
        return;
    }
    InvalidateRect(state.window, &state.buttons[tool], FALSE);
    ShowWindow(state.pickerWindow, SW_SHOW);
    SetForegroundWindow(state.pickerWindow);
    SetFocus(state.pickerWindow);
    SetCapture(state.pickerWindow);
}

inline bool enabled(Tool tool) {
    if (tool >= MinimizeWindow) return true;
    if (tool == Undo) return !state.dragging && !state.undo.empty();
    if (tool == Redo) return !state.dragging && !state.redo.empty();
    if (tool == Clear)
        return state.image && !state.dragging && !state.draggingText &&
               (state.rasterEdited || !state.annotations.empty() || state.textInput);
    return tool == Screenshot || tool == Import || tool == ColorPicker ||
           (state.image && (!(tool == Extract || tool == Translate) || !state.worker.joinable()));
}

inline void activate(Tool tool) {
    if (tool != Text && tool != ColorPicker && tool != Clear && tool < MinimizeWindow) finishTextInput(true);
    if (!enabled(tool)) return;
    if (drawingTool(tool)) {
        state.tool = tool;
        if (tool == Text) insertText({imageWidth() / 3, imageHeight() / 3});
        InvalidateRect(state.window, nullptr, FALSE);
        return;
    }
    switch (tool) {
    case Screenshot: if (allowReplace()) state.hooks.capture(); break;
    case Import: importImage(); break;
    case Extract: startOCR(true, false); break;
    case Translate: showPicker(Picker::Translation); break;
    case ColorPicker: showPicker(Picker::Palette); break;
    case Undo: stepHistory(false); break;
    case Redo: stepHistory(true); break;
    case Clear: clearCanvasEdits(); break;
    case Save: save(); break;
    case MinimizeWindow: ShowWindow(state.window, SW_MINIMIZE); break;
    case MaximizeWindow:
        ShowWindow(state.window, IsZoomed(state.window) ? SW_RESTORE : SW_MAXIMIZE);
        break;
    case CloseWindow: SendMessageW(state.window, WM_CLOSE, 0, 0); break;
    case Done: {
        auto image = exportImage();
        if (image && state.hooks.done(image)) {
            state.savedRevision = state.revision;
            state.dirty = false;
            hidePanel();
            ShowWindow(state.window, SW_HIDE);
        } else {
            toast::show(state.window, L"无法生成编辑后的截图。", toast::Kind::Error);
        }
        break;
    }
    default: break;
    }
}

inline bool handleHistoryShortcut(const MSG &message) {
    if (message.message != WM_KEYDOWN || !state.window ||
        message.hwnd == state.textInput ||
        (message.hwnd != state.window && !IsChild(state.window, message.hwnd)) ||
        GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_MENU) < 0) return false;
    if (message.wParam == 'Z') activate(GetKeyState(VK_SHIFT) < 0 ? Redo : Undo);
    else if (message.wParam == 'Y') activate(Redo);
    else return false;
    return true;
}

inline void paintCanvasImage(Graphics &graphics, POINT offset = {}) {
    RECT r = state.view, visible{};
    if (!IntersectRect(&visible, &r, &state.canvas)) return;
    OffsetRect(&r, offset.x, offset.y);
    OffsetRect(&visible, offset.x, offset.y);
    RECT clip = state.canvas;
    OffsetRect(&clip, offset.x, offset.y);
    const auto canvasState = graphics.Save();
    graphics.SetClip(Rect(int(clip.left), int(clip.top), clip.right - clip.left, clip.bottom - clip.top));
    int w = r.right - r.left, h = r.bottom - r.top;
    int visibleWidth = visible.right - visible.left, visibleHeight = visible.bottom - visible.top;
    const bool gesturePreview = state.dragging && updateGestureRaster();
    if (!state.preview) {
        // Cache only the visible area, even if the zoomed image is much larger than the window.
        state.preview = std::make_unique<Bitmap>(visibleWidth, visibleHeight, PixelFormat32bppARGB);
        Graphics scaled(state.preview.get());
        auto &image = gesturePreview ? *state.gestureRaster : *state.image;
        if (EqualRect(&r, &visible)) {
            capture_cards::drawScaledImage(scaled, image, {0, 0, w, h});
        } else {
            const float sx = float(imageWidth()) / w, sy = float(imageHeight()) / h;
            scaled.SetInterpolationMode(state.panning ? InterpolationModeBilinear : InterpolationModeHighQualityBicubic);
            scaled.SetPixelOffsetMode(PixelOffsetModeHalf);
            ImageAttributes edges;
            edges.SetWrapMode(WrapModeTileFlipXY);
            scaled.DrawImage(&image, RectF(0, 0, float(visibleWidth), float(visibleHeight)),
                             (visible.left - r.left) * sx, (visible.top - r.top) * sy,
                             visibleWidth * sx, visibleHeight * sy, UnitPixel, &edges);
        }
    }
    graphics.DrawImage(state.preview.get(), int(visible.left), int(visible.top), visibleWidth, visibleHeight);
    if ((state.dragging && !gesturePreview) || !state.annotations.empty()) {
        auto saved = graphics.Save();
        graphics.SetClip(Rect(int(visible.left), int(visible.top), visibleWidth, visibleHeight), CombineModeIntersect);
        graphics.TranslateTransform(float(r.left), float(r.top));
        graphics.ScaleTransform(float(w) / imageWidth(), float(h) / imageHeight());
        if (state.dragging && !gesturePreview) drawGesture(graphics);
        paintAnnotations(graphics, true);
        graphics.Restore(saved);
    }
    graphics.Restore(canvasState);
}

inline HBRUSH textBackdropBrush(HDC dc) {
    if (state.textBackdrop) return state.textBackdrop;
    RECT area{};
    GetClientRect(state.textInput, &area);
    HDC layer = CreateCompatibleDC(dc);
    if (!layer) return nullptr;
    HBITMAP backdropBitmap = CreateCompatibleBitmap(dc, area.right, area.bottom);
    auto previous = backdropBitmap ? SelectObject(layer, backdropBitmap) : nullptr;
    if (previous) {
        paintCanvasBackground(layer, area, {state.canvas.left - state.textBox.left - textBoxInset,
                                            state.canvas.top - state.textBox.top - textBoxVerticalInset});
        {
            Graphics graphics(layer);
            graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
            graphics.SetSmoothingMode(SmoothingModeAntiAlias);
            paintCanvasImage(graphics, {-state.textBox.left - textBoxInset,
                                        -state.textBox.top - textBoxVerticalInset});
        }
        SelectObject(layer, previous);
        state.textBackdrop = CreatePatternBrush(backdropBitmap);
    }
    if (backdropBitmap) DeleteObject(backdropBitmap);
    DeleteDC(layer);
    return state.textBackdrop;
}

inline void paintTextDragPreview(Graphics &graphics) {
    wchar_t text[1001]{};
    int length = GetWindowTextW(state.textInput, text, ARRAYSIZE(text));
    if (!length) return;
    auto firstLine = SendMessageW(state.textInput, EM_GETFIRSTVISIBLELINE, 0, 0);
    int offset = std::clamp(int(SendMessageW(state.textInput, EM_LINEINDEX, WPARAM(firstLine), 0)), 0, length);
    RECT area = state.textBox;
    InflateRect(&area, -textBoxInset, -textBoxVerticalInset);
    HDC dc = graphics.GetHDC();
    if (!dc) return;
    int saved = SaveDC(dc);
    if (saved) {
        if (state.textFont) SelectObject(dc, state.textFont);
        SetTextColor(dc, RGB(state.draftInk.GetR(), state.draftInk.GetG(), state.draftInk.GetB()));
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, text + offset, length - offset, &area,
                  DT_NOPREFIX | DT_EXPANDTABS | DT_WORDBREAK | DT_EDITCONTROL);
        RestoreDC(dc, saved);
    }
    graphics.ReleaseHDC(dc);
}

inline void paint(HDC dc, RECT client) {
    fill(dc, client, theme::background);
    paintCanvasBackground(dc, {client.left, state.canvas.top, client.right, client.bottom},
                          {state.canvas.left, state.canvas.top});
    if (state.logo)
        DrawIconEx(dc, 13, (toolbarHeight - 24) / 2, state.logo, 24, 24, 0, nullptr, DI_NORMAL);
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeHighQuality);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    Color primary, background, canvasBackground;
    primary.SetFromCOLORREF(theme::primary);
    background.SetFromCOLORREF(theme::background);
    canvasBackground.SetFromCOLORREF(theme::canvasBackground);
    Pen divider(Color(35, primary.GetR(), primary.GetG(), primary.GetB()));
    const Tool shownTool = state.panning || panModifierHeld() ? Pan : state.tool;
    for (auto group : toolGroups) {
        const RECT first = state.buttons[group.first], last = state.buttons[group.last];
        const RectF bounds(float(first.left - groupPadding), float(first.top - groupVerticalPadding),
                           float(last.right - first.left + 2 * groupPadding),
                           float(toolSize + 2 * groupVerticalPadding));
        SolidBrush rail(canvasBackground);
        ui_button::fillCapsule(graphics, rail, bounds.X, bounds.Y, bounds.Width, bounds.Height);
        for (int i = group.first; i < group.last; ++i) {
            float x = state.buttons[i].right + 0.5f;
            graphics.DrawLine(&divider, x, float(first.top + 8), x, float(first.bottom - 8));
        }
    }
    for (Tool tool : {Save, Done}) {
        const RECT r = state.buttons[tool];
        ui_button::paintButtonShadow(graphics, {float(r.left), float(r.top), float(r.right - r.left),
                                     float(r.bottom - r.top)}, primary);
    }
    for (int i = Screenshot; i < ToolCount; ++i) {
        auto tool = static_cast<Tool>(i);
        RECT r = state.buttons[i];
        bool active = (state.image && drawingTool(tool) && shownTool == tool) ||
                      (state.picker != Picker::None && tool == pickerTool(state.picker));
        bool usable = enabled(tool);
        const bool hovered = usable && state.hovered == i;
        const ui_button::State interaction{hovered, hovered && state.pressed == i, usable};
        if (tool == Save || tool == Done) {
            const bool done = tool == Done;
            ui_button::paintText(graphics, r, {done ? primary : background, done ? background : primary},
                                 interaction, done ? doneButtonText : saveButtonText, FontStyleRegular);
            continue;
        }
        ui_button::paint(graphics, ui_button::bounds(r), {active ? primary : Color(0, 0, 0, 0),
                                                        active ? background : primary}, interaction, [&](Color ink) {
            constexpr float glyphScale = 0.8f;
            const float glyphWidth = (tool == ColorPicker ? pickerIconWidth : 20) * glyphScale;
            graphics.TranslateTransform((r.left + r.right - glyphWidth) / 2,
                                         (r.top + r.bottom - 20 * glyphScale) / 2);
            graphics.ScaleTransform(glyphScale, glyphScale);
            icon(graphics, tool, ink);
        });
    }
    if (state.image && !IsRectEmpty(&state.view)) {
        paintCanvasImage(graphics);
        const auto zoom = state.zoomButton;
        ui_button::paintButtonShadow(graphics, ui_button::bounds(zoom), primary);
        ui_button::paintText(graphics, zoom, {canvasBackground, primary},
                             {state.zoomHot, state.zoomPressed}, zoomButtonText().c_str());
        const auto footerTextState = graphics.Save();
        graphics.SetPixelOffsetMode(PixelOffsetModeDefault);
        graphics.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        constexpr float footerFontSize = 13;
        const float footerTop = float(zoom.top), footerTextHeight = float(zoom.bottom - zoom.top);
        auto info = std::to_wstring(imageWidth()) + L" × " + std::to_wstring(imageHeight()) + L" px";
        label(graphics, info.c_str(), {float(zoom.right + footerInset), footerTop, 150, footerTextHeight},
              footerFontSize, primary);
        const float footerRight = float(state.canvas.right - footerInset);
        label(graphics, labels[shownTool], {footerRight - 130, footerTop, 130, footerTextHeight},
              footerFontSize, primary, StringAlignmentFar);
        graphics.Restore(footerTextState);
    } else {
        label(graphics, L"截取屏幕或导入图片开始编辑",
              {float(state.canvas.left), float(state.canvas.top), float(state.canvas.right - state.canvas.left),
               float(state.canvas.bottom - state.canvas.top)}, 17, primary, StringAlignmentCenter);
    }
    if (state.textInput) {
        const auto r = state.textBox;
        constexpr float handleRadius = 4.5f;
        constexpr float sideInset = 6;
        const float x = float(r.left) + sideInset, y = float(r.top) + 2;
        const float w = float(r.right - r.left) - 2 * sideInset, h = float(r.bottom - r.top) - 4;
        constexpr float diameter = 8;
        GraphicsPath frame;
        frame.AddArc(x, y, diameter, diameter, 180, 90);
        frame.AddArc(x + w - diameter, y, diameter, diameter, 270, 90);
        frame.AddArc(x + w - diameter, y + h - diameter, diameter, diameter, 0, 90);
        frame.AddArc(x, y + h - diameter, diameter, diameter, 90, 90);
        frame.CloseFigure();
        const auto saved = graphics.Save();
        graphics.SetSmoothingMode(SmoothingModeHighQuality);
        graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        const Color ink = state.draftInk;
        Pen accent(Color(210, ink.GetR(), ink.GetG(), ink.GetB()), 2.0f);
        graphics.DrawPath(&accent, &frame);
        SolidBrush handle(ink);
        Pen handleEdge(background, 1.5f);
        const float centerY = y + h / 2;
        for (float centerX : {x, x + w}) {
            const RectF dot(centerX - handleRadius, centerY - handleRadius, 2 * handleRadius, 2 * handleRadius);
            graphics.FillEllipse(&handle, dot);
            graphics.DrawEllipse(&handleEdge, dot);
        }
        graphics.Restore(saved);
        if (state.textDragPreview) paintTextDragPreview(graphics);
    }
    if (state.panelVisible) {
        auto r = state.panel;
        SolidBrush surface(canvasBackground);
        graphics.FillRectangle(&surface, ui_button::bounds(r));
        graphics.DrawLine(&divider, int(r.left), int(r.top), int(r.left), int(r.bottom));
        const auto close = ui_button::bounds(state.panelClose);
        ui_button::paint(graphics, close, {Color(0, 0, 0, 0), primary}, {state.panelCloseHot}, [&](Color ink) {
            Pen cross(ink, 1.8f);
            const float x = close.X + close.Width / 2, y = close.Y + close.Height / 2;
            graphics.DrawLine(&cross, x - 6, y - 6, x + 6, y + 6);
            graphics.DrawLine(&cross, x + 6, y - 6, x - 6, y + 6);
        });
        state.outputScroll.paint(graphics);
    }
}

inline int hitTool(POINT p) {
    for (int i = 0; i < ToolCount; ++i)
        if (PtInRect(&state.buttons[i], p)) return i;
    return -1;
}

inline void updateRoundedFrame(int w, int h, bool roundedWindow) {
    if (state.framedSize.cx == w && state.framedSize.cy == h && state.roundedFrame == roundedWindow)
        return;
    state.framedSize = {w, h};
    state.roundedFrame = roundedWindow;
    if (!roundedWindow) {
        SetWindowRgn(state.window, nullptr, TRUE);
        return;
    }
    int radius = std::min({capture_cards::cardRadius, w / 2, h / 2});
    HRGN region = CreateRectRgn(0, radius, w, h - radius);
    if (!region) return;
    for (int y = 0; y < radius; ++y) {
        int x = 0;
        while (x < radius && capture_cards::roundedCornerAlpha(x, y, w, h) < 255) ++x;
        for (int row : {y, h - 1 - y}) {
            HRGN strip = CreateRectRgn(x, row, w - x, row + 1);
            if (strip) {
                CombineRgn(region, region, strip, RGN_OR);
                DeleteObject(strip);
            }
        }
    }
    if (!SetWindowRgn(state.window, region, TRUE)) DeleteObject(region);
}

inline void paintWindowShadow(POINT position, int w, int h) {
    SIZE size{w + shadowSpread * 2, h + shadowSpread * 2};
    if (size.cx == state.shadowSize.cx && size.cy == state.shadowSize.cy) return;
    if (!image_bounds::pixelBytes(size.cx, size.cy)) return;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    void *storage = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP surface = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
    auto previous = dc && surface ? SelectObject(dc, surface) : nullptr;
    if (previous && storage) {
        constexpr int radius = capture_cards::cardRadius;
        constexpr int edge = shadowSpread + radius;
        auto shadowAlpha = [](float distance) {
            float amount = std::clamp(1.0f - distance / shadowSpread, 0.0f, 1.0f);
            return DWORD(std::lround(52 * amount * amount));
        };
        for (int y = 0; y < size.cy; ++y) {
            auto row = static_cast<DWORD *>(storage) + size_t(y) * size.cx;
            int dy = std::max(0, edge - std::min(y, int(size.cy) - 1 - y));
            std::fill(row + edge, row + size.cx - edge, shadowAlpha(float(dy - radius)) << 24);
            for (int x = 0; x < edge; ++x) {
                int dx = edge - x;
                DWORD alpha = shadowAlpha(std::hypot(float(dx), float(dy)) - radius);
                row[x] = row[size.cx - x - 1] = alpha << 24;
            }
        }
        // The main window owns the opaque pixels. This surface supplies the
        // same partially transparent corner pixels as the screenshot cards.
        for (int y = 0; y < radius; ++y) {
            for (int x = 0; x < radius; ++x) {
                DWORD coverage = capture_cards::roundedCornerAlpha(x, y, w, h);
                if (!coverage || coverage == 255) continue;
                constexpr COLORREF background = theme::background;
                const DWORD red = ((background & 255) * coverage + 127) / 255;
                const DWORD green = (((background >> 8) & 255) * coverage + 127) / 255;
                const DWORD blue = (((background >> 16) & 255) * coverage + 127) / 255;
                for (int cornerY : {y, h - 1 - y}) {
                    auto row = static_cast<DWORD *>(storage) + size_t(cornerY + shadowSpread - shadowDrop) * size.cx;
                    for (int cornerX : {x, w - 1 - x}) {
                        auto &pixel = row[cornerX + shadowSpread];
                        DWORD alpha = coverage + ((pixel >> 24) * (255 - coverage) + 127) / 255;
                        pixel = (alpha << 24) | (red << 16) | (green << 8) | blue;
                    }
                }
            }
        }
        POINT source{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (UpdateLayeredWindow(state.shadow, nullptr, &position, &size, dc, &source, 0, &blend, ULW_ALPHA))
            state.shadowSize = size;
        SelectObject(dc, previous);
    }
    if (surface) DeleteObject(surface);
    if (dc) DeleteDC(dc);
}

inline void syncWindowFrame() {
    if (state.syncingFrame) return;
    state.syncingFrame = true;
    RECT bounds{};
    GetWindowRect(state.window, &bounds);
    int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
    bool visible = IsWindowVisible(state.window) && !IsIconic(state.window);
    bool roundedWindow = !IsZoomed(state.window) && w > 0 && h > 0;
    if (visible) updateRoundedFrame(w, h, roundedWindow && state.shadow);
    if (state.shadow) {
        if (visible && roundedWindow) {
            POINT origin{bounds.left - shadowSpread, bounds.top - shadowSpread + shadowDrop};
            paintWindowShadow(origin, w, h);
            if (state.shadowSize.cx == w + 2 * shadowSpread && state.shadowSize.cy == h + 2 * shadowSpread)
                SetWindowPos(state.shadow, state.window, origin.x, origin.y, 0, 0,
                             SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            else
                ShowWindow(state.shadow, SW_HIDE);
        } else {
            ShowWindow(state.shadow, SW_HIDE);
        }
    }
    state.syncingFrame = false;
}

inline bool isResizeEdge(WPARAM edge) {
    return edge >= HTLEFT && edge <= HTBOTTOMRIGHT;
}

inline LPCWSTR resizeCursor(WPARAM edge) {
    if (edge == HTLEFT || edge == HTRIGHT) return IDC_SIZEWE;
    if (edge == HTTOP || edge == HTBOTTOM) return IDC_SIZENS;
    return edge == HTTOPLEFT || edge == HTBOTTOMRIGHT ? IDC_SIZENWSE : IDC_SIZENESW;
}

inline void resizeWindow(HWND wnd, POINT cursor) {
    RECT bounds = state.resizeBounds;
    LONG dx = cursor.x - state.resizeStart.x, dy = cursor.y - state.resizeStart.y;
    const auto edge = state.resizeEdge;
    if (edge == HTLEFT || edge == HTTOPLEFT || edge == HTBOTTOMLEFT)
        bounds.left = std::min(bounds.left + dx, bounds.right - minimumWindowWidth);
    if (edge == HTRIGHT || edge == HTTOPRIGHT || edge == HTBOTTOMRIGHT)
        bounds.right = std::max(bounds.right + dx, bounds.left + minimumWindowWidth);
    if (edge == HTTOP || edge == HTTOPLEFT || edge == HTTOPRIGHT)
        bounds.top = std::min(bounds.top + dy, bounds.bottom - minimumWindowHeight);
    if (edge == HTBOTTOM || edge == HTBOTTOMLEFT || edge == HTBOTTOMRIGHT)
        bounds.bottom = std::max(bounds.bottom + dy, bounds.top + minimumWindowHeight);
    SetWindowPos(wnd, nullptr, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

inline LRESULT windowHitTest(HWND wnd, POINT screen) {
    if (!IsZoomed(wnd)) {
        RECT bounds{};
        GetWindowRect(wnd, &bounds);
        constexpr int edge = 6;
        bool left = screen.x < bounds.left + edge, right = screen.x >= bounds.right - edge;
        bool top = screen.y < bounds.top + edge, bottom = screen.y >= bounds.bottom - edge;
        if (top) return left ? HTTOPLEFT : (right ? HTTOPRIGHT : HTTOP);
        if (bottom) return left ? HTBOTTOMLEFT : (right ? HTBOTTOMRIGHT : HTBOTTOM);
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
    }
    ScreenToClient(wnd, &screen);
    if (screen.y >= 0 && screen.y < state.toolbarBottom && hitTool(screen) < 0) return HTCAPTION;
    return HTCLIENT;
}

inline LRESULT CALLBACK procedure(HWND wnd, UINT message, WPARAM key, LPARAM value) {
    POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
    if (handlePanModifier(message, key)) return 0;
    if ((message == WM_MOUSEMOVE || message == WM_LBUTTONUP) && state.dragging && panModifierHeld()) {
        state.dragging = false;
        clearGestureRaster();
        InvalidateRect(wnd, &state.canvas, FALSE);
        if (canPan()) beginCanvasPan(state.lastPanPoint);
        else {
            ReleaseCapture();
            return 0;
        }
    }
    switch (message) {
    case WM_ACTIVATE:
        if (LOWORD(key) == WA_INACTIVE && (state.panAltDown || state.rawAltKeys)) {
            state.panAltDown = false;
            state.rawAltKeys = 0;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        break;
    case WM_INPUT:
        if (GET_RAWINPUT_CODE_WPARAM(key) == RIM_INPUT && GetForegroundWindow() == wnd) {
            RAWINPUT input{};
            UINT size = sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(value), RID_INPUT, &input, &size,
                                sizeof(RAWINPUTHEADER)) != UINT(-1) && input.header.dwType == RIM_TYPEKEYBOARD)
                handleRawPanModifier(input.data.keyboard);
        }
        // Foreground raw input still requires the default window procedure for cleanup.
        break;
    case WM_NCPAINT: return 0;
    case WM_NCACTIVATE: return TRUE;
    case WM_NCCALCSIZE: return 0;
    case WM_NCHITTEST: return windowHitTest(wnd, p);
    case WM_NCLBUTTONDOWN:
        if (isResizeEdge(key)) {
            state.resizeEdge = key;
            state.resizeStart = p;
            GetWindowRect(wnd, &state.resizeBounds);
            SetCapture(wnd);
            return 0;
        }
        break;
    case WM_GETMINMAXINFO: {
        auto &limits = *reinterpret_cast<MINMAXINFO *>(value);
        limits.ptMinTrackSize = {minimumWindowWidth, minimumWindowHeight};
        MONITORINFO info{sizeof(info)};
        if (GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &info)) {
            limits.ptMaxPosition = {info.rcWork.left - info.rcMonitor.left, info.rcWork.top - info.rcMonitor.top};
            limits.ptMaxSize = {info.rcWork.right - info.rcWork.left, info.rcWork.bottom - info.rcWork.top};
        }
        return 0;
    }
    case WM_WINDOWPOSCHANGED: {
        LRESULT result = DefWindowProcW(wnd, message, key, value);
        if (wnd == state.window) {
            auto change = reinterpret_cast<const WINDOWPOS *>(value);
            constexpr UINT fixedBounds = SWP_NOMOVE | SWP_NOSIZE;
            if (state.picker != Picker::None && (!IsWindowVisible(wnd) || IsIconic(wnd) ||
                                                (change->flags & fixedBounds) != fixedBounds))
                closePicker(false);
            syncWindowFrame();
        }
        return result;
    }
    case WM_SIZE:
        if (state.window == wnd && key != SIZE_MINIMIZED) layout();
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC display = BeginPaint(wnd, &ps);
        RECT client{};
        GetClientRect(wnd, &client);
        HDC buffer = CreateCompatibleDC(display);
        HBITMAP surface = CreateCompatibleBitmap(display, client.right, client.bottom);
        auto previous = buffer && surface ? SelectObject(buffer, surface) : nullptr;
        paint(previous ? buffer : display, client);
        if (previous) {
            RECT r = ps.rcPaint;
            BitBlt(display, r.left, r.top, r.right - r.left, r.bottom - r.top, buffer, r.left, r.top, SRCCOPY);
            SelectObject(buffer, previous);
        }
        if (surface) DeleteObject(surface);
        if (buffer) DeleteDC(buffer);
        EndPaint(wnd, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        const auto &item = *reinterpret_cast<const DRAWITEMSTRUCT *>(value);
        if (item.hwndItem == state.outputCopy) {
            translation_panel::drawCopyButton(item);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        if (state.outputCopy && reinterpret_cast<HWND>(value) == state.outputCopy &&
            HIWORD(key) == BN_CLICKED && IsWindowEnabled(state.outputCopy)) {
            translation_panel::copyBody(state.output);
            return 0;
        }
        if (HIWORD(key) == EN_CHANGE && state.textInput && reinterpret_cast<HWND>(value) == state.textInput)
            layoutTextInput();
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(key);
        if (state.textInput && reinterpret_cast<HWND>(value) == state.textInput) {
            if (auto backdrop = textBackdropBrush(dc)) {
                auto ink = state.draftInk;
                SetTextColor(dc, RGB(ink.GetR(), ink.GetG(), ink.GetB()));
                SetBkMode(dc, TRANSPARENT);
                SetBrushOrgEx(dc, 0, 0, nullptr);
                return reinterpret_cast<LRESULT>(backdrop);
            }
        }
        SetTextColor(dc, theme::body);
        SetBkColor(dc, theme::surface);
        SetDCBrushColor(dc, theme::surface);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_SETCURSOR: {
        if (state.resizeEdge || isResizeEdge(LOWORD(value))) {
            SetCursor(LoadCursorW(nullptr, resizeCursor(state.resizeEdge ? state.resizeEdge : LOWORD(value))));
            return TRUE;
        }
        if (LOWORD(value) != HTCLIENT) break;
        POINT cursor{};
        GetCursorPos(&cursor);
        ScreenToClient(wnd, &cursor);
        int i = hitTool(cursor);
        LPCWSTR style = IDC_ARROW;
        if (state.panning)
            style = IDC_SIZEALL;
        else if ((i >= 0 && enabled(static_cast<Tool>(i))) || (state.panelVisible && PtInRect(&state.panelClose, cursor)) ||
            (canZoom() && PtInRect(&state.zoomButton, cursor)))
            style = IDC_HAND;
        else if ((state.tool == Pan || panModifierHeld()) && canPan() && PtInRect(&state.canvas, cursor))
            style = IDC_SIZEALL;
        else if (state.draggingText ||
                 (state.textInput && reinterpret_cast<HWND>(key) == wnd && PtInRect(&state.textBox, cursor)) ||
                 (!state.textInput && textAnnotationAt(cursor) != noTextAnnotation))
            style = IDC_SIZEALL;
        else if (hitsCanvasImage(cursor))
            style = state.tool == Text ? IDC_IBEAM : IDC_CROSS;
        SetCursor(LoadCursorW(nullptr, style));
        return TRUE;
    }
    case WM_MOUSEWHEEL: {
        const LPARAM screenCoordinates = value;
        ScreenToClient(wnd, &p);
        if (state.panelVisible && PtInRect(&state.panel, p))
            return SendMessageW(state.output, WM_MOUSEWHEEL, key, screenCoordinates);
        if (!canZoom() || !PtInRect(&state.canvas, p)) break;
        state.zoomWheelDelta += GET_WHEEL_DELTA_WPARAM(key);
        const int steps = state.zoomWheelDelta / WHEEL_DELTA;
        state.zoomWheelDelta %= WHEEL_DELTA;
        if (steps) {
            const double scale = std::clamp(state.viewScale * std::pow(1.2, steps), 0.01, 4.0);
            if (scale != state.viewScale) setZoom(scale, &p);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (state.panning) {
            moveCanvasPan(p);
            return 0;
        }
        if (state.outputScroll.drag(p.y)) return 0;
        if (state.draggingText) {
            if (!state.textDragMoved &&
                std::max(std::abs(p.x - state.textPress.x), std::abs(p.y - state.textPress.y)) < 3) return 0;
            state.textDragMoved = true;
            state.textAnchor = imagePoint({p.x - state.textDragOffset.x, p.y - state.textDragOffset.y});
            if (state.movingText != noTextAnnotation) InvalidateRect(wnd, &state.view, FALSE);
            else if (state.textInput) {
                if (!state.textDragPreview) {
                    state.textDragPreview = true;
                    ShowWindow(state.textInput, SW_HIDE);
                    InvalidateRect(wnd, &state.textBox, FALSE);
                }
                placeTextBox(state.textBox.right - state.textBox.left, state.textBox.bottom - state.textBox.top);
            }
        } else if (state.resizeEdge) {
            POINT cursor{};
            if (GetCursorPos(&cursor)) resizeWindow(wnd, cursor);
            return 0;
        } else if (state.dragging) {
            state.lastPanPoint = p;
            POINT next = imagePoint(p);
            if (state.tool == Mosaic) addMosaic(state.current, next);
            if (state.tool == Freehand) extendBrush(next);
            state.current = next;
            InvalidateRect(wnd, &state.view, FALSE);
        } else {
            const bool zoomHot = canZoom() && PtInRect(&state.zoomButton, p);
            const bool closeHot = state.panelVisible && PtInRect(&state.panelClose, p);
            int i = hitTool(p);
            if (state.zoomHot != zoomHot || state.panelCloseHot != closeHot || i != state.hovered) {
                TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, wnd};
                TrackMouseEvent(&event);
            }
            if (state.panelCloseHot != closeHot) {
                state.panelCloseHot = closeHot;
                InvalidateRect(wnd, &state.panelClose, FALSE);
            }
            if (state.zoomHot != zoomHot) {
                state.zoomHot = zoomHot;
                InvalidateRect(wnd, &state.zoomButton, FALSE);
            }
            if (i != state.hovered) {
                state.hovered = i;
                RECT top{};
                GetClientRect(wnd, &top);
                top.bottom = state.toolbarBottom;
                InvalidateRect(wnd, &top, FALSE);
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        if (state.panelCloseHot) {
            state.panelCloseHot = false;
            InvalidateRect(wnd, &state.panelClose, FALSE);
        }
        if (state.zoomHot) {
            state.zoomHot = false;
            InvalidateRect(wnd, &state.zoomButton, FALSE);
        }
        if (state.hovered >= 0) {
            state.hovered = -1;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (state.panelVisible && state.outputScroll.press(wnd, p)) return 0;
        if (canZoom() && PtInRect(&state.zoomButton, p)) {
            state.zoomPressed = true;
            SetCapture(wnd);
            InvalidateRect(wnd, &state.zoomButton, FALSE);
            return 0;
        }
        if ((state.tool == Pan || panModifierHeld()) && PtInRect(&state.canvas, p)) {
            if (canPan()) beginCanvasPan(p);
            return 0;
        }
        if (state.textInput && PtInRect(&state.textBox, p)) {
            beginTextDrag(p, state.textAnchor);
            return 0;
        }
        SetFocus(wnd);
        int i = hitTool(p);
        if (state.textInput && i < 0) {
            finishTextInput(true);
            if (state.panelVisible && PtInRect(&state.panelClose, p)) hidePanel();
            if (textAnnotationAt(p) == noTextAnnotation) return 0;
        }
        if (i >= 0) {
            if (enabled(static_cast<Tool>(i))) {
                state.pressed = i;
                SetCapture(wnd);
                InvalidateRect(wnd, &state.buttons[i], FALSE);
            }
        }
        else if (state.panelVisible && PtInRect(&state.panelClose, p)) hidePanel();
        else if (state.image && hitsCanvasImage(p)) {
            POINT image = imagePoint(p);
            if (state.tool == Text) {
                state.movingText = textAnnotationAt(p);
                if (state.movingText == noTextAnnotation) insertText(image);
                else beginTextDrag(p, state.annotations[state.movingText].position);
            }
            else {
                state.anchor = state.current = image;
                state.lastPanPoint = p;
                state.cells.clear();
                state.cellIds.clear();
                state.brushPath.clear();
                state.dragging = true;
                SetCapture(wnd);
                if (state.tool == Mosaic) addMosaic(image, image);
                if (state.tool == Freehand) extendBrush(image);
                InvalidateRect(wnd, &state.view, FALSE);
            }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (state.panning) {
            moveCanvasPan(p);
            endCanvasPan();
            ReleaseCapture();
            restoreTextControlAfterDrag();
            if (state.textInput) SetFocus(state.textInput);
            return 0;
        }
        if (state.outputScroll.grabOffset >= 0) {
            ReleaseCapture();
            return 0;
        }
        if (state.zoomPressed) {
            state.zoomPressed = false;
            ReleaseCapture();
            if (PtInRect(&state.zoomButton, p)) {
                state.zoomWheelDelta = 0;
                setZoom(1.0);
            } else {
                InvalidateRect(wnd, &state.zoomButton, FALSE);
            }
            return 0;
        }
        if (state.draggingText) {
            size_t reopen = noTextAnnotation;
            if (state.movingText != noTextAnnotation) {
                auto index = state.movingText;
                auto &text = state.annotations[index];
                if (!state.textDragMoved) reopen = index;
                else if ((text.position.x != state.textAnchor.x || text.position.y != state.textAnchor.y) &&
                    recordEdit({}, index)) text.position = state.textAnchor;
                state.movingText = noTextAnnotation;
                invalidateEdit();
            }
            state.draggingText = false;
            ReleaseCapture();
            restoreTextControlAfterDrag();
            if (reopen != noTextAnnotation) insertText(state.annotations[reopen].position, reopen);
            else if (state.textInput) {
                SetFocus(state.textInput);
                if (!state.textDragMoved) {
                    MapWindowPoints(wnd, state.textInput, &p, 1);
                    RECT input{};
                    GetClientRect(state.textInput, &input);
                    if (PtInRect(&input, p)) {
                        const int caret = LOWORD(SendMessageW(state.textInput, EM_CHARFROMPOS, 0,
                                                              MAKELPARAM(p.x, p.y)));
                        SendMessageW(state.textInput, EM_SETSEL, caret, caret);
                    }
                }
            }
            return 0;
        }
        if (state.resizeEdge) {
            state.resizeEdge = 0;
            ReleaseCapture();
            return 0;
        }
        if (state.pressed >= 0) {
            int pressed = state.pressed;
            state.pressed = -1;
            ReleaseCapture();
            InvalidateRect(wnd, &state.buttons[pressed], FALSE);
            if (pressed == hitTool(p)) activate(static_cast<Tool>(pressed));
            return 0;
        }
        if (state.dragging) {
            POINT end = imagePoint(p);
            if (state.tool == Mosaic) addMosaic(state.current, end);
            if (state.tool == Freehand) extendBrush(end);
            state.current = end;
            const bool recorded = recordEdit(gestureBounds());
            if (recorded && updateGestureRaster()) {
                state.image.swap(state.gestureRaster);
            } else if (recorded) {
                Graphics graphics(state.image.get());
                drawGesture(graphics);
            }
            clearGestureRaster();
            state.dragging = false;
            ReleaseCapture();
            invalidateEdit();
        }
        return 0;
    case WM_CAPTURECHANGED:
        endCanvasPan();
        state.outputScroll.grabOffset = -1;
        if (state.zoomPressed) {
            state.zoomPressed = false;
            InvalidateRect(wnd, &state.zoomButton, FALSE);
        }
        if (state.movingText != noTextAnnotation) {
            state.movingText = noTextAnnotation;
            InvalidateRect(wnd, &state.view, FALSE);
        }
        state.draggingText = false;
        restoreTextControlAfterDrag();
        state.resizeEdge = 0;
        if (state.pressed >= 0) {
            InvalidateRect(wnd, &state.buttons[state.pressed], FALSE);
            state.pressed = -1;
        }
        if (state.dragging) {
            state.dragging = false;
            clearGestureRaster();
            InvalidateRect(wnd, &state.view, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (key == VK_ESCAPE && state.panning) ReleaseCapture();
        else if (key == VK_ESCAPE && state.textInput) finishTextInput(false);
        else if (key == VK_ESCAPE && state.resizeEdge) {
            RECT r = state.resizeBounds;
            SetWindowPos(wnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            ReleaseCapture();
        } else if (key == VK_ESCAPE && (state.dragging || state.draggingText || state.pressed >= 0)) ReleaseCapture();
        else if (key == VK_ESCAPE && state.panelVisible) hidePanel();
        else if (key == 'S' && GetKeyState(VK_CONTROL) < 0) activate(Save);
        else if (key == 'O' && GetKeyState(VK_CONTROL) < 0) activate(Import);
        return 0;
    case finishedText: {
        if (!state.worker.joinable()) return 0;
        state.worker.join();
        bool accepted = WaitForSingleObject(state.cancel.h, 0) == WAIT_TIMEOUT;
        state.cancel.close();
        std::wstring result;
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            result.swap(state.outputText);
        }
        if (state.panelVisible && accepted) {
            if (state.outputIsTranslation) translation_panel::removeTranslationHeading(result);
            std::wstring lines;
            for (size_t i = 0; i < result.size(); ++i) {
                if (result[i] == L'\n' && (i == 0 || result[i - 1] != L'\r')) lines += L'\r';
                lines += result[i];
            }
            SetWindowTextW(state.output, lines.empty() ? L"无法获取识别结果。" : lines.c_str());
            EnableWindow(state.outputCopy, !lines.empty());
        }
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    }
    case WM_CLOSE:
        if (allowReplace()) {
            state.hooks.newDocument();
            replace({});
            ShowWindow(wnd, SW_HIDE);
        }
        return 0;
    }
    return DefWindowProcW(wnd, message, key, value);
}

inline bool create(HINSTANCE app, Hooks hooks) {
    state.hooks = hooks;
    InitCommonControls();
    WNDCLASSW wc{};
    wc.style = CS_DBLCLKS;
    wc.hInstance = app;
    wc.lpszClassName = L"ScreenImageWorkbench";
    wc.lpfnWndProc = procedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(app, MAKEINTRESOURCEW(100));
    if (!RegisterClassW(&wc)) return false;
    constexpr DWORD style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_CLIPCHILDREN;
    POINT cursor{};
    GetCursorPos(&cursor);
    MONITORINFO monitor{sizeof(monitor)};
    RECT area{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor))
        area = monitor.rcWork;
    constexpr int w = minimumWindowWidth;
    int h = std::min(700L, area.bottom - area.top);
    state.window = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"SCREEN · 图片工作台", style,
                                   area.left + std::max(0L, area.right - area.left - w) / 2,
                                   area.top + (area.bottom - area.top - h) / 2,
                                   w, h, nullptr, nullptr, app, nullptr);
    if (!state.window) return false;
    state.rawKeyboardRegistered = setRawKeyboardTarget(state.window);
    const DWMNCRENDERINGPOLICY noSystemFrame = DWMNCRP_DISABLED;
    DwmSetWindowAttribute(state.window, DWMWA_NCRENDERING_POLICY, &noSystemFrame, sizeof(noSystemFrame));
    state.shadow = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                                  L"STATIC", nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, app, nullptr);
    state.outputFont = translation_panel::createBodyFont();
    state.output = translation_panel::createBody(state.window, app, state.outputFont);
    state.outputCopy = translation_panel::createCopyButton(state.window, app);
    ShowWindow(state.outputCopy, SW_HIDE);
    if (!state.output || !state.outputCopy || !state.outputScroll.attach(state.output, state.outputFont, &state.panel)) return false;
    WNDCLASSW pickerClass{};
    pickerClass.hInstance = app;
    pickerClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    pickerClass.lpszClassName = L"ScreenWorkbenchPicker";
    pickerClass.lpfnWndProc = pickerProc;
    if (!RegisterClassW(&pickerClass)) return false;
    state.pickerWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, pickerClass.lpszClassName,
                                          L"SCREEN 选项", WS_POPUP, 0, 0, 0, 0,
                                          state.window, nullptr, app, nullptr);
    if (!state.pickerWindow) return false;
    state.logo = static_cast<HICON>(LoadImageW(app, MAKEINTRESOURCEW(100), IMAGE_ICON, 24, 24, LR_SHARED));
    state.tooltip = CreateWindowExW(WS_EX_TOOLWINDOW, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP,
                                    0, 0, 0, 0, state.window, nullptr, app, nullptr);
    layout();
    if (state.tooltip) {
        for (UINT_PTR i = 0; i < ToolCount; ++i) {
            TOOLINFOW tip{sizeof(tip)};
            tip.uFlags = TTF_SUBCLASS;
            tip.hwnd = state.window;
            tip.uId = i + 1;
            tip.rect = state.buttons[i];
            tip.lpszText = const_cast<wchar_t *>(labels[i]);
            SendMessageW(state.tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tip));
        }
    }
    return true;
}

inline void shutdown() {
    if (state.rawKeyboardRegistered) {
        setRawKeyboardTarget(nullptr);
        state.rawKeyboardRegistered = false;
    }
    state.rawAltKeys = 0;
    finishTextInput(false);
    state.annotations.clear();
    state.undo.clear();
    state.redo.clear();
    closePicker(false);
    if (state.cancel.h) SetEvent(state.cancel.h);
    if (state.worker.joinable()) state.worker.join();
    state.cancel.close();
    clearGestureRaster();
    state.image.reset();
    state.originalImage.reset();
    state.preview.reset();
    if (state.window) DestroyWindow(state.window);
    if (state.outputFont) DeleteObject(state.outputFont);
    state.outputFont = nullptr;
    if (state.shadow) DestroyWindow(state.shadow);
    state.window = nullptr;
    state.shadow = nullptr;
    state.pickerWindow = nullptr;
}
}
