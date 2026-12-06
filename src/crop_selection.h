#pragma once

namespace image_editor {
enum class CropRatio { Free, Square, Rectangle };
enum CropEdge { CropNone = 0, CropLeft = 1, CropTop = 2, CropRight = 4, CropBottom = 8, CropMove = 16 };

inline SIZE cropRatioUnits(CropRatio ratio, bool portrait) {
    if (ratio == CropRatio::Square) return {1, 1};
    if (ratio == CropRatio::Rectangle) return portrait ? SIZE{3, 4} : SIZE{4, 3};
    return {};
}

inline RECT centerCrop(RECT available, SIZE units) {
    if (!units.cx) return available;
    const LONG count = std::min((available.right - available.left) / units.cx,
                                (available.bottom - available.top) / units.cy);
    if (!count) return {};
    const LONG w = count * units.cx, h = count * units.cy;
    const LONG x = (available.left + available.right - w) / 2;
    const LONG y = (available.top + available.bottom - h) / 2;
    return {x, y, x + w, y + h};
}

inline RECT rotateCropClockwise(RECT rect, LONG imageHeight) {
    return {imageHeight - rect.bottom, rect.left, imageHeight - rect.top, rect.right};
}

inline RECT resizeCrop(RECT start, int edges, POINT delta, SIZE image, SIZE units) {
    if (edges == CropMove) {
        OffsetRect(&start, std::clamp(delta.x, -start.left, image.cx - start.right),
                   std::clamp(delta.y, -start.top, image.cy - start.bottom));
        return start;
    }
    RECT next = start;
    if (edges & CropLeft) next.left = std::clamp(start.left + delta.x, 0L, start.right - 1);
    if (edges & CropRight) next.right = std::clamp(start.right + delta.x, start.left + 1, image.cx);
    if (edges & CropTop) next.top = std::clamp(start.top + delta.y, 0L, start.bottom - 1);
    if (edges & CropBottom) next.bottom = std::clamp(start.bottom + delta.y, start.top + 1, image.cy);
    if (!units.cx) return next;

    const bool horizontal = (edges & (CropLeft | CropRight)) != 0;
    const bool vertical = (edges & (CropTop | CropBottom)) != 0;
    const LONG maxWidth = edges & CropLeft ? start.right : edges & CropRight ? image.cx - start.left : image.cx;
    const LONG maxHeight = edges & CropTop ? start.bottom : edges & CropBottom ? image.cy - start.top : image.cy;
    const LONG limit = std::min(maxWidth / units.cx, maxHeight / units.cy);
    if (limit < 1) return start;
    const double desiredWidth = double(next.right - next.left) / units.cx;
    const double desiredHeight = double(next.bottom - next.top) / units.cy;
    const double desired = horizontal && vertical ?
        (desiredWidth * units.cx * units.cx + desiredHeight * units.cy * units.cy) /
        (units.cx * units.cx + units.cy * units.cy) : horizontal ? desiredWidth : desiredHeight;
    const LONG count = std::clamp(std::lround(desired), 1L, limit);
    const LONG w = count * units.cx, h = count * units.cy;
    const LONG x = edges & CropLeft ? start.right - w : edges & CropRight ? start.left :
                   std::clamp((start.left + start.right - w) / 2, 0L, image.cx - w);
    const LONG y = edges & CropTop ? start.bottom - h : edges & CropBottom ? start.top :
                   std::clamp((start.top + start.bottom - h) / 2, 0L, image.cy - h);
    return {x, y, x + w, y + h};
}
}
