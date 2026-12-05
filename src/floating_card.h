#pragma once

namespace floating_card {
inline constexpr int radius = 10;
inline constexpr int shadowInset = 20;
inline constexpr BYTE surfaceShade = 37;
inline constexpr BYTE hoverShade = 67;

inline void fillRounded(Gdiplus::Graphics &graphics, const Gdiplus::Brush &brush,
                        float x, float y, float w, float h, float corner) {
    const float d = 2 * corner;
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    graphics.FillPath(&brush, &path);
}

inline DWORD shadowAlpha(float x, float y, SIZE body, float corner = radius) {
    auto layer = [&](float spread, float drop, float maximum) {
        float dx = std::max(0.f, std::abs(x - body.cx / 2.f) - body.cx / 2.f + corner);
        float dy = std::max(0.f, std::abs(y - body.cy / 2.f - drop) - body.cy / 2.f + corner);
        float distance = std::max(0.f, std::hypot(dx, dy) - corner);
        float coverage = std::max(0.f, 1.f - distance / spread);
        return maximum * coverage * coverage;
    };
    float outer = layer(19, 1, 64), contact = layer(11, 4, 62);
    return DWORD(std::lround(contact + outer * (1.f - contact / 255.f)));
}

template <typename Painter>
bool update(HWND wnd, POINT position, SIZE body, Painter paintContent,
            Gdiplus::Color background = Gdiplus::Color(surfaceShade, surfaceShade, surfaceShade),
            bool shadow = true, float corner = radius) {
    SIZE size{body.cx + 2 * shadowInset, body.cy + 2 * shadowInset};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    void *storage = nullptr;
    HBITMAP surfaceBitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
    HDC memory = CreateCompatibleDC(nullptr);
    auto previous = memory && surfaceBitmap ? SelectObject(memory, surfaceBitmap) : nullptr;
    bool updated = false;
    if (previous && storage) {
        auto buffer = static_cast<DWORD *>(storage);
        if (shadow) {
            for (int y = 0; y < size.cy; ++y)
                for (int x = 0; x < size.cx; ++x)
                    buffer[size_t(y) * size.cx + x] = shadowAlpha(x - shadowInset + 0.5f,
                                                                 y - shadowInset + 0.5f, body, corner) << 24;
        } else {
            std::fill_n(buffer, size_t(size.cx) * size.cy, DWORD{});
        }
        {
            Gdiplus::Bitmap surface(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB,
                                    static_cast<BYTE *>(storage));
            Gdiplus::Graphics graphics(&surface);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.TranslateTransform(shadowInset, shadowInset);
            if (background.GetA()) {
                Gdiplus::SolidBrush card(background);
                fillRounded(graphics, card, 0, 0, float(body.cx), float(body.cy), corner);
            }
            paintContent(graphics);
            graphics.Flush(Gdiplus::FlushIntentionSync);
        }
        POINT source{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        updated = UpdateLayeredWindow(wnd, nullptr, &position, &size, memory, &source, 0, &blend, ULW_ALPHA) != 0;
        SelectObject(memory, previous);
    }
    if (surfaceBitmap) DeleteObject(surfaceBitmap);
    if (memory) DeleteDC(memory);
    return updated;
}
}
