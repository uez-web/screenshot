#pragma once
#include "ui_button.h"
#include "floating_card.h"
#include "crop_selection.h"
#include <string_view>

namespace image_editor {
using namespace Gdiplus;

enum Tool { Screenshot, Import, Crop, Extract, Translate, Pan, Freehand, Highlighter, Outline, Solid, Circle,
            Line, Arrow, Mosaic, Text, ColorPicker, Undo, Redo, Clear, Save, Done,
            CropFree, CropSquare, CropRectangle, CropRotate, CropCancel, CropApply, CropReset,
            MinimizeWindow, MaximizeWindow, CloseWindow, SystemSettingsButton, ShortcutSettingsButton,
            HistoryButton, ToolCount };
constexpr const wchar_t *labels[] = {L"Capture", L"Import image", L"Crop image", L"Extract text", L"Translate text",
    L"Pan canvas", L"Freehand", L"Highlighter", L"Outline rectangle", L"Filled rectangle", L"Outline ellipse", L"Line", L"Arrow", L"Mosaic", L"Insert text", L"Color",
    L"Undo (Ctrl+Z)", L"Redo (Ctrl+Y)", L"Clear all edits", L"Save", L"Done",
    L"Freeform", L"Square", L"Rectangle (4:3)", L"Rotate 90° clockwise", L"Cancel", L"Crop", L"Revert to Original",
    L"Minimize", L"Maximize / Restore", L"Close", L"System Settings", L"Keyboard Shortcuts", L"Capture History"};
struct ToolGroup { Tool first, last; };
constexpr ToolGroup toolGroups[] = {{Screenshot, Crop}, {Extract, Translate},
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
constexpr const wchar_t *translationChoices[] = {L"English → Chinese", L"Chinese → English"};
constexpr int translationRowHeight = 34;
inline SIZE translationSize() {
    const int rowWidth = std::max(ui_button::textButtonWidth(app_language::tr(translationChoices[0]), FontStyleBold),
                                         ui_button::textButtonWidth(app_language::tr(translationChoices[1]), FontStyleBold));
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
constexpr int footerInset = 12;
constexpr int zoomButtonHeight = ui_button::textButtonHeight;
constexpr float imageSizeFontSize = 12;
constexpr int footerSegmentGap = 4;
constexpr int settingsCardPadding = 12;
constexpr float panelTitleFontSize = 12;
constexpr UINT_PTR settingsSlideTimer = 38;
constexpr ULONGLONG settingsSlideMs = 200;
constexpr wchar_t saveButtonText[] = L"Save";
constexpr wchar_t doneButtonText[] = L"Done";
constexpr int tile = 14;

struct Hooks {
    void (*capture)();
    void (*newDocument)();
    bool (*done)(HGLOBAL);
};
enum SettingsSection { SystemSettings, ShortcutSettings, ScreenshotHistory, SettingsSectionCount };
struct MosaicCell { Rect bounds; Color color; };
struct ShapeAnnotation {
    Tool tool = ToolCount;
    Rect bounds;
    Color ink;
    float thickness{};
};
constexpr size_t noShape = size_t(-1);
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
    size_t shapeIndex{noShape};
    ShapeAnnotation shape;
    std::unique_ptr<Bitmap> image, original;
    std::vector<TextAnnotation> annotations;
    std::vector<ShapeAnnotation> shapes;
    bool clearsCanvas{}, geometry{}, rasterEdited{};
    uint64_t before{}, after{};

    size_t pixelBytes() const {
        const auto bytes = [](const std::unique_ptr<Bitmap> &surface) {
            return surface ? size_t(surface->GetWidth()) * surface->GetHeight() * sizeof(DWORD) : 0;
        };
        return bytes(image) + bytes(original) + pixels.size() * sizeof(DWORD);
    }
};
struct CropSession {
    bool active{};
    POINT previousOffset{}, origin{};
    double previousZoom{};
    RECT bounds{}, dragStart{};
    int edges{}, turns{};
    CropRatio ratio{CropRatio::Free};
    std::unique_ptr<Bitmap> rotated;
};
struct Editor {
    Hooks hooks{};
    HWND window{}, output{}, outputCopy{}, tooltip{}, shadow{}, pickerWindow{};
    HWND settingsPanels[SettingsSectionCount]{};
    int settingsContentHeight[SettingsSectionCount]{};
    int settingsContentWidth[SettingsSectionCount]{};
    int activeSettings = -1;
    int visibleSettings = -1;
    RECT settingsCard{}, settingsPosition{};
    ULONGLONG settingsSlideStart{};
    int settingsSlideFrom{};
    HFONT outputFont{};
    translation_panel::TextScroll outputScroll;
    HICON logo{};
    HCURSOR highlightCursor{};
    SIZE framedSize{}, shadowSize{};
    RECT resizeBounds{};
    POINT resizeStart{};
    WPARAM resizeEdge{};
    bool syncingFrame{}, roundedFrame{};
    std::unique_ptr<Bitmap> image, originalImage, preview;
    CropSession crop;
    RECT cropSize{};
    bool rasterEdited{};
    std::array<RECT, ToolCount> buttons{};
    RECT canvas{}, view{}, panel{}, panelClose{}, zoomButton{}, imageSizeBounds{};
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
    std::vector<ShapeAnnotation> shapes;
    size_t movingShape{noShape};
    POINT shapeGrab{}, shapeDelta{};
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
inline Bitmap &viewImage() { return state.crop.rotated ? *state.crop.rotated : *state.image; }
inline SIZE viewImageSize() { return {LONG(viewImage().GetWidth()), LONG(viewImage().GetHeight())}; }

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

inline std::wstring imageSizeText() {
    return std::to_wstring(imageWidth()) + L" × " + std::to_wstring(imageHeight()) + L" px";
}

inline void icon(Graphics &g, Tool tool, Color color) {
    ui_button::IconPen p(color);
    SolidBrush brush(color);
    switch (tool) {
    case Screenshot: case Crop: {
        Point crop[] = {{5, 2}, {5, 15}, {18, 15}};
        Point frame[] = {{2, 5}, {15, 5}, {15, 18}};
        g.DrawLines(&p, crop, ARRAYSIZE(crop));
        g.DrawLines(&p, frame, ARRAYSIZE(frame));
        if (tool == Crop) g.DrawLine(&p, 8, 12, 12, 8);
        break;
    }
    case CropRotate: {
        g.DrawArc(&p, 3, 3, 14, 14, -45, 315);
        const Point head[] = {{6, 1}, {10, 3}, {6, 6}};
        g.DrawLines(&p, head, ARRAYSIZE(head));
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
        ui_button::drawRoundedIconRect(g, p, {2, 2, 16, 16}, 2.5f);
        g.DrawLine(&p, 6, 7, 14, 7);
        g.DrawLine(&p, 6, 10, 14, 10);
        g.DrawLine(&p, 6, 13, 11, 13);
        break;
    case Mosaic:
        ui_button::drawMosaicIcon(g, p, color);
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
    case Outline: ui_button::drawRoundedIconRect(g, p, {3, 4, 14, 12}, 2.25f); break;
    case Solid: ui_button::fillCapsule(g, brush, 3, 4, 14, 12, 2.25f); break;
    case Circle: g.DrawEllipse(&p, 3, 3, 14, 14); break;
    case Line: g.DrawLine(&p, 4, 16, 16, 4); break;
    case Arrow:
        g.DrawLine(&p, 4, 16, 16, 4);
        g.DrawLine(&p, 10, 4, 16, 4);
        g.DrawLine(&p, 16, 4, 16, 10);
        break;
    case Text: {
        GraphicsPath letter;
        letter.AddLine(2.5f, 17.f, 8.7f, 4.2f);
        letter.AddBezier(8.7f, 4.2f, 9.45f, 2.65f, 10.55f, 2.65f, 11.3f, 4.2f);
        letter.AddLine(11.3f, 4.2f, 17.5f, 17.f);
        g.DrawPath(&p, &letter);
        g.DrawLine(&p, 5.3f, 11.5f, 14.7f, 11.5f);
        break;
    }
    case ColorPicker: {
        SolidBrush swatch(annotationColor());
        g.FillEllipse(&swatch, 0, 2, 16, 16);
        Pen boundary(Color(170, 170, 170), 0.7f);
        g.DrawEllipse(&boundary, 0, 2, 16, 16);
        ui_button::drawChevronDown(g, color, pickerIconWidth - 3, 10);
        break;
    }
    case Highlighter: {
        ui_button::fillCapsule(g, brush, 0.5f, 4.5f, 19, 11, 4);
        ui_button::fillCapsule(g, brush, 3, 1, 14, 18, 4.5f);
        Color contrast;
        contrast.SetFromCOLORREF(color.GetR() > 128 ? theme::primary : theme::background);
        ui_button::IconPen letterPen(Color(color.GetA(), contrast.GetR(), contrast.GetG(), contrast.GetB()), 1.5f);
        const PointF letter[] = {{6, 14}, {10, 6}, {14, 14}};
        g.DrawLines(&letterPen, letter, ARRAYSIZE(letter));
        g.DrawLine(&letterPen, 7.6f, 11.f, 12.4f, 11.f);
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
            ui_button::drawRoundedIconRect(g, p, {4, 7, 9, 9}, 1.75f);
        } else {
            ui_button::drawRoundedIconRect(g, p, {4, 4, 12, 12}, 2.25f);
        }
        break;
    case ShortcutSettingsButton:
        ui_button::drawRoundedIconRect(g, p, {1, 4, 18, 12}, 2.5f);
        for (int x : {5, 8, 11, 14}) g.DrawLine(&p, x, 8, x, 9);
        g.DrawLine(&p, 5, 13, 14, 13);
        break;
    case HistoryButton:
        g.DrawArc(&p, 3, 2, 15, 16, 216, 308);
        g.DrawLine(&p, 2, 3, 2, 8);
        g.DrawLine(&p, 2, 8, 7, 8);
        g.DrawLine(&p, 10, 6, 10, 10);
        g.DrawLine(&p, 10, 10, 13, 12);
        break;
    case SystemSettingsButton: {
        constexpr int teeth = 8;
        constexpr float pitch = 6.2831853f / teeth;
        constexpr float offsets[] = {-0.38f, -0.23f, 0.23f, 0.38f};
        constexpr float radii[] = {6.9f, 9.2f, 9.2f, 6.9f};
        PointF outline[teeth * ARRAYSIZE(offsets)];
        for (int tooth = 0; tooth < teeth; ++tooth) {
            for (int edge = 0; edge < int(ARRAYSIZE(offsets)); ++edge) {
                const float angle = (tooth + offsets[edge]) * pitch;
                outline[tooth * ARRAYSIZE(offsets) + edge] =
                    PointF(10 + radii[edge] * std::cos(angle), 10 + radii[edge] * std::sin(angle));
            }
        }
        p.SetWidth(1.55f);
        g.DrawPolygon(&p, outline, ARRAYSIZE(outline));
        g.DrawEllipse(&p, 7, 7, 6, 6);
        break;
    }
    case CloseWindow:
        ui_button::drawCloseIcon(g, color, 10, 10, 1);
        break;
    default: break;
    }
}

template <typename Painter>
inline void paintSmoothGlyph(Graphics &graphics, RectF destination, int size, Painter paint) {
    constexpr int sampling = 3;
    Bitmap detail(size * sampling, size * sampling, PixelFormat32bppPARGB);
    const auto saved = graphics.Save();
    if (detail.GetLastStatus() == Ok) {
        {
            Graphics layer(&detail);
            layer.Clear(Color(0, 0, 0, 0));
            layer.SetSmoothingMode(SmoothingModeHighQuality);
            layer.SetPixelOffsetMode(PixelOffsetModeHalf);
            layer.ScaleTransform(sampling, sampling);
            paint(layer);
        }
        graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        ImageAttributes edge;
        edge.SetWrapMode(WrapModeTileFlipXY);
        graphics.DrawImage(&detail, destination, 0, 0, float(size * sampling), float(size * sampling),
                           UnitPixel, &edge);
    } else {
        graphics.TranslateTransform(destination.X, destination.Y);
        graphics.ScaleTransform(destination.Width / size, destination.Height / size);
        paint(graphics);
    }
    graphics.Restore(saved);
}

inline HCURSOR createHighlightCursor() {
    constexpr int size = 32, center = size / 2;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB};
    void *bits = nullptr;
    HBITMAP colorBitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    constexpr BYTE maskBits[size * size / 8]{};
    HBITMAP maskBitmap = CreateBitmap(size, size, 1, 1, maskBits);
    HCURSOR cursor = nullptr;
    if (colorBitmap && bits && maskBitmap) {
        {
            Bitmap surface(size, size, size * 4, PixelFormat32bppPARGB, static_cast<BYTE *>(bits));
            Graphics graphics(&surface);
            graphics.Clear(Color(0, 0, 0, 0));
            paintSmoothGlyph(graphics, {0, 0, size, size}, size, [=](Graphics &layer) {
                Color navy;
                navy.SetFromCOLORREF(theme::primary);
                ui_button::IconPen pen(navy, 1.4f);
                layer.DrawLine(&pen, center, center - 8, center, center + 8);
                layer.DrawLine(&pen, center - 3, center - 8, center + 3, center - 8);
                layer.DrawLine(&pen, center - 3, center + 8, center + 3, center + 8);
            });
        }
        ICONINFO data{FALSE, center, center, maskBitmap, colorBitmap};
        cursor = CreateIconIndirect(&data);
    }
    if (maskBitmap) DeleteObject(maskBitmap);
    if (colorBitmap) DeleteObject(colorBitmap);
    return cursor;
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
        const SIZE bitmapSize = viewImageSize();
        const int inset = state.crop.active ? 36 : 0;
        state.viewScale = state.zoom > 0 ? state.zoom :
            std::min({double(std::max(1, availableW - inset)) / bitmapSize.cx,
                      double(std::max(1, availableH - inset)) / bitmapSize.cy, 1.0});
        const int w = std::max(1, int(std::lround(bitmapSize.cx * state.viewScale)));
        const int h = std::max(1, int(std::lround(bitmapSize.cy * state.viewScale)));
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

inline void presentSettings();

inline void positionSettings(ULONGLONG now) {
    if (state.visibleSettings < 0) return;
    const bool exiting = state.visibleSettings != state.activeSettings;
    HWND pane = state.settingsPanels[state.visibleSettings];
    RECT position = state.settingsCard;
    const float t = state.settingsSlideStart ?
        std::min(1.0f, float(now - state.settingsSlideStart) / settingsSlideMs) : 1.0f;
    if (t >= 1) {
        KillTimer(state.window, settingsSlideTimer);
        state.settingsSlideStart = 0;
        if (exiting) {
            ShowWindow(pane, SW_HIDE);
            RECT repaint = state.settingsPosition;
            InflateRect(&repaint, shadowSpread, shadowSpread + shadowDrop);
            state.visibleSettings = -1;
            state.settingsPosition = {};
            InvalidateRect(state.window, &repaint, FALSE);
            if (state.activeSettings >= 0) presentSettings();
            return;
        }
    } else {
        const int target = exiting ? int(position.right - position.left) + footerInset : 0;
        const float remaining = 1.0f - t;
        const float progress = exiting ? t * t : 1.0f - remaining * remaining * remaining;
        const int shift = int(std::lround(state.settingsSlideFrom + (target - state.settingsSlideFrom) * progress));
        OffsetRect(&position, shift, 0);
    }
    if (EqualRect(&position, &state.settingsPosition)) return;
    const LONG w = position.right - position.left, h = position.bottom - position.top;
    if (w != state.settingsPosition.right - state.settingsPosition.left ||
        h != state.settingsPosition.bottom - state.settingsPosition.top) {
        // The parent paints the antialiased contour, leaving the child inside it.
        const int corner = 2 * capture_cards::cardRadius + 4;
        if (HRGN region = CreateRoundRectRgn(0, 0, w, h, corner, corner))
            if (!SetWindowRgn(pane, region, FALSE)) DeleteObject(region);
    }
    RECT repaint{};
    UnionRect(&repaint, &state.settingsPosition, &position);
    InflateRect(&repaint, shadowSpread, shadowSpread + shadowDrop);
    state.settingsPosition = position;
    SetWindowPos(pane, HWND_TOP, position.left, position.top, w, h, SWP_NOACTIVATE);
    InvalidateRect(state.window, &repaint, FALSE);
}

inline void layout(const POINT *zoomAnchor = nullptr) {
    RECT client{};
    GetClientRect(state.window, &client);
    const RECT oldCanvas = state.canvas;
    state.buttons.fill(RECT{});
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
    if (state.crop.active) {
        auto button = [&](Tool tool, int controlWidth, int gap) {
            state.buttons[tool] = {x, y, x + controlWidth, y + toolSize};
            x += controlWidth + gap;
        };
        button(Crop, buttonWidth, groupGap + groupPadding);
        for (Tool tool : {CropFree, CropSquare, CropRectangle})
            button(tool, ui_button::textButtonWidth(app_language::tr(labels[tool]), FontStyleRegular), 1);
        x += groupPadding + groupGap;
        button(CropRotate, buttonWidth, groupGap);
        state.cropSize = {x, y, x + 180, y + toolSize};
        const int cancelWidth = ui_button::textButtonWidth(app_language::tr(labels[CropCancel]), FontStyleRegular);
        const int applyWidth = ui_button::textButtonWidth(app_language::tr(labels[CropApply]), FontStyleRegular);
        x = windowControlsLeft - groupGap - cancelWidth - applyWidth - 6;
        button(CropCancel, cancelWidth, 6);
        button(CropApply, applyWidth, 0);
        const int resetWidth = ui_button::textButtonWidth(app_language::tr(labels[CropReset]), FontStyleRegular);
        const int right = client.right - footerInset;
        const int bottom = client.bottom - footerInset;
        state.buttons[CropReset] = {right - resetWidth, bottom - toolSize, right, bottom};
    } else {
        for (auto group : toolGroups) {
            reserveGroup((group.last - group.first + 1) * (buttonWidth + 1) + 2 * groupPadding);
            x += groupPadding;
            for (int i = group.first; i <= group.last; ++i) {
                state.buttons[i] = {x, y, x + buttonWidth, y + toolSize};
                x += buttonWidth + 1;
            }
            x += groupPadding + groupGap;
        }
        const int saveWidth = ui_button::textButtonWidth(app_language::tr(saveButtonText), FontStyleRegular);
        const int doneWidth = ui_button::textButtonWidth(app_language::tr(doneButtonText), FontStyleRegular);
        reserveGroup(saveWidth + doneWidth + 6);
        state.buttons[Save] = {x, y, x + saveWidth, y + toolSize};
        x += saveWidth + 6;
        state.buttons[Done] = {x, y, x + doneWidth, y + toolSize};
    }
    state.toolbarBottom = toolbarHeight + y - toolTop;
    x = windowControlsLeft;
    for (int i = MinimizeWindow; i <= CloseWindow; ++i) {
        state.buttons[i] = {x, toolTop, x + buttonWidth, toolTop + toolSize};
        x += buttonWidth + 2;
    }
    state.canvas = {0, state.toolbarBottom, client.right, client.bottom};
    const LONG floatingPanelBottom = client.bottom - footerInset - toolSize - 2 * groupVerticalPadding - footerInset;
    if (state.panelVisible) {
        const LONG panelRight = client.right - footerInset;
        const LONG panelTop = state.toolbarBottom + footerInset;
        state.panel = {panelRight - 308, panelTop, panelRight, floatingPanelBottom};
        const int right = panelRight - translation_panel::panelPadding;
        constexpr int size = translation_panel::headerButtonSize;
        state.panelClose = {right - size, panelTop + 7, right, panelTop + 7 + size};
        state.canvas.right = state.panel.left;
        const int left = state.panel.left + translation_panel::panelPadding;
        SetWindowPos(state.outputCopy, nullptr, left, panelTop + 7, size, size,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        const RECT body = translation_panel::bodyBounds(state.panel);
        SetWindowPos(state.output, nullptr, body.left, body.top, std::max(1L, body.right - body.left),
                     std::max(1L, body.bottom - body.top), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (state.visibleSettings >= 0) {
        const LONG right = client.right - footerInset;
        const LONG bottom = floatingPanelBottom;
        const LONG top = std::max(state.toolbarBottom + LONG(footerInset),
                                  bottom - state.settingsContentHeight[state.visibleSettings]);
        const LONG paneWidth = std::min<LONG>(state.settingsContentWidth[state.visibleSettings], right - footerInset);
        state.settingsCard = {right - paneWidth, std::min(top, bottom - 1),
                              right, bottom};
        positionSettings(GetTickCount64());
    }
    for (int i = 0; !state.crop.active && i < SettingsSectionCount; ++i) {
        const int right = client.right - footerInset - groupPadding - i * (preferredButtonWidth + footerSegmentGap);
        const int bottom = client.bottom - footerInset - groupVerticalPadding;
        state.buttons[SystemSettingsButton + i] = {right - preferredButtonWidth, bottom - toolSize, right, bottom};
    }
    layoutImageView(zoomAnchor, !EqualRect(&oldCanvas, &state.canvas));
    const int zoomWidth = ui_button::textButtonWidth(zoomButtonText().c_str(), FontStyleBold);
    const LONG zoomBottom = client.bottom - footerInset - groupVerticalPadding;
    const LONG zoomLeft = footerInset + groupPadding;
    state.zoomButton = {zoomLeft, zoomBottom - zoomButtonHeight, zoomLeft + zoomWidth, zoomBottom};
    const LONG sizeLeft = state.zoomButton.right + footerSegmentGap;
    const int sizeWidth = state.image && !state.crop.active ?
        ui_button::textButtonWidth(imageSizeText().c_str(), FontStyleRegular, imageSizeFontSize) : 0;
    state.imageSizeBounds = {sizeLeft, state.zoomButton.top, sizeLeft + sizeWidth, zoomBottom};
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
    return state.image && !state.dragging && !state.draggingText && state.movingShape == noShape &&
           !state.resizeEdge && !state.panning &&
           !state.crop.edges;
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

inline bool shapeTool(Tool tool) {
    return tool == Outline || tool == Solid || tool == Circle;
}

inline float annotationThickness() {
    return std::clamp(float(std::min(imageWidth(), imageHeight())) / 240, 2.0f, 6.0f) + 3.0f;
}

inline ShapeAnnotation currentShape() {
    const POINT a = state.anchor, b = state.current;
    Rect bounds(std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x), std::abs(a.y - b.y));
    if (state.tool == Circle) {
        const int diameter = std::min(bounds.Width, bounds.Height);
        bounds = {a.x - (b.x < a.x ? diameter : 0), a.y - (b.y < a.y ? diameter : 0), diameter, diameter};
    }
    return {state.tool, bounds, annotationColor(), annotationThickness()};
}

inline void drawShape(Graphics &graphics, const ShapeAnnotation &shape) {
    const auto &box = shape.bounds;
    if (box.IsEmptyArea()) return;
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    if (shape.tool == Solid) {
        SolidBrush fill(shape.ink);
        const float radius = std::min(shape.thickness, float(std::min(box.Width, box.Height))) / 2;
        floating_card::fillRounded(graphics, fill, float(box.X), float(box.Y), float(box.Width), float(box.Height), radius);
        return;
    }
    ui_button::IconPen pen(shape.ink, shape.thickness);
    if (shape.tool == Circle) graphics.DrawEllipse(&pen, box);
    else graphics.DrawRectangle(&pen, box);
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
    const float thickness = annotationThickness();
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
    switch (state.tool) {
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

inline size_t shapeAt(POINT client) {
    if (!state.image || !shapeTool(state.tool) || !hitsCanvasImage(client)) return noShape;
    const POINT point = imagePoint(client);
    for (size_t i = state.shapes.size(); i > 0; --i) {
        const auto &shape = state.shapes[i - 1];
        const auto &box = shape.bounds;
        const float tolerance = std::max(shape.thickness / 2, 3.f / float(state.viewScale));
        RectF hit(float(box.X), float(box.Y), float(box.Width), float(box.Height));
        hit.Inflate(tolerance, tolerance);
        if (!hit.Contains(float(point.x), float(point.y))) continue;
        if (shape.tool == Circle &&
            std::hypot((point.x - box.X - box.Width / 2.f) / (hit.Width / 2),
                       (point.y - box.Y - box.Height / 2.f) / (hit.Height / 2)) > 1) continue;
        return i - 1;
    }
    return noShape;
}

inline void moveShape(POINT client) {
    const POINT point = imagePoint(client);
    const POINT delta{point.x - state.shapeGrab.x, point.y - state.shapeGrab.y};
    if (delta.x == state.shapeDelta.x && delta.y == state.shapeDelta.y) return;
    state.shapeDelta = delta;
    InvalidateRect(state.window, &state.canvas, FALSE);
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

inline void trimHistory() {
    constexpr size_t historyBudget = 128 * 1024 * 1024;
    while (state.historyBytes > historyBudget && state.undo.size() > 1) {
        state.historyBytes -= state.undo.front().pixelBytes();
        state.undo.pop_front();
    }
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
    trimHistory();
    state.revision = ++state.nextRevision;
    return true;
}

inline void addShape(ShapeAnnotation shape) {
    if (shape.bounds.IsEmptyArea()) return;
    EditPatch patch;
    patch.shapeIndex = state.shapes.size();
    try {
        state.shapes.push_back(shape);
    } catch (...) {
        return;
    }
    if (!saveEditPatch(std::move(patch))) state.shapes.pop_back();
}

inline void finishShapeMove() {
    if (!state.shapeDelta.x && !state.shapeDelta.y) return;
    EditPatch patch;
    patch.shapeIndex = state.movingShape;
    patch.shape = state.shapes[patch.shapeIndex];
    if (saveEditPatch(std::move(patch)))
        state.shapes[state.movingShape].bounds.Offset(state.shapeDelta.x, state.shapeDelta.y);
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
    if (!state.image || state.crop.active || state.dragging || state.draggingText || state.movingShape != noShape ||
        from.empty()) return;
    try {
        to.emplace_back();
    } catch (...) {
        return;
    }
    auto &patch = from.back();
    if (patch.geometry || patch.clearsCanvas) {
        const size_t before = patch.pixelBytes();
        if (patch.image) state.image.swap(patch.image);
        state.annotations.swap(patch.annotations);
        state.shapes.swap(patch.shapes);
        std::swap(state.rasterEdited, patch.rasterEdited);
        if (patch.geometry) {
            state.originalImage.swap(patch.original);
            state.zoom = 0;
            state.viewOffset = {};
            layout();
        }
        state.historyBytes = state.historyBytes - before + patch.pixelBytes();
    } else if (patch.shapeIndex != noShape) {
        if (patch.shape.tool == ToolCount) {
            patch.shape = state.shapes.back();
            state.shapes.pop_back();
        } else if (patch.shapeIndex == state.shapes.size()) {
            state.shapes.push_back(patch.shape);
            patch.shape = {};
        } else {
            std::swap(patch.shape, state.shapes[patch.shapeIndex]);
        }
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

constexpr int highlightThickness = 20;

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
    if (state.tool == Highlighter) {
        return {int(std::min(a.x, b.x)), int(a.y) - highlightThickness / 2 - 1,
                int(std::abs(a.x - b.x)), highlightThickness + 2};
    }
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

inline bool renderHighlight(Bitmap &target, const Rect &bounds) {
    const LONG left = std::min(state.anchor.x, state.current.x);
    const LONG right = std::max(state.anchor.x, state.current.x);
    Bitmap mask(bounds.Width, bounds.Height, PixelFormat32bppARGB);
    if (mask.GetLastStatus() != Ok) return false;
    {
        Graphics coverage(&mask);
        coverage.Clear(Color(0, 0, 0, 0));
        coverage.SetSmoothingMode(SmoothingModeHighQuality);
        coverage.SetPixelOffsetMode(PixelOffsetModeHalf);
        coverage.TranslateTransform(-float(bounds.X), -float(bounds.Y));
        if (left < right) {
            SolidBrush strokeFill(Color(255, 253, 252, 252));
            ui_button::fillCapsule(coverage, strokeFill, float(left), state.anchor.y - highlightThickness / 2.f,
                                   float(right - left), highlightThickness, 4);
        }
    }
    BitmapData source{}, destination{}, coverage{};
    const Rect maskBounds(0, 0, bounds.Width, bounds.Height);
    if (mask.LockBits(&maskBounds, ImageLockModeRead, PixelFormat32bppARGB, &coverage) != Ok) return false;
    if (state.image->LockBits(&bounds, ImageLockModeRead, PixelFormat32bppARGB, &source) != Ok) {
        mask.UnlockBits(&coverage);
        return false;
    }
    const bool writable = target.LockBits(&bounds, ImageLockModeWrite, PixelFormat32bppARGB, &destination) == Ok;
    if (writable) {
        const auto ink = annotationColor();
        const unsigned tint[] = {ink.GetB(), ink.GetG(), ink.GetR()}; // BGRA byte order.
        const bool white = ink.GetR() == 255 && ink.GetG() == 255 && ink.GetB() == 255;
        constexpr unsigned strength = 90;
        for (int y = 0; y < bounds.Height; ++y) {
            const auto *original = static_cast<const BYTE *>(source.Scan0) + ptrdiff_t(y) * source.Stride;
            const auto *maskPixel = static_cast<const BYTE *>(coverage.Scan0) + ptrdiff_t(y) * coverage.Stride;
            auto *result = static_cast<BYTE *>(destination.Scan0) + ptrdiff_t(y) * destination.Stride;
            for (int x = 0; x < bounds.Width; ++x, original += 4, maskPixel += 4, result += 4) {
                // Multiply the underlying pixel so dark lettering keeps its contrast.
                const int imageX = bounds.X + x;
                const unsigned opacity = imageX >= left && imageX < right ? (maskPixel[3] * strength + 127) / 255 : 0;
                for (int channel = 0; channel < 3; ++channel) {
                    const unsigned component = original[channel];
                    const unsigned base = white ? 255 : (component * tint[channel] + 127) / 255;
                    result[channel] = BYTE((component * (255 - opacity) + base * opacity + 127) / 255);
                }
                result[3] = original[3];
            }
        }
        target.UnlockBits(&destination);
    }
    state.image->UnlockBits(&source);
    mask.UnlockBits(&coverage);
    return writable;
}

inline bool updateGestureRaster() {
    const Rect imageArea(0, 0, imageWidth(), imageHeight());
    const size_t samples = state.brushPath.size() + state.cells.size();
    if (state.tool == Highlighter && state.anchor.x == state.current.x && !state.gestureRaster) return false;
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
    Rect bounds;
    Rect::Intersect(bounds, gestureBounds(), imageArea);
    if (state.tool == Highlighter) {
        Rect repaint = bounds.IsEmptyArea() ? state.gestureRasterBounds : bounds;
        if (!bounds.IsEmptyArea() && !state.gestureRasterBounds.IsEmptyArea())
            Rect::Union(repaint, bounds, state.gestureRasterBounds);
        if (!repaint.IsEmptyArea() && !renderHighlight(*state.gestureRaster, repaint)) return false;
    } else {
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
    }
    state.gestureRasterBounds = bounds;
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

inline ShapeAnnotation orientedShape(ShapeAnnotation shape, int turns) {
    LONG w = imageWidth(), h = imageHeight();
    while (turns-- > 0) {
        const auto &b = shape.bounds;
        shape.bounds = {h - b.GetBottom(), b.X, b.Height, b.Width};
        std::swap(w, h);
    }
    return shape;
}

inline void paintShapes(Graphics &graphics, bool preview = false) {
    for (size_t i = 0; i < state.shapes.size(); ++i) {
        auto shape = state.shapes[i];
        if (preview) {
            if (i == state.movingShape) shape.bounds.Offset(state.shapeDelta.x, state.shapeDelta.y);
            if (state.crop.turns) shape = orientedShape(shape, state.crop.turns);
        }
        drawShape(graphics, shape);
    }
    if (preview && state.dragging && shapeTool(state.tool)) drawShape(graphics, currentShape());
}

inline std::unique_ptr<Bitmap> flattenAnnotations(bool includeShapes = true) {
    auto result = cloneCanvasImage(*state.image);
    if (!result) return {};
    Graphics graphics(result.get());
    if (includeShapes) paintShapes(graphics);
    paintAnnotations(graphics);
    return result;
}

inline HGLOBAL bitmapToDib(Bitmap &image, bool whiteBackground = false) {
    int w = int(image.GetWidth()), h = int(image.GetHeight());
    DWORD bytes = image_bounds::pixelBytes(w, h);
    if (!bytes) return nullptr;
    HGLOBAL dib = GlobalAlloc(GHND, sizeof(BITMAPINFOHEADER) + size_t(bytes));
    if (!dib) return nullptr;
    auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
    Rect area(0, 0, w, h);
    BitmapData source{};
    if (!header || image.LockBits(&area, ImageLockModeRead, PixelFormat32bppARGB, &source) != Ok) {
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
    image.UnlockBits(&source);
    GlobalUnlock(dib);
    return dib;
}

inline HGLOBAL exportImage(bool whiteBackground = false) {
    if (!state.image) return nullptr;
    const bool layered = !state.annotations.empty() || !state.shapes.empty();
    auto flattened = layered ? flattenAnnotations() : nullptr;
    if (layered && !flattened) return nullptr;
    return bitmapToDib(flattened ? *flattened : *state.image, whiteBackground);
}

inline void finishTextInput(bool commit);

inline bool allowReplace() {
    finishTextInput(true);
    return !state.dirty || MessageBoxW(state.window, app_language::tr(L"This image has unsaved changes. Continue?"),
                                       app_language::tr(L"VeilShot Workbench"), MB_OKCANCEL | MB_ICONQUESTION) == IDOK;
}

inline void hidePanel() {
    if (state.cancel.h) SetEvent(state.cancel.h);
    state.panelVisible = state.panelCloseHot = false;
    ShowWindow(state.output, SW_HIDE);
    ShowWindow(state.outputCopy, SW_HIDE);
    layout();
    InvalidateRect(state.window, nullptr, FALSE);
}

inline void startSettingsSlide(int from) {
    state.settingsSlideFrom = from;
    state.settingsSlideStart = SetTimer(state.window, settingsSlideTimer, USER_TIMER_MINIMUM, nullptr) ?
                               GetTickCount64() : 0;
}

inline void presentSettings() {
    const int section = state.activeSettings;
    state.visibleSettings = section;
    state.settingsPosition = {};
    HWND pane = state.settingsPanels[section];
    EnableWindow(pane, TRUE);
    startSettingsSlide(state.settingsContentWidth[section] + footerInset);
    layout();
    ShowWindow(pane, SW_SHOWNA);
    if (HWND first = GetNextDlgTabItem(pane, nullptr, FALSE)) SetFocus(first);
    else SetFocus(pane);
}

inline void showSettings(int section) {
    if (section == state.activeSettings || (section >= 0 && !state.settingsPanels[section])) return;
    state.activeSettings = section;
    if (section >= 0 && state.panelVisible) hidePanel();
    if (state.visibleSettings < 0) {
        if (section >= 0) presentSettings();
    } else {
        HWND pane = state.settingsPanels[state.visibleSettings];
        const bool exiting = state.visibleSettings != section;
        EnableWindow(pane, !exiting);
        if (exiting && GetActiveWindow() == state.window) SetFocus(state.window);
        if (!exiting)
            if (HWND first = GetNextDlgTabItem(pane, nullptr, FALSE)) SetFocus(first);
        startSettingsSlide(int(state.settingsPosition.left - state.settingsCard.left));
        positionSettings(GetTickCount64());
    }
    InvalidateRect(state.window, nullptr, FALSE);
}

inline void replace(std::unique_ptr<Bitmap> image) {
    finishTextInput(false);
    if ((state.dragging || state.draggingText || state.panning || state.crop.edges || state.movingShape != noShape) &&
        GetCapture() == state.window)
        ReleaseCapture();
    state.crop = {};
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
    state.shapes.clear();
    state.movingShape = noShape;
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
    dialog.lpstrFilter = (app_language::isChinese() ? L"图片文件\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0所有文件\0*.*\0" : L"Image files\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0All files\0*.*\0");
    dialog.lpstrFile = path;
    dialog.nMaxFile = ARRAYSIZE(path);
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    Bitmap file(path, FALSE);
    auto image = rasterize(file);
    if (!image) {
        toast::show(state.window, app_language::tr(L"Could not open this image, or its dimensions are unsupported."), toast::Kind::Error);
        return;
    }
    if (!allowReplace()) return;
    state.hooks.newDocument();
    replace(std::move(image));
}

inline void save() {
    wchar_t path[MAX_PATH] = L"VeilShot.png";
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = state.window;
    dialog.lpstrFilter = (app_language::isChinese() ? L"PNG 图像\0*.png\0" : L"PNG image\0*.png\0");
    dialog.lpstrFile = path;
    dialog.lpstrInitialDir = save_location::initialDirectory();
    dialog.nMaxFile = ARRAYSIZE(path);
    dialog.lpstrDefExt = L"png";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) return;
    HGLOBAL image = exportImage();
    if (image && savePng(image, path)) {
        state.savedRevision = state.revision;
        state.dirty = false;
        toast::show(state.window, app_language::tr(L"Image saved."), toast::Kind::Success);
    }
    else toast::show(state.window, app_language::tr(L"Could not save the image."), toast::Kind::Error);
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
    if (state.rasterEdited || !state.annotations.empty() || !state.shapes.empty()) {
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
        state.shapes.swap(saved.shapes);
        state.rasterEdited = false;
    }
    finishTextInput(false);
    invalidateEdit();
}

inline HBRUSH textBackdropBrush(HDC dc);

inline LRESULT CALLBACK textInputProcedure(HWND wnd, UINT msg, WPARAM key, LPARAM value,
                                            UINT_PTR, DWORD_PTR) {
    if (state.activeSettings >= 0 && (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)) {
        showSettings(-1);
        return 0;
    }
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
    if (state.activeSettings >= 0) showSettings(-1);
    EnableWindow(state.outputCopy, FALSE);
    SetWindowTextW(state.output, app_language::tr(L"Recognizing text…"));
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
        SetWindowTextW(state.output, app_language::tr(L"Could not start offline recognition."));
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
                                     {i == state.hoveredItem}, app_language::tr(translationChoices[i]));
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
                    Color ink;
                    ink.SetFromCOLORREF(luminance > 152 * 256 ? theme::primary : theme::background);
                    ui_button::IconPen check(ink, 1.5f);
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

inline void refreshLanguage() {
    closePicker(false);
    SetWindowTextW(state.window, app_language::tr(L"VeilShot · Workbench"));
    if (state.outputCopy) SetWindowTextW(state.outputCopy, app_language::tr(L"Copy text"));
    if (state.pickerWindow) SetWindowTextW(state.pickerWindow, app_language::tr(L"VeilShot Options"));
    if (state.tooltip) {
        SendMessageW(state.tooltip, TTM_POP, 0, 0);
        for (UINT_PTR i = 0; i < ToolCount; ++i) {
            TOOLINFOW tip{sizeof(tip)};
            tip.hwnd = state.window;
            tip.uId = i + 1;
            tip.lpszText = const_cast<wchar_t *>(app_language::tr(labels[i]));
            SendMessageW(state.tooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&tip));
        }
    }
    layout();
    InvalidateRect(state.window, nullptr, FALSE);
}

inline bool cropChanged() {
    const RECT full{0, 0, imageWidth(), imageHeight()};
    return state.crop.turns || !EqualRect(&full, &state.crop.bounds);
}

inline void startCrop() {
    closePicker(false);
    if (state.activeSettings >= 0) showSettings(-1);
    hidePanel();
    state.crop.active = true;
    state.crop.previousZoom = state.zoom;
    state.crop.previousOffset = state.viewOffset;
    state.crop.bounds = {0, 0, imageWidth(), imageHeight()};
    setZoom(0);
}

inline void finishCrop(bool applied) {
    const double zoom = applied ? 0 : state.crop.previousZoom;
    const POINT offset = applied ? POINT{} : state.crop.previousOffset;
    state.crop = {};
    if (GetCapture() == state.window) ReleaseCapture();
    state.zoom = zoom;
    state.viewOffset = offset;
    state.preview.reset();
    layout();
    InvalidateRect(state.window, nullptr, FALSE);
}

inline void selectCropRatio(CropRatio ratio) {
    if (state.crop.ratio == ratio) return;
    const SIZE size = viewImageSize();
    const SIZE units = cropRatioUnits(ratio, state.crop.turns % 2 != 0);
    if (units.cx) {
        RECT bounds = centerCrop(state.crop.bounds, units);
        if (IsRectEmpty(&bounds)) bounds = centerCrop({0, 0, size.cx, size.cy}, units);
        if (IsRectEmpty(&bounds)) return;
        state.crop.bounds = bounds;
    }
    state.crop.ratio = ratio;
    InvalidateRect(state.window, nullptr, FALSE);
}

inline bool rotateBitmap(Bitmap &surface, int turns) {
    constexpr RotateFlipType rotations[] = {RotateNoneFlipNone, Rotate90FlipNone, Rotate180FlipNone, Rotate270FlipNone};
    return !turns || surface.RotateFlip(rotations[turns]) == Ok;
}

inline void rotateCrop() {
    const int turns = (state.crop.turns + 1) % 4;
    std::unique_ptr<Bitmap> rotated;
    if (turns) {
        rotated = state.annotations.empty() ? cloneCanvasImage(*state.image) : flattenAnnotations(false);
        if (!rotated || !rotateBitmap(*rotated, turns)) {
            toast::show(state.window, app_language::tr(L"Could not rotate the image."), toast::Kind::Error);
            return;
        }
    }
    state.crop.bounds = rotateCropClockwise(state.crop.bounds, viewImageSize().cy);
    state.crop.rotated = std::move(rotated);
    state.crop.turns = turns;
    state.preview.reset();
    setZoom(0);
}

inline void resetCrop() {
    state.crop.turns = 0;
    state.crop.ratio = CropRatio::Free;
    state.crop.rotated.reset();
    state.crop.bounds = {0, 0, imageWidth(), imageHeight()};
    state.preview.reset();
    setZoom(0);
}

inline std::unique_ptr<Bitmap> cloneCrop(Bitmap &source, const RECT &bounds) {
    std::unique_ptr<Bitmap> image(source.Clone(Rect(bounds.left, bounds.top, bounds.right - bounds.left,
                                                   bounds.bottom - bounds.top), PixelFormat32bppARGB));
    if (image && image->GetLastStatus() == Ok) return image;
    return {};
}

inline bool applyCrop() {
    if (!cropChanged()) {
        finishCrop(false);
        return true;
    }
    const RECT bounds = state.crop.bounds;
    auto image = cloneCrop(viewImage(), bounds);
    if (!image) return false;
    const bool flattenedText = state.crop.turns && !state.annotations.empty();
    const bool rasterEdited = state.rasterEdited || flattenedText;
    std::unique_ptr<Bitmap> original;
    if (rasterEdited) {
        Bitmap &base = state.originalImage && state.rasterEdited ? *state.originalImage : *state.image;
        if (state.crop.turns) {
            auto rotated = cloneCanvasImage(base);
            if (!rotated || !rotateBitmap(*rotated, state.crop.turns)) return false;
            original = cloneCrop(*rotated, bounds);
        } else {
            original = cloneCrop(base, bounds);
        }
        if (!original) return false;
    }
    std::vector<TextAnnotation> annotations;
    std::vector<ShapeAnnotation> shapes;
    try {
        for (const auto &source : state.shapes) {
            auto shape = orientedShape(source, state.crop.turns);
            const auto &b = shape.bounds;
            const float padding = shape.thickness / 2;
            const RectF ink(b.X - padding, b.Y - padding, b.Width + 2 * padding, b.Height + 2 * padding);
            if (!ink.IntersectsWith(ui_button::bounds(bounds))) continue;
            shape.bounds.Offset(-bounds.left, -bounds.top);
            shapes.push_back(shape);
        }
    } catch (...) {
        return false;
    }
    if (!flattenedText) {
        try {
            for (auto text : state.annotations) {
                const RectF ink(text.position.x + text.bounds.X, text.position.y + text.bounds.Y,
                                text.bounds.Width, text.bounds.Height);
                if (!ink.IntersectsWith(ui_button::bounds(bounds))) continue;
                text.position.x -= bounds.left;
                text.position.y -= bounds.top;
                annotations.push_back(std::move(text));
            }
        } catch (...) {
            return false;
        }
    }
    EditPatch patch;
    patch.geometry = true;
    patch.rasterEdited = state.rasterEdited;
    if (!saveEditPatch(std::move(patch))) return false;
    auto &saved = state.undo.back();
    saved.image = std::move(state.image);
    saved.original = std::move(state.originalImage);
    saved.annotations = std::move(state.annotations);
    saved.shapes = std::move(state.shapes);
    state.historyBytes += saved.pixelBytes();
    trimHistory();
    state.image = std::move(image);
    state.originalImage = std::move(original);
    state.annotations = std::move(annotations);
    state.shapes = std::move(shapes);
    state.rasterEdited = rasterEdited;
    finishCrop(true);
    invalidateEdit();
    return true;
}

inline bool enabled(Tool tool) {
    if (tool >= CropFree && tool <= CropReset) {
        if (!state.crop.active) return false;
        if (tool == CropReset) return cropChanged() || state.crop.ratio != CropRatio::Free;
        if (tool == CropRectangle) {
            const SIZE units = cropRatioUnits(CropRatio::Rectangle, state.crop.turns % 2 != 0);
            const SIZE size = viewImageSize();
            return size.cx >= units.cx && size.cy >= units.cy;
        }
        return true;
    }
    if (state.crop.active && tool != Crop && (tool < MinimizeWindow || tool >= SystemSettingsButton)) return false;
    if (tool >= MinimizeWindow) return true;
    if (tool == Undo) return !state.dragging && state.movingShape == noShape && !state.undo.empty();
    if (tool == Redo) return !state.dragging && state.movingShape == noShape && !state.redo.empty();
    if (tool == Clear)
        return state.image && !state.dragging && !state.draggingText &&
               state.movingShape == noShape &&
               (state.rasterEdited || !state.annotations.empty() || !state.shapes.empty() || state.textInput);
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
    case Crop: if (state.crop.active) finishCrop(false); else startCrop(); break;
    case CropFree: selectCropRatio(CropRatio::Free); break;
    case CropSquare: selectCropRatio(CropRatio::Square); break;
    case CropRectangle: selectCropRatio(CropRatio::Rectangle); break;
    case CropRotate: rotateCrop(); break;
    case CropReset: resetCrop(); break;
    case CropCancel: finishCrop(false); break;
    case CropApply:
        if (!applyCrop()) toast::show(state.window, app_language::tr(L"Could not crop the image."), toast::Kind::Error);
        break;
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
    case SystemSettingsButton:
    case ShortcutSettingsButton:
    case HistoryButton: {
        const int section = tool - SystemSettingsButton;
        showSettings(state.activeSettings == section ? -1 : section);
        break;
    }
    case Done: {
        auto image = exportImage();
        if (image && state.hooks.done(image)) {
            state.savedRevision = state.revision;
            state.dirty = false;
            hidePanel();
            ShowWindow(state.window, SW_HIDE);
        } else {
            toast::show(state.window, app_language::tr(L"Could not create the edited screenshot."), toast::Kind::Error);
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
    const bool rasterGesture = state.dragging && !shapeTool(state.tool);
    const bool gesturePreview = rasterGesture && updateGestureRaster();
    if (!state.preview) {
        // Cache only the visible area, even if the zoomed image is much larger than the window.
        state.preview = std::make_unique<Bitmap>(visibleWidth, visibleHeight, PixelFormat32bppARGB);
        Graphics scaled(state.preview.get());
        auto &image = gesturePreview ? *state.gestureRaster : viewImage();
        if (EqualRect(&r, &visible)) {
            capture_cards::drawScaledImage(scaled, image, {0, 0, w, h});
        } else {
            const float sx = float(image.GetWidth()) / w, sy = float(image.GetHeight()) / h;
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
    if (state.dragging || !state.shapes.empty() || (!state.crop.rotated && !state.annotations.empty())) {
        auto saved = graphics.Save();
        graphics.SetClip(Rect(int(visible.left), int(visible.top), visibleWidth, visibleHeight), CombineModeIntersect);
        graphics.TranslateTransform(float(r.left), float(r.top));
        const SIZE imageSize = viewImageSize();
        graphics.ScaleTransform(float(w) / imageSize.cx, float(h) / imageSize.cy);
        if (rasterGesture && !gesturePreview) drawGesture(graphics);
        paintShapes(graphics, true);
        if (!state.crop.rotated) paintAnnotations(graphics, true);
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

inline RECT cropClientBounds() {
    const auto &view = state.view;
    const auto &bounds = state.crop.bounds;
    const SIZE size = viewImageSize();
    auto x = [&](LONG pixel) { return view.left + MulDiv(pixel, view.right - view.left, size.cx); };
    auto y = [&](LONG pixel) { return view.top + MulDiv(pixel, view.bottom - view.top, size.cy); };
    return {x(bounds.left), y(bounds.top), x(bounds.right), y(bounds.bottom)};
}

inline int cropHit(POINT point) {
    if (!PtInRect(&state.canvas, point)) return CropNone;
    const RECT bounds = cropClientBounds();
    constexpr int reach = 7;
    RECT hit = bounds;
    InflateRect(&hit, reach, reach);
    if (!PtInRect(&hit, point)) return CropNone;
    const LONG left = std::abs(point.x - bounds.left), right = std::abs(point.x - bounds.right);
    const LONG top = std::abs(point.y - bounds.top), bottom = std::abs(point.y - bounds.bottom);
    const int h = std::min(left, right) <= reach ? (left <= right ? CropLeft : CropRight) : CropNone;
    const int v = std::min(top, bottom) <= reach ? (top <= bottom ? CropTop : CropBottom) : CropNone;
    return h || v ? h | v : CropMove;
}

inline LPCWSTR cropCursor(int edges) {
    switch (edges) {
    case CropLeft: case CropRight: return IDC_SIZEWE;
    case CropTop: case CropBottom: return IDC_SIZENS;
    case CropLeft | CropTop: case CropRight | CropBottom: return IDC_SIZENWSE;
    case CropRight | CropTop: case CropLeft | CropBottom: return IDC_SIZENESW;
    case CropMove: return IDC_SIZEALL;
    default: return IDC_ARROW;
    }
}

inline void moveCrop(POINT point) {
    const SIZE size = viewImageSize();
    const POINT diff{MulDiv(point.x - state.crop.origin.x, size.cx, state.view.right - state.view.left),
                     MulDiv(point.y - state.crop.origin.y, size.cy, state.view.bottom - state.view.top)};
    const auto bounds = resizeCrop(state.crop.dragStart, state.crop.edges, diff, size,
                                   cropRatioUnits(state.crop.ratio, state.crop.turns % 2 != 0));
    if (EqualRect(&bounds, &state.crop.bounds)) return;
    state.crop.bounds = bounds;
    InvalidateRect(state.window, &state.canvas, FALSE);
    InvalidateRect(state.window, &state.cropSize, FALSE);
}

inline void paintCropSelection(Graphics &graphics, Color navy, Color white) {
    const auto canvas = ui_button::bounds(state.canvas);
    const auto box = ui_button::bounds(cropClientBounds());
    const auto saved = graphics.Save();
    graphics.SetClip(canvas, CombineModeIntersect);
    Gdiplus::Region outside(canvas);
    outside.Exclude(box);
    SolidBrush dim(Color(140, navy.GetR(), navy.GetG(), navy.GetB()));
    graphics.FillRegion(&dim, &outside);
    if (!box.IsEmptyArea()) {
        Pen grid(Color(100, navy.GetR(), navy.GetG(), navy.GetB()), 1);
        Pen highlight(Color(170, white.GetR(), white.GetG(), white.GetB()), 1);
        for (int part : {1, 2}) {
            const float x = box.X + part * box.Width / 3, y = box.Y + part * box.Height / 3;
            graphics.DrawLine(&grid, x, box.Y, x, box.GetBottom());
            graphics.DrawLine(&highlight, x + 1, box.Y, x + 1, box.GetBottom());
            graphics.DrawLine(&grid, box.X, y, box.GetRight(), y);
            graphics.DrawLine(&highlight, box.X, y + 1, box.GetRight(), y + 1);
        }
        ui_button::IconPen border(white, 1.4f);
        graphics.DrawRectangle(&border, box);
        SolidBrush grip(white);
        const float xs[] = {box.X, box.X + box.Width / 2, box.GetRight()};
        const float ys[] = {box.Y, box.Y + box.Height / 2, box.GetBottom()};
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col)
                if (row != 1 || col != 1)
                    ui_button::fillCapsule(graphics, grip, xs[col] - 3, ys[row] - 3, 6, 6, 1.5f);
    }
    graphics.Restore(saved);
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
    auto paintGroup = [&](ToolGroup group) {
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
    };
    if (state.crop.active) paintGroup({CropFree, CropRectangle});
    else for (auto group : toolGroups) paintGroup(group);
    for (Tool tool : {Save, Done, CropCancel, CropApply}) {
        const RECT r = state.buttons[tool];
        if (IsRectEmpty(&r)) continue;
        ui_button::paintButtonShadow(graphics, {float(r.left), float(r.top), float(r.right - r.left),
                                     float(r.bottom - r.top)}, primary);
    }
    auto paintTool = [&](int i) {
        auto tool = static_cast<Tool>(i);
        RECT r = state.buttons[i];
        if (IsRectEmpty(&r) || (tool == CropReset && !enabled(tool))) return;
        bool active = (state.crop.active && tool == Crop) ||
                      (tool >= CropFree && tool <= CropRectangle && tool - CropFree == int(state.crop.ratio)) ||
                      (state.image && drawingTool(tool) && shownTool == tool) ||
                      (state.picker != Picker::None && tool == pickerTool(state.picker)) ||
                      (i >= SystemSettingsButton && state.activeSettings == i - SystemSettingsButton);
        bool usable = enabled(tool);
        const bool hovered = usable && state.hovered == i;
        const ui_button::State interaction{hovered, hovered && state.pressed == i, usable};
        if (tool == Save || tool == Done || (tool >= CropFree && tool <= CropRectangle) ||
            (tool >= CropCancel && tool <= CropReset)) {
            const bool selected = active || tool == Done || tool == CropApply;
            const Color surface = selected ? primary : tool >= CropFree && tool <= CropRectangle ?
                                                        Color(0, 0, 0, 0) : background;
            ui_button::paintText(graphics, r, {surface, selected ? background : primary},
                                 interaction, app_language::tr(labels[tool]), FontStyleRegular);
            return;
        }
        ui_button::paint(graphics, ui_button::bounds(r), {active ? primary : Color(0, 0, 0, 0),
                                                        active ? background : primary}, interaction, [&](Color ink) {
            const float glyphScale = ui_button::iconScale * (tool == Text ? 0.88f : 1.f);
            const float glyphWidth = (tool == ColorPicker ? pickerIconWidth : 20) * glyphScale;
            const float x = (r.left + r.right - glyphWidth) / 2;
            const float y = (r.top + r.bottom - 20 * glyphScale) / 2;
            if (tool == Text || tool == Highlighter) {
                paintSmoothGlyph(graphics, {x, y, glyphWidth, 20 * glyphScale}, 20,
                                 [&](Graphics &layer) { icon(layer, tool, ink); });
                return;
            }
            graphics.TranslateTransform(x, y);
            graphics.ScaleTransform(glyphScale, glyphScale);
            icon(graphics, tool, ink);
        });
    };
    for (int i = Screenshot; i < SystemSettingsButton; ++i)
        if (i != CropReset) paintTool(i);
    if (state.crop.active) {
        const auto &b = state.crop.bounds;
        const auto dimensions = std::to_wstring(b.right - b.left) + L" × " +
                                std::to_wstring(b.bottom - b.top) + L" px";
        label(graphics, dimensions.c_str(), ui_button::bounds(state.cropSize), imageSizeFontSize, primary);
    }
    if (state.image && !IsRectEmpty(&state.view)) {
        paintCanvasImage(graphics);
        if (state.crop.active) paintCropSelection(graphics, primary, background);
        const auto zoom = state.zoomButton;
        const auto size = state.imageSizeBounds;
        RECT zoomRail{zoom.left, zoom.top, size.right, zoom.bottom};
        if (state.crop.active) zoomRail.right = zoom.right;
        InflateRect(&zoomRail, groupPadding, groupVerticalPadding);
        const auto rail = ui_button::bounds(zoomRail);
        SolidBrush surface(canvasBackground);
        ui_button::paintButtonShadow(graphics, rail, primary);
        ui_button::fillCapsule(graphics, surface, rail.X, rail.Y, rail.Width, rail.Height);
        ui_button::paintText(graphics, zoom, {Color(0, 0, 0, 0), primary},
                             {state.zoomHot, state.zoomPressed}, zoomButtonText().c_str());
        if (!state.crop.active) {
            const float dividerX = (zoom.right + size.left) / 2.f;
            graphics.DrawLine(&divider, dividerX, float(zoom.top + 8), dividerX, float(zoom.bottom - 8));
            ui_button::buttonLabel(graphics, imageSizeText().c_str(), size, primary, FontStyleRegular, imageSizeFontSize);
        }
    } else {
        const Color watermark(88, primary.GetR(), primary.GetG(), primary.GetB());
        label(graphics, app_language::tr(L"Capture the screen or import an image to get started"),
              {float(state.canvas.left), float(state.canvas.top), float(state.canvas.right - state.canvas.left),
               float(state.canvas.bottom - state.canvas.top)}, 17, watermark, StringAlignmentCenter);
    }
    if (state.crop.active) {
        if (enabled(CropReset))
            ui_button::paintButtonShadow(graphics, ui_button::bounds(state.buttons[CropReset]), primary);
        paintTool(CropReset);
        return;
    }
    RECT settingsRail = state.buttons[HistoryButton];
    settingsRail.right = state.buttons[SystemSettingsButton].right;
    InflateRect(&settingsRail, groupPadding, groupVerticalPadding);
    const auto rail = ui_button::bounds(settingsRail);
    SolidBrush settingsSurface(canvasBackground);
    ui_button::paintButtonShadow(graphics, rail, primary);
    ui_button::fillCapsule(graphics, settingsSurface, rail.X, rail.Y, rail.Width, rail.Height);
    const RECT keyboard = state.buttons[ShortcutSettingsButton], gear = state.buttons[SystemSettingsButton];
    const float dividerX = (keyboard.right + gear.left) / 2.f;
    graphics.DrawLine(&divider, dividerX, float(gear.top + 8), dividerX, float(gear.bottom - 8));
    const float historyDivider = (state.buttons[HistoryButton].right + keyboard.left) / 2.f;
    graphics.DrawLine(&divider, historyDivider, float(gear.top + 8), historyDivider, float(gear.bottom - 8));
    for (int i = SystemSettingsButton; i < ToolCount; ++i) paintTool(i);
    if (state.visibleSettings >= 0 && !IsRectEmpty(&state.settingsPosition)) {
        const auto box = ui_button::bounds(state.settingsPosition);
        for (int spread = shadowSpread; spread > 0; spread -= 2) {
            const float density = 1.0f - float(spread) / shadowSpread;
            SolidBrush shade(Color(BYTE(1 + 5 * density), primary.GetR(), primary.GetG(), primary.GetB()));
            floating_card::fillRounded(graphics, shade, box.X - spread, box.Y - spread + shadowDrop,
                                       box.Width + 2 * spread, box.Height + 2 * spread,
                                       float(capture_cards::cardRadius + spread));
        }
        SolidBrush cardSurface(background);
        floating_card::fillRounded(graphics, cardSurface, box.X, box.Y, box.Width, box.Height,
                                   capture_cards::cardRadius);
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
        Color panelBackground;
        panelBackground.SetFromCOLORREF(translation_panel::background);
        SolidBrush surface(panelBackground);
        const auto box = ui_button::bounds(r);
        floating_card::fillRounded(graphics, surface, box.X, box.Y, box.Width, box.Height,
                                   translation_panel::panelRadius);
        const auto close = ui_button::bounds(state.panelClose);
        ui_button::paint(graphics, close, {Color(0, 0, 0, 0), primary}, {state.panelCloseHot}, [&](Color ink) {
            ui_button::drawCloseIcon(graphics, ink, close.X + close.Width / 2, close.Y + close.Height / 2,
                                     ui_button::iconScale);
        });
        state.outputScroll.paint(graphics);
    }
}

inline int hitTool(POINT p) {
    for (int i = 0; i < ToolCount; ++i)
        if (PtInRect(&state.buttons[i], p)) return i;
    return -1;
}

constexpr int windowCornerRadius = 10;

inline void updateRoundedFrame(HWND window, SIZE &framedSize, bool &roundedFrame, int w, int h, bool roundedWindow) {
    if (framedSize.cx == w && framedSize.cy == h && roundedFrame == roundedWindow)
        return;
    framedSize = {w, h};
    roundedFrame = roundedWindow;
    if (!roundedWindow) {
        SetWindowRgn(window, nullptr, TRUE);
        return;
    }
    const int radius = std::min({windowCornerRadius, w / 2, h / 2});
    HRGN region = CreateRectRgn(0, radius, w, h - radius);
    if (!region) return;
    for (int y = 0; y < radius; ++y) {
        int x = 0;
        while (x < radius && capture_cards::roundedCornerAlpha(x, y, w, h, radius) < 255) ++x;
        for (int row : {y, h - 1 - y}) {
            HRGN strip = CreateRectRgn(x, row, w - x, row + 1);
            if (strip) {
                CombineRgn(region, region, strip, RGN_OR);
                DeleteObject(strip);
            }
        }
    }
    if (!SetWindowRgn(window, region, TRUE)) DeleteObject(region);
}

inline void paintWindowShadow(HWND shadow, SIZE &shadowSize, POINT position, int w, int h) {
    SIZE size{w + shadowSpread * 2, h + shadowSpread * 2};
    if (size.cx == shadowSize.cx && size.cy == shadowSize.cy) return;
    if (!image_bounds::pixelBytes(size.cx, size.cy)) return;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    void *storage = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP surface = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
    auto previous = dc && surface ? SelectObject(dc, surface) : nullptr;
    if (previous && storage) {
        const int radius = std::min({windowCornerRadius, w / 2, h / 2});
        const int edge = shadowSpread + radius;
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
        // The main window owns the opaque pixels. This surface supplies its partially transparent corner pixels.
        for (int y = 0; y < radius; ++y) {
            for (int x = 0; x < radius; ++x) {
                DWORD coverage = capture_cards::roundedCornerAlpha(x, y, w, h, radius);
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
        if (UpdateLayeredWindow(shadow, nullptr, &position, &size, dc, &source, 0, &blend, ULW_ALPHA))
            shadowSize = size;
        SelectObject(dc, previous);
    }
    if (surface) DeleteObject(surface);
    if (dc) DeleteDC(dc);
}

inline void syncWindowFrame(HWND window, HWND shadow, SIZE &framedSize, SIZE &shadowSize,
                            bool &roundedFrame, bool &syncingFrame) {
    if (syncingFrame) return;
    syncingFrame = true;
    RECT bounds{};
    GetWindowRect(window, &bounds);
    int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
    bool visible = IsWindowVisible(window) && !IsIconic(window);
    bool roundedWindow = !IsZoomed(window) && w > 0 && h > 0;
    if (visible) updateRoundedFrame(window, framedSize, roundedFrame, w, h, roundedWindow && shadow);
    if (shadow) {
        if (visible && roundedWindow) {
            POINT origin{bounds.left - shadowSpread, bounds.top - shadowSpread + shadowDrop};
            paintWindowShadow(shadow, shadowSize, origin, w, h);
            if (shadowSize.cx == w + 2 * shadowSpread && shadowSize.cy == h + 2 * shadowSpread)
                SetWindowPos(shadow, window, origin.x, origin.y, 0, 0,
                             SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            else
                ShowWindow(shadow, SW_HIDE);
        } else {
            ShowWindow(shadow, SW_HIDE);
        }
    }
    syncingFrame = false;
}

inline void syncWindowFrame() {
    syncWindowFrame(state.window, state.shadow, state.framedSize, state.shadowSize, state.roundedFrame,
                    state.syncingFrame);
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
        if (LOWORD(key) == WA_INACTIVE && state.activeSettings >= 0) {
            HWND next = reinterpret_cast<HWND>(value);
            HWND pane = state.settingsPanels[state.activeSettings];
            COMBOBOXINFO combo{sizeof(combo)};
            const bool comboPopup = GetComboBoxInfo(GetFocus(), &combo) && next == combo.hwndList;
            if (!comboPopup && next != pane && !IsChild(pane, next) && GetWindow(next, GW_OWNER) != wnd)
                showSettings(-1);
        }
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
        if (state.activeSettings >= 0) showSettings(-1);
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
    case WM_TIMER:
        if (key == settingsSlideTimer) {
            positionSettings(GetTickCount64());
            return 0;
        }
        break;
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
        else if (((!state.crop.active && state.tool == Pan) || panModifierHeld()) && canPan() &&
                 PtInRect(&state.canvas, cursor))
            style = IDC_SIZEALL;
        else if (state.crop.active)
            style = cropCursor(state.crop.edges ? state.crop.edges : cropHit(cursor));
        else if (state.movingShape != noShape || shapeAt(cursor) != noShape)
            style = IDC_SIZEALL;
        else if (state.draggingText ||
                 (state.textInput && reinterpret_cast<HWND>(key) == wnd && PtInRect(&state.textBox, cursor)) ||
                 (!state.textInput && textAnnotationAt(cursor) != noTextAnnotation))
            style = IDC_SIZEALL;
        else if (hitsCanvasImage(cursor) || (state.dragging && state.tool == Highlighter))
            style = (state.tool == Text || state.tool == Highlighter) ? IDC_IBEAM : IDC_CROSS;
        if (style == IDC_IBEAM && state.tool == Highlighter) {
            if (!state.highlightCursor) state.highlightCursor = createHighlightCursor();
            if (state.highlightCursor) {
                SetCursor(state.highlightCursor);
                return TRUE;
            }
        }
        SetCursor(LoadCursorW(nullptr, style));
        return TRUE;
    }
    case WM_MOUSEWHEEL: {
        const LPARAM screenCoordinates = value;
        ScreenToClient(wnd, &p);
        if (state.activeSettings == ScreenshotHistory && PtInRect(&state.settingsPosition, p))
            return SendMessageW(state.settingsPanels[ScreenshotHistory], WM_MOUSEWHEEL, key, screenCoordinates);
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
        if (state.crop.edges) {
            moveCrop(p);
            return 0;
        }
        if (state.panning) {
            moveCanvasPan(p);
            return 0;
        }
        if (state.movingShape != noShape) {
            moveShape(p);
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
            if (state.tool == Highlighter) next.y = state.anchor.y;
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
                if (state.hovered >= 0) InvalidateRect(wnd, &state.buttons[state.hovered], FALSE);
                if (i >= 0) InvalidateRect(wnd, &state.buttons[i], FALSE);
                state.hovered = i;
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
        const int i = hitTool(p);
        if (i >= SystemSettingsButton) {
            state.pressed = i;
            SetCapture(wnd);
            InvalidateRect(wnd, &state.buttons[i], FALSE);
            return 0;
        }
        if (state.activeSettings >= 0) {
            showSettings(-1);
            return 0;
        }
        if (state.panelVisible && state.outputScroll.press(wnd, p)) return 0;
        if (canZoom() && PtInRect(&state.zoomButton, p)) {
            state.zoomPressed = true;
            SetCapture(wnd);
            InvalidateRect(wnd, &state.zoomButton, FALSE);
            return 0;
        }
        if (((!state.crop.active && state.tool == Pan) || panModifierHeld()) && PtInRect(&state.canvas, p)) {
            if (canPan()) beginCanvasPan(p);
            return 0;
        }
        if (state.textInput && PtInRect(&state.textBox, p)) {
            beginTextDrag(p, state.textAnchor);
            return 0;
        }
        SetFocus(wnd);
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
        else if (state.crop.active) {
            const int edges = cropHit(p);
            if (edges != CropNone) {
                state.crop.edges = edges;
                state.crop.dragStart = state.crop.bounds;
                state.crop.origin = p;
                SetCapture(wnd);
            }
        }
        else if (state.image && hitsCanvasImage(p)) {
            POINT image = imagePoint(p);
            const size_t selectedShape = shapeAt(p);
            if (selectedShape != noShape) {
                state.movingShape = selectedShape;
                state.shapeGrab = image;
                state.shapeDelta = {};
                SetCapture(wnd);
                return 0;
            }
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
    case WM_RBUTTONDOWN:
        if (state.activeSettings >= 0) {
            showSettings(-1);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (state.crop.edges) {
            moveCrop(p);
            state.crop.edges = CropNone;
            ReleaseCapture();
            return 0;
        }
        if (state.panning) {
            moveCanvasPan(p);
            endCanvasPan();
            ReleaseCapture();
            restoreTextControlAfterDrag();
            if (state.textInput) SetFocus(state.textInput);
            return 0;
        }
        if (state.movingShape != noShape) {
            moveShape(p);
            finishShapeMove();
            state.movingShape = noShape;
            state.shapeDelta = {};
            ReleaseCapture();
            invalidateEdit();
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
            if (state.tool == Highlighter) end.y = state.anchor.y;
            if (state.tool == Mosaic) addMosaic(state.current, end);
            if (state.tool == Freehand) extendBrush(end);
            state.current = end;
            if (shapeTool(state.tool)) {
                addShape(currentShape());
                state.dragging = false;
                ReleaseCapture();
                invalidateEdit();
                return 0;
            }
            const bool recorded = (state.tool != Highlighter || updateGestureRaster()) && recordEdit(gestureBounds());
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
        state.crop.edges = CropNone;
        if (state.movingShape != noShape) {
            state.movingShape = noShape;
            state.shapeDelta = {};
            InvalidateRect(wnd, &state.canvas, FALSE);
        }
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
        else if (key == VK_ESCAPE && state.crop.active) finishCrop(false);
        else if (key == VK_RETURN && state.crop.active) activate(CropApply);
        else if (key == VK_ESCAPE && state.textInput) finishTextInput(false);
        else if (key == VK_ESCAPE && state.resizeEdge) {
            RECT r = state.resizeBounds;
            SetWindowPos(wnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            ReleaseCapture();
        } else if (key == VK_ESCAPE &&
                   (state.dragging || state.draggingText || state.movingShape != noShape || state.pressed >= 0))
            ReleaseCapture();
        else if (key == VK_ESCAPE && state.panelVisible) hidePanel();
        else if (key == VK_ESCAPE && state.activeSettings >= 0) showSettings(-1);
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
            SetWindowTextW(state.output, lines.empty() ? app_language::tr(L"Could not get recognition results.") : lines.c_str());
            EnableWindow(state.outputCopy, !lines.empty());
        }
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    }
    case WM_CLOSE:
        if (allowReplace()) {
            if (state.activeSettings >= 0) showSettings(-1);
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
    wc.lpszClassName = L"VeilShotImageWorkbench";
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
    state.window = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, app_language::tr(L"VeilShot · Workbench"), style,
                                   area.left + std::max(0L, area.right - area.left - w) / 2,
                                   area.top + (area.bottom - area.top - h) / 2,
                                   w, h, nullptr, nullptr, app, nullptr);
    if (!state.window) return false;
    toast::applicationWindow = state.window;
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
    pickerClass.lpszClassName = L"VeilShotWorkbenchPicker";
    pickerClass.lpfnWndProc = pickerProc;
    if (!RegisterClassW(&pickerClass)) return false;
    state.pickerWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, pickerClass.lpszClassName,
                                          app_language::tr(L"VeilShot Options"), WS_POPUP, 0, 0, 0, 0,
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
            tip.lpszText = const_cast<wchar_t *>(app_language::tr(labels[i]));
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
    state.shapes.clear();
    state.movingShape = noShape;
    state.undo.clear();
    state.redo.clear();
    closePicker(false);
    if (state.cancel.h) SetEvent(state.cancel.h);
    if (state.worker.joinable()) state.worker.join();
    state.cancel.close();
    clearGestureRaster();
    state.crop = {};
    state.image.reset();
    state.originalImage.reset();
    state.preview.reset();
    if (state.window) DestroyWindow(state.window);
    if (state.highlightCursor) {
        if (GetCursor() == state.highlightCursor) SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        DestroyIcon(state.highlightCursor);
        state.highlightCursor = nullptr;
    }
    toast::applicationWindow = nullptr;
    if (state.outputFont) DeleteObject(state.outputFont);
    state.outputFont = nullptr;
    if (state.shadow) DestroyWindow(state.shadow);
    state.window = nullptr;
    state.shadow = nullptr;
    state.pickerWindow = nullptr;
    state.activeSettings = state.visibleSettings = -1;
    state.settingsSlideStart = 0;
    for (int i = 0; i < SettingsSectionCount; ++i) {
        state.settingsPanels[i] = nullptr;
    }
}
}
