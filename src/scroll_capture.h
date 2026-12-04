#pragma once
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#include "image_bounds.h"

namespace scroll_capture {
using RowHash = std::array<uint64_t, 3>;
using RowHashes = std::vector<RowHash>;

// Sampling across the row leaves out the scrollbar and its changing thumb.
inline RowHashes hashRows(const DWORD *data, int w, int h) {
    RowHashes rows(h);
    const int inset = w >= 80 ? 18 : 1;
    const int usableWidth = w - 2 * inset;
    for (int y = 0; y < h; ++y) {
        const DWORD *line = data + size_t(y) * w;
        for (int band = 0; band < 3; ++band) {
            uint64_t hash = 14695981039346656037ull;
            const int begin = inset + usableWidth * band / 3;
            const int end = inset + usableWidth * (band + 1) / 3;
            const int step = std::max(1, (end - begin) / 40);
            for (int x = begin; x < end; x += step) {
                hash ^= line[x] & 0x00fcfcfc;
                hash *= 1099511628211ull;
            }
            rows[y][band] = hash;
        }
    }
    return rows;
}

inline bool sameRow(const RowHash &a, const RowHash &b) {
    return int(a[0] == b[0]) + int(a[1] == b[1]) + int(a[2] == b[2]) >= 2;
}

struct Match { int advance{}, seam{}, score{}; };

inline Match matchDown(const RowHashes &before, const RowHashes &after) {
    const int h = int(before.size());
    const int limit = h - std::max(12, h / 6);
    int bestShift = 0, bestScore = 0;
    for (int shift = 1; shift <= limit; ++shift) {
        const int overlap = h - shift, step = std::max(1, overlap / 128);
        int evidence = 0, matches = 0, exact = 0, samples = 0;
        for (int row = 0; row < overlap; row += step) {
            ++samples;
            if (!sameRow(before[row + shift], after[row])) continue;
            ++matches;
            exact += before[row + shift] == after[row];
            if (row > 0 && !sameRow(after[row - 1], after[row]) && !sameRow(before[row], after[row]))
                ++evidence;
        }
        if (evidence < 3 || matches * 5 < samples * 2) continue;
        const int score = (1200 * evidence + 200 * matches + 50 * exact) / samples;
        if (score > bestScore) {
            bestScore = score;
            bestShift = shift;
        }
    }
    if (!bestShift) return {};
    // Prefer a seam inside a consecutive run of matching rows, away from fixed headers and footers.
    int bestLength = 0, seam = 0, start = 0;
    const int overlap = h - bestShift;
    for (int row = 0; row <= overlap; ++row) {
        if (row < overlap && sameRow(before[row + bestShift], after[row])) continue;
        if (row - start > bestLength) {
            bestLength = row - start;
            seam = start + bestLength / 2;
        }
        start = row + 1;
    }
    return bestLength >= 6 ? Match{bestShift, seam, bestScore} : Match{};
}

enum class Result { Waiting, Same, Added, Gap, Limit };

struct Session {
    RECT area{};
    HDC dc{};
    HBITMAP surface{};
    HGDIOBJ previous{};
    DWORD *frame{};
    int w{}, h{}, total{};
    std::vector<DWORD> image;
    RowHashes accepted, preceding;
    bool rejected{};

    void reset() {
        if (previous) SelectObject(dc, previous);
        if (surface) DeleteObject(surface);
        if (dc) DeleteDC(dc);
        *this = {};
    }

    bool start(RECT bounds) {
        area = bounds;
        w = bounds.right - bounds.left;
        h = bounds.bottom - bounds.top;
        const DWORD bytes = image_bounds::pixelBytes(w, h);
        if (!bytes || w < 24 || h < 32) return false;
        HDC screen = GetDC(nullptr);
        if (!screen) return false;
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, bytes};
        dc = CreateCompatibleDC(screen);
        void *data = nullptr;
        surface = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        ReleaseDC(nullptr, screen);
        if (!dc || !surface || !data) return false;
        previous = SelectObject(dc, surface);
        frame = static_cast<DWORD *>(data);
        return previous != nullptr;
    }

    Result addFrame(const DWORD *data, bool final = false) {
        try {
            auto rows = hashRows(data, w, h);
            if (image.empty()) {
                image.assign(data, data + size_t(w) * h);
                accepted = std::move(rows);
                total = h;
                return Result::Same;
            }
            const bool changed = rows != preceding;
            if (std::equal(rows.begin(), rows.end(), accepted.begin(), sameRow)) return Result::Same;
            if (changed) {
                preceding = rows;
                rejected = false;
            } else if (rejected) {
                return Result::Gap;
            }
            const auto match = matchDown(accepted, rows);
            const auto reverse = match.advance ? matchDown(rows, accepted) : Match{};
            if (!match.advance || reverse.score >= match.score) {
                rejected = true;
                return changed && !final ? Result::Waiting : Result::Gap;
            }
            if (!image_bounds::pixelBytes(w, total + match.advance)) return Result::Limit;
            const int destination = total - h + match.advance + match.seam;
            const size_t required = size_t(w) * (total + match.advance);
            if (required > image.capacity()) {
                const size_t maxPixels = image_bounds::pixelBytes(1, 64 * 1024 * 1024) / sizeof(DWORD);
                image.reserve(std::min(maxPixels, std::max(required, image.capacity() + image.capacity() / 2)));
            }
            image.resize(required);
            memcpy(image.data() + size_t(destination) * w, data + size_t(match.seam) * w,
                   size_t(h - match.seam) * w * sizeof(DWORD));
            total += match.advance;
            accepted = std::move(rows);
            return Result::Added;
        } catch (...) {
            return Result::Limit;
        }
    }

    Result sample(bool final = false) {
        HDC screen = GetDC(nullptr);
        if (!screen) return Result::Gap;
        const BOOL copied = BitBlt(dc, 0, 0, w, h, screen, area.left, area.top, SRCCOPY | CAPTUREBLT);
        ReleaseDC(nullptr, screen);
        if (!copied) return Result::Gap;
        GdiFlush();
        return addFrame(frame, final);
    }

    HGLOBAL exportDib() const {
        if (image.empty()) return nullptr;
        const DWORD bytes = image_bounds::pixelBytes(w, total);
        HGLOBAL dib = GlobalAlloc(GHND, sizeof(BITMAPINFOHEADER) + size_t(bytes));
        if (!dib) return nullptr;
        auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
        if (!header) { GlobalFree(dib); return nullptr; }
        *header = {sizeof(*header), w, total, 1, 32, BI_RGB, bytes};
        auto target = reinterpret_cast<DWORD *>(header + 1);
        for (int y = 0; y < total; ++y) {
            const auto row = image.data() + size_t(y) * w;
            auto destination = target + size_t(total - 1 - y) * w;
            for (int x = 0; x < w; ++x) destination[x] = row[x] | 0xff000000;
        }
        GlobalUnlock(dib);
        return dib;
    }
};
}
