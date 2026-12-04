#pragma once
#include "floating_card.h"

namespace image_editor {
using namespace Gdiplus;

enum Tool { Screenshot, Import, Extract, Translate, Freehand, Outline, Solid, Circle,
            Line, Arrow, Mosaic, Text, ColorPicker, Undo, Redo, Save, Done,
            MinimizeWindow, MaximizeWindow, CloseWindow, ToolCount };
constexpr const wchar_t *labels[] = {L"截图", L"导入图片", L"提取文案", L"文案翻译",
    L"画笔", L"空心矩形", L"实心矩形", L"空心圆", L"直线", L"箭头", L"马赛克", L"插入文案", L"颜色",
    L"撤销 (Ctrl+Z)", L"重做 (Ctrl+Y)", L"保存", L"完成",
    L"最小化", L"最大化 / 还原", L"关闭"};
struct ToolGroup { Tool first, last; };
constexpr ToolGroup toolGroups[] = {{Screenshot, Import}, {Extract, Translate},
                                    {Freehand, Text}, {ColorPicker, ColorPicker}, {Undo, Redo}};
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
constexpr const wchar_t *translationChoices[] = {L"英译中", L"中译英"};
constexpr int translationRowHeight = 34;
constexpr SIZE translationSize{136, int(ARRAYSIZE(translationChoices)) * translationRowHeight + 2 * palettePadding};
enum class Picker { None, Palette, Translation };
constexpr UINT finishedText = WM_APP + 41;
constexpr int toolbarHeight = 50;
constexpr int toolSize = 30;
constexpr int toolTop = 10;
constexpr int preferredButtonWidth = 44;
constexpr int toolRowPitch = 40;
constexpr int groupPadding = 4;
constexpr int groupGap = 10;
constexpr int minimumWindowWidth = 1200;
constexpr int minimumWindowHeight = 420;
constexpr int shadowSpread = 14;
constexpr int shadowDrop = 3;
constexpr BYTE windowShade = 21;
constexpr int footerHeight = 34;
constexpr int margin = 20;
constexpr int tile = 14;

struct Hooks {
    void (*capture)();
    void (*newDocument)();
    bool (*done)(HGLOBAL);
};
struct MosaicCell { Rect bounds; Color color; };
struct EditPatch {
    Rect region;
    std::vector<DWORD> pixels;
    uint64_t before{}, after{};
};
struct Editor {
    Hooks hooks{};
    HWND window{}, output{}, tooltip{}, shadow{}, pickerWindow{};
    HICON logo{};
    SIZE framedSize{}, shadowSize{};
    RECT resizeBounds{};
    POINT resizeStart{};
    WPARAM resizeEdge{};
    bool syncingFrame{}, roundedFrame{};
    std::unique_ptr<Bitmap> image, preview;
    std::array<RECT, ToolCount> buttons{};
    RECT canvas{}, view{}, panel{}, panelClose{};
    int toolbarBottom{toolbarHeight};
    Tool tool{Outline};
    size_t colorIndex{};
    int hoveredItem{-1}, translationDirection{};
    Picker picker{Picker::None};
    POINT pickerOrigin{};
    int hovered{-1}, pressed{-1};
    bool dragging{}, dirty{}, panelVisible{};
    POINT anchor{}, current{};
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
    std::wstring outputTitle;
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

inline Color annotationContrast() {
    auto ink = annotationColor();
    int luminance = 54 * ink.GetR() + 183 * ink.GetG() + 19 * ink.GetB();
    return luminance < 75 * 256 ? Color(245, 245, 245) : Color(20, 20, 20);
}

inline void fill(HDC dc, const RECT &r, BYTE shade) {
    SetDCBrushColor(dc, theme::gray(shade));
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

inline void roundedToolbarRect(Graphics &g, Brush &brush, float x, float y, float w, float h) {
    float d = std::min(w, h);
    GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    g.FillPath(&brush, &path);
}

inline void label(Graphics &g, const wchar_t *text, RectF r, float size, Color color, bool center = false) {
    Font font(L"Microsoft YaHei UI", size, FontStyleRegular, UnitPixel);
    StringFormat format;
    format.SetLineAlignment(StringAlignmentCenter);
    if (center) format.SetAlignment(StringAlignmentCenter);
    SolidBrush ink(color);
    g.DrawString(text, -1, &font, r, &format, &ink);
}

inline void buttonLabel(Graphics &g, const wchar_t *text, RECT r, Color color) {
    constexpr float size = 13;
    FontFamily font(L"Microsoft YaHei UI");
    GraphicsPath glyphs;
    RectF inkBounds;
    if (glyphs.AddString(text, -1, &font, FontStyleRegular, size, PointF(0, 0),
                         StringFormat::GenericTypographic()) != Ok ||
        glyphs.GetBounds(&inkBounds) != Ok || inkBounds.IsEmptyArea()) {
        label(g, text, {float(r.left), float(r.top), float(r.right - r.left), float(r.bottom - r.top)},
              size, color, true);
        return;
    }
    Matrix offset;
    offset.Translate((r.left + r.right - inkBounds.Width) / 2 - inkBounds.X,
                     (r.top + r.bottom - inkBounds.Height) / 2 - inkBounds.Y);
    glyphs.Transform(&offset);
    SolidBrush ink(color);
    g.FillPath(&ink, &glyphs);
}

inline void icon(Graphics &g, Tool tool, Color color) {
    Pen p(color, 1.8f);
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

inline void layout() {
    RECT client{};
    GetClientRect(state.window, &client);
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
    reserveGroup(2 * buttonWidth + 6);
    state.buttons[Save] = {x, y, x + buttonWidth, y + toolSize};
    x += buttonWidth + 6;
    state.buttons[Done] = {x, y, x + buttonWidth, y + toolSize};
    state.toolbarBottom = toolbarHeight + y - toolTop;
    x = windowControlsLeft;
    for (int i = MinimizeWindow; i <= CloseWindow; ++i) {
        state.buttons[i] = {x, toolTop, x + buttonWidth, toolTop + toolSize};
        x += buttonWidth + 2;
    }
    state.canvas = {0, state.toolbarBottom, client.right, client.bottom - footerHeight};
    if (state.panelVisible) {
        state.panel = {client.right - 308, state.toolbarBottom, client.right, client.bottom - footerHeight};
        state.panelClose = {client.right - 43, state.toolbarBottom + 8, client.right - 13, state.toolbarBottom + 38};
        state.canvas.right = state.panel.left;
        SetWindowPos(state.output, nullptr, state.panel.left + 14, state.panel.top + 50, 280,
                     std::max(1L, state.panel.bottom - state.panel.top - 66), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    RECT fit{};
    if (state.image) {
        int availableW = std::max(1L, state.canvas.right - state.canvas.left - 2 * margin);
        int availableH = std::max(1L, state.canvas.bottom - state.canvas.top - 2 * margin);
        double scale = std::min({double(availableW) / imageWidth(), double(availableH) / imageHeight(), 1.0});
        int w = std::max(1, int(std::lround(imageWidth() * scale)));
        int h = std::max(1, int(std::lround(imageHeight() * scale)));
        int left = (state.canvas.left + state.canvas.right - w) / 2;
        int top = (state.canvas.top + state.canvas.bottom - h) / 2;
        fit = {left, top, left + w, top + h};
    }
    if (fit.right - fit.left != state.view.right - state.view.left ||
        fit.bottom - fit.top != state.view.bottom - state.view.top)
        state.preview.reset();
    state.view = fit;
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

inline bool drawingTool(Tool tool) {
    return tool >= Freehand && tool <= Text;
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
    const float thickness = std::clamp(float(std::min(imageWidth(), imageHeight())) / 240, 2.0f, 6.0f) + 4.0f;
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

inline void invalidateEdit() {
    state.preview.reset();
    state.dirty = state.revision != state.savedRevision;
    InvalidateRect(state.window, nullptr, FALSE);
}

inline bool recordEdit(Rect requested) {
    Rect region;
    if (!Rect::Intersect(region, requested, Rect(0, 0, imageWidth(), imageHeight()))) return false;
    EditPatch patch;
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
    patch.before = state.revision;
    patch.after = state.nextRevision + 1;
    try {
        state.undo.push_back(std::move(patch));
    } catch (...) {
        return false;
    }
    for (const auto &undone : state.redo) state.historyBytes -= undone.pixels.size() * sizeof(DWORD);
    state.redo.clear();
    state.historyBytes += state.undo.back().pixels.size() * sizeof(DWORD);
    // Keep the latest edit reversible, even if it alone uses the entire budget.
    constexpr size_t historyBudget = 128 * 1024 * 1024;
    while (state.historyBytes > historyBudget && state.undo.size() > 1) {
        state.historyBytes -= state.undo.front().pixels.size() * sizeof(DWORD);
        state.undo.pop_front();
    }
    state.revision = ++state.nextRevision;
    return true;
}

inline void stepHistory(bool redo) {
    auto &from = redo ? state.redo : state.undo;
    auto &to = redo ? state.undo : state.redo;
    if (!state.image || state.dragging || from.empty()) return;
    try {
        to.emplace_back();
    } catch (...) {
        return;
    }
    auto &patch = from.back();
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

inline HGLOBAL exportImage(bool whiteBackground = false) {
    if (!state.image) return nullptr;
    int w = imageWidth(), h = imageHeight();
    DWORD bytes = image_bounds::pixelBytes(w, h);
    HGLOBAL dib = GlobalAlloc(GHND, sizeof(BITMAPINFOHEADER) + size_t(bytes));
    if (!dib) return nullptr;
    auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
    Rect area(0, 0, w, h);
    BitmapData source{};
    if (!header || state.image->LockBits(&area, ImageLockModeRead, PixelFormat32bppARGB, &source) != Ok) {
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
    state.image->UnlockBits(&source);
    GlobalUnlock(dib);
    return dib;
}

inline bool allowReplace() {
    return !state.dirty || MessageBoxW(state.window, L"当前图片还有未保存的编辑，继续吗？",
                                       L"SCREEN 图片工作台", MB_OKCANCEL | MB_ICONQUESTION) == IDOK;
}

inline void hidePanel() {
    if (state.cancel.h) SetEvent(state.cancel.h);
    state.panelVisible = false;
    ShowWindow(state.output, SW_HIDE);
    layout();
    InvalidateRect(state.window, nullptr, FALSE);
}

inline void replace(std::unique_ptr<Bitmap> image) {
    if (state.dragging && GetCapture() == state.window) ReleaseCapture();
    state.dragging = false;
    clearGestureRaster();
    state.preview.reset();
    state.image = std::move(image);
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
        MessageBoxW(state.window, L"无法打开这张图片，或图片尺寸超出支持范围。", L"SCREEN", MB_ICONWARNING);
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
    }
    else MessageBoxW(state.window, L"无法保存图片。", L"SCREEN", MB_ICONWARNING);
    if (image) GlobalFree(image);
}

inline INT_PTR CALLBACK textPrompt(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(wnd, DWLP_USER, value);
        SendDlgItemMessageW(wnd, 401, EM_LIMITTEXT, 1000, 0);
        return TRUE;
    }
    if (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT) {
        auto dc = reinterpret_cast<HDC>(key);
        SetTextColor(dc, theme::white);
        COLORREF bg = msg == WM_CTLCOLOREDIT ? theme::surface : theme::black;
        SetBkColor(dc, bg);
        SetDCBrushColor(dc, bg);
        return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(key) == IDCANCEL)) {
        EndDialog(wnd, IDCANCEL);
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(key) == IDOK) {
        wchar_t buffer[1001]{};
        GetDlgItemTextW(wnd, 401, buffer, ARRAYSIZE(buffer));
        *reinterpret_cast<std::wstring *>(GetWindowLongPtrW(wnd, DWLP_USER)) = buffer;
        EndDialog(wnd, IDOK);
        return TRUE;
    }
    return FALSE;
}

inline void applyText(POINT p, const std::wstring &text) {
    if (text.empty()) return;
    FontFamily family(L"Microsoft YaHei UI");
    GraphicsPath path;
    float size = std::clamp(float(imageHeight()) / 22, 18.0f, 56.0f);
    path.AddString(text.c_str(), -1, &family, FontStyleRegular, size, PointF(float(p.x), float(p.y)),
                   StringFormat::GenericTypographic());
    Pen outline(annotationContrast(), 2.5f);
    outline.SetLineJoin(LineJoinRound);
    RectF bounds;
    if (path.GetBounds(&bounds, nullptr, &outline) != Ok || bounds.IsEmptyArea()) return;
    int left = int(std::floor(bounds.X)) - 2, top = int(std::floor(bounds.Y)) - 2;
    Rect affected(left, top, int(std::ceil(bounds.GetRight())) - left + 2,
                  int(std::ceil(bounds.GetBottom())) - top + 2);
    if (!recordEdit(affected)) return;
    Graphics graphics(state.image.get());
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    SolidBrush ink(annotationColor());
    graphics.DrawPath(&outline, &path);
    graphics.FillPath(&ink, &path);
    invalidateEdit();
}

inline void insertText(POINT p) {
    std::wstring text;
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(202), state.window, textPrompt,
                        reinterpret_cast<LPARAM>(&text)) == IDOK)
        applyText(p, text);
}

inline void startOCR(bool extract, bool english) {
    if (state.worker.joinable()) return;
    HGLOBAL dib = exportImage(true);
    if (!dib) return;
    state.cancel.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!state.cancel.h) { GlobalFree(dib); return; }
    state.outputTitle = extract ? L"提取文案" : (english ? L"译文 · 英译中" : L"译文 · 中译英");
    SetWindowTextW(state.output, L"识别中…");
    state.panelVisible = true;
    layout();
    ShowWindow(state.output, SW_SHOW);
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
    if (x < palettePadding || x >= translationSize.cx - palettePadding || y < 0 ||
        y >= translationSize.cy - 2 * palettePadding) return -1;
    return y / translationRowHeight;
}

inline Tool pickerTool(Picker picker) { return picker == Picker::Palette ? ColorPicker : Translate; }

inline bool paintPicker() {
    SIZE size = state.picker == Picker::Palette ? paletteSize : translationSize;
    return floating_card::update(state.pickerWindow, state.pickerOrigin, size, [](Graphics &graphics) {
        SolidBrush highlight(Color(floating_card::hoverShade, floating_card::hoverShade, floating_card::hoverShade));
        if (state.picker == Picker::Translation) {
            for (int i = 0; i < int(ARRAYSIZE(translationChoices)); ++i) {
                LONG y = palettePadding + i * translationRowHeight;
                RECT r{palettePadding, y, translationSize.cx - palettePadding, y + translationRowHeight};
                if (i == state.hoveredItem)
                    floating_card::fillRounded(graphics, highlight, float(r.left), float(r.top),
                                               float(r.right - r.left), float(r.bottom - r.top), 7);
                buttonLabel(graphics, translationChoices[i], r, Color(244, 244, 244));
            }
            return;
        }
        for (int i = 0; i < int(ARRAYSIZE(palette)); ++i) {
            float x = float(palettePadding + i % paletteColumns * swatchSize);
            float y = float(palettePadding + i / paletteColumns * swatchSize);
            if (i == state.hoveredItem) {
                floating_card::fillRounded(graphics, highlight, x + 1, y + 1, swatchSize - 2, swatchSize - 2, 7);
            }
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
    SIZE size = picker == Picker::Palette ? paletteSize : translationSize;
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
    return tool == Screenshot || tool == Import || tool == ColorPicker ||
           (state.image && (!(tool == Extract || tool == Translate) || !state.worker.joinable()));
}

inline void activate(Tool tool) {
    if (!enabled(tool)) return;
    if (drawingTool(tool)) {
        state.tool = tool;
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
            MessageBoxW(state.window, L"无法生成编辑后的截图。", L"SCREEN", MB_ICONWARNING);
        }
        break;
    }
    default: break;
    }
}

inline bool handleHistoryShortcut(const MSG &message) {
    if (message.message != WM_KEYDOWN || !state.window ||
        (message.hwnd != state.window && !IsChild(state.window, message.hwnd)) ||
        GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_MENU) < 0) return false;
    if (message.wParam == 'Z') activate(GetKeyState(VK_SHIFT) < 0 ? Redo : Undo);
    else if (message.wParam == 'Y') activate(Redo);
    else return false;
    return true;
}

inline void paint(HDC dc, RECT client) {
    fill(dc, client, windowShade);
    fill(dc, state.canvas, 30);
    fill(dc, {0, state.toolbarBottom - 1, client.right, state.toolbarBottom}, 57);
    fill(dc, {0, client.bottom - footerHeight, client.right, client.bottom - footerHeight + 1}, 57);
    if (state.logo)
        DrawIconEx(dc, 13, (toolbarHeight - 24) / 2, state.logo, 24, 24, 0, nullptr, DI_NORMAL);
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    Pen divider(Color(63, 63, 63));
    for (auto group : toolGroups) {
        const RECT first = state.buttons[group.first], last = state.buttons[group.last];
        SolidBrush rail(Color(37, 37, 37));
        roundedToolbarRect(graphics, rail, float(first.left - groupPadding), float(first.top - 3),
                           float(last.right - first.left + 2 * groupPadding), float(toolSize + 6));
        for (int i = group.first; i < group.last; ++i) {
            float x = state.buttons[i].right + 0.5f;
            graphics.DrawLine(&divider, x, float(first.top + 8), x, float(first.bottom - 8));
        }
    }
    for (int i = Screenshot; i < ToolCount; ++i) {
        auto tool = static_cast<Tool>(i);
        RECT r = state.buttons[i];
        bool active = (state.image && drawingTool(tool) && state.tool == tool) ||
                      (state.picker != Picker::None && tool == pickerTool(state.picker));
        bool usable = enabled(tool);
        bool filled = usable && (active || tool == Done);
        if (filled || tool == Save || tool == Done || (usable && state.hovered == i)) {
            SolidBrush background(filled ? (state.pressed == i ? Color(207, 207, 207) : Color(240, 240, 240))
                                          : !usable ? Color(34, 34, 34)
                                          : (state.pressed == i ? Color(76, 76, 76)
                                                               : (state.hovered == i ? Color(60, 60, 60) : Color(42, 42, 42))));
            roundedToolbarRect(graphics, background, float(r.left), float(r.top), float(r.right - r.left),
                               float(r.bottom - r.top));
        }
        Color ink = !usable ? Color(109, 109, 109) : filled ? Color(22, 22, 22) : Color(235, 235, 235);
        if (tool == Save || tool == Done) {
            buttonLabel(graphics, labels[i], r, ink);
        } else {
            auto saved = graphics.Save();
            constexpr float glyphScale = 0.8f;
            const float glyphWidth = (tool == ColorPicker ? pickerIconWidth : 20) * glyphScale;
            graphics.TranslateTransform((r.left + r.right - glyphWidth) / 2,
                                         (r.top + r.bottom - 20 * glyphScale) / 2);
            graphics.ScaleTransform(glyphScale, glyphScale);
            icon(graphics, tool, ink);
            graphics.Restore(saved);
        }
    }
    if (state.image && !IsRectEmpty(&state.view)) {
        RECT r = state.view;
        int w = r.right - r.left, h = r.bottom - r.top;
        SolidBrush shadow(Color(110, 0, 0, 0));
        graphics.FillRectangle(&shadow, int(r.left - 3), int(r.top + 3), w + 6, h + 3);
        const bool gesturePreview = state.dragging && updateGestureRaster();
        if (!state.preview) {
            state.preview = std::make_unique<Bitmap>(w, h, PixelFormat32bppARGB);
            Graphics scaled(state.preview.get());
            capture_cards::drawScaledImage(scaled, gesturePreview ? *state.gestureRaster : *state.image, {0, 0, w, h});
        }
        graphics.DrawImage(state.preview.get(), int(r.left), int(r.top), w, h);
        if (state.dragging && !gesturePreview) {
            auto saved = graphics.Save();
            graphics.SetClip(Rect(int(r.left), int(r.top), w, h));
            graphics.TranslateTransform(float(r.left), float(r.top));
            graphics.ScaleTransform(float(w) / imageWidth(), float(h) / imageHeight());
            drawGesture(graphics);
            graphics.Restore(saved);
        }
        auto info = std::to_wstring(imageWidth()) + L" × " + std::to_wstring(imageHeight()) + L" px";
        label(graphics, info.c_str(), {15, float(client.bottom - footerHeight), 150, footerHeight},
              12, Color(170, 170, 170));
        label(graphics, labels[state.tool],
              {float(state.canvas.right - 130), float(client.bottom - footerHeight), 130, footerHeight},
              12, Color(170, 170, 170), true);
    } else {
        label(graphics, L"截取屏幕或导入图片开始编辑",
              {float(state.canvas.left), float(state.canvas.top), float(state.canvas.right - state.canvas.left),
               float(state.canvas.bottom - state.canvas.top)}, 17, Color(195, 195, 195), true);
    }
    if (state.panelVisible) {
        auto r = state.panel;
        SolidBrush dark(Color(23, 23, 23));
        graphics.FillRectangle(&dark, int(r.left), int(r.top), int(r.right - r.left), int(r.bottom - r.top));
        graphics.DrawLine(&divider, int(r.left), int(r.top), int(r.left), int(r.bottom));
        label(graphics, state.outputTitle.c_str(), {float(r.left + 14), float(r.top), 250, 48},
              15, Color(240, 240, 240));
        RECT close = state.panelClose;
        label(graphics, L"×", {float(close.left), float(close.top), 30, 30}, 20, Color(220, 220, 220), true);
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
            return DWORD(std::lround(94 * amount * amount));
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
                DWORD ink = (windowShade * coverage + 127) / 255;
                for (int cornerY : {y, h - 1 - y}) {
                    auto row = static_cast<DWORD *>(storage) + size_t(cornerY + shadowSpread - shadowDrop) * size.cx;
                    for (int cornerX : {x, w - 1 - x}) {
                        auto &pixel = row[cornerX + shadowSpread];
                        DWORD alpha = coverage + ((pixel >> 24) * (255 - coverage) + 127) / 255;
                        pixel = (alpha << 24) | (ink * 0x010101);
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
    switch (message) {
    case WM_NCPAINT: return 0;
    case WM_NCACTIVATE: return TRUE;
    case WM_NCCALCSIZE:
        if (key && IsZoomed(wnd)) {
            RECT &bounds = reinterpret_cast<NCCALCSIZE_PARAMS *>(value)->rgrc[0];
            MONITORINFO info{sizeof(info)};
            if (GetMonitorInfoW(MonitorFromRect(&bounds, MONITOR_DEFAULTTONEAREST), &info))
                bounds = info.rcWork;
        }
        return 0;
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
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO *>(value)->ptMinTrackSize = {minimumWindowWidth, minimumWindowHeight};
        return 0;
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
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(key);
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
        if ((i >= 0 && enabled(static_cast<Tool>(i))) || (state.panelVisible && PtInRect(&state.panelClose, cursor)))
            style = IDC_HAND;
        else if (PtInRect(&state.view, cursor))
            style = state.tool == Text ? IDC_IBEAM : IDC_CROSS;
        SetCursor(LoadCursorW(nullptr, style));
        return TRUE;
    }
    case WM_MOUSEMOVE:
        if (state.resizeEdge) {
            POINT cursor{};
            if (GetCursorPos(&cursor)) resizeWindow(wnd, cursor);
            return 0;
        } else if (state.dragging) {
            POINT next = imagePoint(p);
            if (state.tool == Mosaic) addMosaic(state.current, next);
            if (state.tool == Freehand) extendBrush(next);
            state.current = next;
            InvalidateRect(wnd, &state.view, FALSE);
        } else {
            int i = hitTool(p);
            if (i != state.hovered) {
                state.hovered = i;
                RECT top{};
                GetClientRect(wnd, &top);
                top.bottom = state.toolbarBottom;
                InvalidateRect(wnd, &top, FALSE);
            }
            TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, wnd};
            TrackMouseEvent(&event);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (state.hovered >= 0) {
            state.hovered = -1;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(wnd);
        int i = hitTool(p);
        if (i >= 0) {
            if (enabled(static_cast<Tool>(i))) {
                state.pressed = i;
                SetCapture(wnd);
                InvalidateRect(wnd, &state.buttons[i], FALSE);
            }
        }
        else if (state.panelVisible && PtInRect(&state.panelClose, p)) hidePanel();
        else if (state.image && PtInRect(&state.view, p)) {
            POINT image = imagePoint(p);
            if (state.tool == Text) insertText(image);
            else {
                state.anchor = state.current = image;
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
        if (key == VK_ESCAPE && state.resizeEdge) {
            RECT r = state.resizeBounds;
            SetWindowPos(wnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            ReleaseCapture();
        } else if (key == VK_ESCAPE && (state.dragging || state.pressed >= 0)) ReleaseCapture();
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
            std::wstring lines;
            for (size_t i = 0; i < result.size(); ++i) {
                if (result[i] == L'\n' && (i == 0 || result[i - 1] != L'\r')) lines += L'\r';
                lines += result[i];
            }
            SetWindowTextW(state.output, lines.empty() ? L"无法获取识别结果。" : lines.c_str());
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
    const DWMNCRENDERINGPOLICY noSystemFrame = DWMNCRP_DISABLED;
    DwmSetWindowAttribute(state.window, DWMWA_NCRENDERING_POLICY, &noSystemFrame, sizeof(noSystemFrame));
    state.shadow = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                                  L"STATIC", nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, app, nullptr);
    state.output = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                                   0, 0, 0, 0, state.window, nullptr, app, nullptr);
    if (!state.output) return false;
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
    SendMessageW(state.output, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
    SendMessageW(state.output, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(10, 10));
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
    closePicker(false);
    if (state.cancel.h) SetEvent(state.cancel.h);
    if (state.worker.joinable()) state.worker.join();
    state.cancel.close();
    clearGestureRaster();
    state.image.reset();
    state.preview.reset();
    if (state.window) DestroyWindow(state.window);
    if (state.shadow) DestroyWindow(state.shadow);
    state.window = nullptr;
    state.shadow = nullptr;
    state.pickerWindow = nullptr;
}
}
