#pragma once

namespace theme {
constexpr COLORREF primary = RGB(8, 23, 46);
constexpr COLORREF background = RGB(253, 252, 252);
constexpr COLORREF canvasBackground = RGB(245, 245, 246);
constexpr COLORREF gray(BYTE value) { return RGB(value, value, value); }
constexpr COLORREF black = gray(15);
constexpr COLORREF surface = gray(35);
constexpr COLORREF disabled = gray(106);
constexpr COLORREF muted = gray(183);
constexpr COLORREF body = gray(223);
constexpr COLORREF white = gray(250);
}
