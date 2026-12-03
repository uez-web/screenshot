#pragma once
#include <windows.h>
#include <cstdint>

namespace image_bounds {
// Limit each 32-bit pixel buffer to 256 MiB, including on multi-monitor desktops.
inline DWORD pixelBytes(LONG width, LONG height) {
    if (width <= 0 || height <= 0)
        return 0;
    auto count = uint64_t(width) * uint64_t(height);
    return count <= 64ull * 1024 * 1024 ? DWORD(count * 4) : 0;
}
inline DWORD dibBytes(const BITMAPINFOHEADER &h) {
    DWORD pixels = pixelBytes(h.biWidth, h.biHeight);
    if (!pixels || h.biSize != sizeof(h) || h.biPlanes != 1 || h.biBitCount != 32 ||
        h.biCompression != BI_RGB || h.biClrUsed || (h.biSizeImage && h.biSizeImage != pixels))
        return 0;
    return DWORD(sizeof(h)) + pixels;
}
}
