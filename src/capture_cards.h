#pragma once
#include "ui_button.h"

namespace capture_cards {
enum class Motion { None, Entering, Leaving };

struct Card {
    HWND window{};
    HWND shadow{};
    SIZE shadowSize{};
    HGLOBAL image{};
    HMONITOR monitor{};
    SIZE source{};
    SIZE renderedSize{};
    SIZE blurredSize{};
    std::vector<DWORD> blurredPreview;
    bool pinned{};
    bool manuallyPositioned{};
    bool movingPin{};
    double pinScale{};
    bool hovered{};
    int hotButton{-1};
    int pressedButton{-1};
    int feedbackButton{-1};
    ULONGLONG feedbackStart{};
    bool dragArmed{};
    POINT dragOrigin{};
    POINT screenDragOrigin{};
    RECT layout{};
    Motion motion{};
    RECT entryOrigin{};
    ULONGLONG motionStart{};
    std::unique_ptr<Gdiplus::Bitmap> dockPreview;
    RECT flightBounds{};
    bool incomingToDock{};
    ~Card() { if (image) GlobalFree(image); }
};

inline std::vector<std::shared_ptr<Card>> cards;
inline void (*editDocument)(Card &){};
inline std::unordered_map<HMONITOR, size_t> previewOffset;
inline constexpr wchar_t className[] = L"VeilShotCaptureCard";
inline constexpr int margin = 16;
inline constexpr int gap = 16;
inline constexpr int minHeight = 80;
inline constexpr int previewWidth = 270;
inline constexpr int pinnedWidth = 500;
inline constexpr int pinnedMaxHeight = 343;
inline constexpr int shadowMargin = 19;
inline constexpr int cardRadius = 10;
inline constexpr UINT_PTR motionTimer = 1;
inline constexpr UINT_PTR feedbackTimer = 2;
inline constexpr UINT_PTR pinDragTimer = 3;
inline constexpr UINT_PTR incomingDockTimer = 4;
inline constexpr int feedbackPulseMs = 260;
inline constexpr int feedbackHoldMs = 1150;
inline constexpr int enterMs = 340;
inline constexpr int leaveMs = 290;
inline constexpr int dockSize = 38;
inline constexpr wchar_t collapseLabel[] = L"Collapse";
inline constexpr int collapseIconWidth = 16;
inline constexpr int collapseIconGap = 6;
inline constexpr int dockGap = 8;
inline constexpr int dockFlightMs = 310;
inline constexpr UINT_PTR dockTimer = 1;
inline constexpr UINT_PTR dockHoverTimer = 2;
inline constexpr int dockHoverMs = 170;
inline constexpr wchar_t dockClass[] = L"VeilShotCaptureDock";

enum class DockEdge { Left, Right, Top, Bottom };
struct DockAnchor {
    RECT bounds{}, work{};
    DockEdge edge{};
};

struct Dock {
    HMONITOR monitor{};
    HWND window{};
    DockAnchor anchor{};
    RECT controlBounds{};
    RECT hoverFrom{}, hoverTo{};
    POINT press{}, grab{};
    bool collapsed{true}, animating{}, dragging{}, pressed{}, hovered{};
    ULONGLONG started{};
    ULONGLONG hoverStarted{};
};
inline std::unordered_map<HMONITOR, Dock> docks;
inline std::wstring dragDirectory;
inline std::vector<std::wstring> droppedFiles;
inline unsigned dragSequence{};

class ImageDropSource final : public IDropSource {
    ULONG references = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **result) override {
        if (!result) return E_POINTER;
        *result = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDropSource)) return E_NOINTERFACE;
        *result = static_cast<IDropSource *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override {
        auto remaining = --references;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override {
        if (escape) return DRAGDROP_S_CANCEL;
        return keys & MK_LBUTTON ? S_OK : DRAGDROP_S_DROP;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

inline bool prepareDragDirectory() {
    if (!dragDirectory.empty()) return true;
    wchar_t temporary[MAX_PATH]{}, suffix[40]{};
    GUID guid{};
    DWORD length = GetTempPathW(ARRAYSIZE(temporary), temporary);
    if (!length || length >= ARRAYSIZE(temporary) ||
        FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, suffix, ARRAYSIZE(suffix))) return false;
    auto path = std::wstring(temporary) + L"VeilShot-" + suffix;
    if (!CreateDirectoryW(path.c_str(), nullptr)) return false;
    dragDirectory = std::move(path);
    return true;
}

inline HRESULT fileDropData(const wchar_t *path, IDataObject **data) {
    PIDLIST_ABSOLUTE item = nullptr;
    HRESULT result = SHParseDisplayName(path, nullptr, &item, 0, nullptr);
    if (SUCCEEDED(result)) {
        PIDLIST_ABSOLUTE folder = ILCloneFull(item);
        if (folder && ILRemoveLastID(folder)) {
            PCUITEMID_CHILD child = ILFindLastID(item);
            result = SHCreateDataObject(folder, 1, &child, nullptr, IID_PPV_ARGS(data));
        } else {
            result = E_FAIL;
        }
        CoTaskMemFree(folder);
    }
    CoTaskMemFree(item);
    return result;
}

inline HRESULT dragImage(const Card &card) {
    if (!prepareDragDirectory()) return E_FAIL;
    auto path = dragDirectory + L"\\VeilShot-" + std::to_wstring(++dragSequence) + L".png";
    if (!savePng(card.image, path.c_str())) return E_FAIL;

    IDataObject *data = nullptr;
    HRESULT result = fileDropData(path.c_str(), &data);
    if (SUCCEEDED(result)) {
        // Confirm the destination can request a regular file attachment.
        FORMATETC files{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        result = data->QueryGetData(&files);
    }
    DWORD effect = DROPEFFECT_NONE;
    if (SUCCEEDED(result)) {
        auto source = new (std::nothrow) ImageDropSource;
        result = source ? DoDragDrop(data, source, DROPEFFECT_COPY, &effect) : E_OUTOFMEMORY;
        if (source) source->Release();
    }
    if (data) data->Release();
    if (result == DRAGDROP_S_DROP && (effect & DROPEFFECT_COPY))
        droppedFiles.push_back(std::move(path));
    else
        DeleteFileW(path.c_str());
    return result;
}

inline RECT workArea(HMONITOR monitor) {
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    return info.rcWork;
}

inline void updateShadow(Card &card, int x, int y, int w, int h, bool raise) {
    if (!card.shadow) return;
    SIZE size{w + 2 * shadowMargin, h + 2 * shadowMargin};
    x -= shadowMargin;
    y -= shadowMargin - 2;
    if (size.cx != card.shadowSize.cx || size.cy != card.shadowSize.cy) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
        HDC dc = CreateCompatibleDC(nullptr);
        void *storage = nullptr;
        HBITMAP surface = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
        auto previous = dc && surface ? SelectObject(dc, surface) : nullptr;
        if (previous && storage) {
            auto alphaPixels = static_cast<DWORD *>(storage);
            constexpr int radius = cardRadius;
            constexpr float peakAlpha = 48.0f;
            for (int row = 0; row < size.cy; ++row) {
                int dy = std::max(0, std::abs(row - int(size.cy / 2)) - h / 2 + radius);
                for (int col = 0; col < size.cx; ++col) {
                    int dx = std::max(0, std::abs(col - int(size.cx / 2)) - w / 2 + radius);
                    float distance = std::max(0.0f, std::sqrt(float(dx * dx + dy * dy)) - radius);
                    float opacity = std::max(0.0f, 1.0f - distance / shadowMargin);
                    alphaPixels[size_t(row) * size.cx + col] = DWORD(peakAlpha * opacity * opacity) << 24;
                }
            }
            POINT source{};
            POINT position{x, y};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            if (UpdateLayeredWindow(card.shadow, nullptr, &position, &size, dc, &source, 0, &blend, ULW_ALPHA))
                card.shadowSize = size;
            SelectObject(dc, previous);
        }
        if (surface) DeleteObject(surface);
        if (dc) DeleteDC(dc);
    }
    if (card.shadowSize.cx == size.cx && card.shadowSize.cy == size.cy) {
        SetWindowPos(card.shadow, HWND_TOPMOST, x, y, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW | (raise ? 0 : SWP_NOZORDER));
    }
}

inline double motionProgress(Motion motion, double t) {
    if (motion == Motion::Entering) {
        double q = t - 1.0;
        return 1.0 + 1.55 * q * q * q + 0.55 * q * q;
    }
    return t * t * (1.9 * t - 0.9);
}

inline void clipAtScreenEdge(HWND wnd, int w, int h, int left, int right) {
    if (left <= 0 && right >= w) {
        RECT existing{};
        if (GetWindowRgnBox(wnd, &existing) != ERROR) SetWindowRgn(wnd, nullptr, TRUE);
        return;
    }
    int start = std::clamp(left, 0, w);
    int end = std::clamp(right, start, w);
    HRGN bounds = CreateRectRgn(start, 0, end, h);
    if (bounds && !SetWindowRgn(wnd, bounds, TRUE)) DeleteObject(bounds);
}

inline void render(Card &card, HDC dc, RECT r, POINT *position = nullptr, BYTE opacity = 255);
inline LRESULT CALLBACK dockProcedure(HWND wnd, UINT msg, WPARAM key, LPARAM value);

inline Dock &getDock(HMONITOR monitor, HWND parent) {
    auto &dock = docks[monitor];
    dock.monitor = monitor;
    if (!dock.window)
        dock.window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                     dockClass, app_language::tr(L"Collapse screenshots"), WS_POPUP, 0, 0, 0, 0, parent, nullptr,
                                     GetModuleHandleW(nullptr), &dock);
    return dock;
}

inline void hideCard(Card &card) {
    if (card.hovered) card.renderedSize = {};
    card.hovered = false;
    card.hotButton = -1;
    ShowWindow(card.window, SW_HIDE);
    if (card.shadow) ShowWindow(card.shadow, SW_HIDE);
}

inline void paintDock(Dock &dock, RECT bounds);
inline DockAnchor snapDock(RECT bounds);
inline RECT dockIconBounds(const Dock &dock, bool revealed);

inline void place(Card &card, bool raise = true) {
    RECT r = card.layout;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    int x = r.left, y = r.top;
    RECT area = workArea(card.monitor);
    bool moving = card.motion != Motion::None;
    if (moving) {
        int duration = card.motion == Motion::Entering ? enterMs : leaveMs;
        double t = std::min(1.0, double(GetTickCount64() - card.motionStart) / duration);
        double progress = motionProgress(card.motion, t);
        if (card.motion == Motion::Entering && !IsRectEmpty(&card.entryOrigin)) {
            const auto &origin = card.entryOrigin;
            const int startX = (origin.left + origin.right - w) / 2;
            const int startY = (origin.top + origin.bottom - h) / 2;
            x += int(std::lround((startX - x) * (1.0 - progress)));
            y += int(std::lround((startY - y) * (1.0 - progress)));
        } else {
            int distance = card.pinned && card.manuallyPositioned
                               ? std::max(w, int(area.right - r.left)) + shadowMargin
                               : w + margin + shadowMargin;
            int offset = int(std::lround(distance * (card.motion == Motion::Entering ? 1.0 - progress : progress)));
            x += card.pinned ? offset : -offset;
        }
    }
    if (card.renderedSize.cx != w || card.renderedSize.cy != h) {
        POINT destination{x, y};
        render(card, nullptr, {0, 0, w, h}, &destination);
    }
    updateShadow(card, x, y, w, h, raise);
    SetWindowPos(card.window, HWND_TOPMOST, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW | (raise ? 0 : SWP_NOZORDER));
    clipAtScreenEdge(card.window, w, h, moving && !card.pinned ? area.left - x : 0,
                     moving && card.pinned ? area.right - x : w);
    if (card.shadow) {
        int shadowWidth = w + 2 * shadowMargin;
        int shadowX = x - shadowMargin;
        clipAtScreenEdge(card.shadow, shadowWidth, h + 2 * shadowMargin,
                         moving && !card.pinned ? area.left - shadowX : 0,
                         moving && card.pinned ? area.right - shadowX : shadowWidth);
    }
}

inline void raisePinnedCards() {
    for (bool positioned : {false, true}) {
        for (const auto &card : cards) {
            if (!card->pinned || card->manuallyPositioned != positioned || !IsWindowVisible(card->window))
                continue;
            constexpr UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
            if (card->shadow) SetWindowPos(card->shadow, HWND_TOPMOST, 0, 0, 0, 0, flags);
            SetWindowPos(card->window, HWND_TOPMOST, 0, 0, 0, 0, flags);
        }
    }
}

inline bool startMotion(Card &card, Motion motion) {
    if (!SetTimer(card.window, motionTimer, USER_TIMER_MINIMUM, nullptr)) return false;
    card.motion = motion;
    card.motionStart = GetTickCount64();
    return true;
}

inline void arrange(HMONITOR monitor, bool prepareExpansion = false, int scrollStep = 0) {
    RECT area = workArea(monitor);
    int available = area.bottom - area.top - 2 * margin;
    int availableWidth = area.right - area.left - 2 * margin;
    if (availableWidth < 1 || available < 1) return;
    std::vector<Card *> left, right;
    for (const auto &card : cards)
        if (card->monitor == monitor && !card->manuallyPositioned)
            (card->pinned ? right : left).push_back(card.get());

    Dock *dock = nullptr;
    if (!left.empty()) dock = &getDock(monitor, GetWindow(left.front()->window, GW_OWNER));
    else if (auto found = docks.find(monitor); found != docks.end()) dock = &found->second;
    const int reserve = dock && dock->window ? ui_button::textButtonHeight + dockGap : 0;
    const int leftHeight = std::max(1, available - reserve);
    const size_t leftCapacity = size_t(std::max(1, (leftHeight + gap) / (minHeight + gap)));
    size_t maximumOffset = left.size() - std::min(left.size(), leftCapacity);
    size_t offset = std::min(previewOffset[monitor], maximumOffset);
    if (scrollStep) {
        if ((scrollStep > 0 && offset == maximumOffset) || (scrollStep < 0 && offset == 0)) return;
        if (scrollStep > 0) ++offset;
        else --offset;
    }
    previewOffset[monitor] = offset;
    auto column = [&](const std::vector<Card *> &list, bool pinned, size_t start) {
        const int columnHeight = pinned ? available : leftHeight;
        const size_t capacity = size_t(std::max(1, (columnHeight + gap) / (minHeight + gap)));
        size_t end = std::min(list.size(), start + capacity);
        int count = int(end - start);
        if (!count) return;
        int w = std::min(pinned ? pinnedWidth : previewWidth, availableWidth);
        int maxHeight = std::min(pinned ? pinnedMaxHeight : 250, (columnHeight - (count - 1) * gap) / count);
        int y = pinned ? area.top + margin : area.bottom - margin - reserve;
        int x = pinned ? area.right - margin - w : area.left + margin;
        for (size_t i = start; i < end; ++i) {
            Card &card = *list[i];
            int h = std::clamp(MulDiv(w, card.source.cy, card.source.cx), std::min(minHeight, maxHeight), maxHeight);
            int top = pinned ? y : y - h;
            const RECT layout{x, top, x + w, top + h};
            const bool moved = !EqualRect(&card.layout, &layout);
            card.layout = layout;
            if ((pinned || !prepareExpansion) && (!scrollStep || moved || !IsWindowVisible(card.window))) {
                place(card);
                if (!scrollStep) InvalidateRect(card.window, nullptr, FALSE);
            }
            y += pinned ? h + gap : -h - gap;
        }
        for (size_t i = 0; i < list.size(); ++i) {
            if (i >= start && i < end) continue;
            Card &card = *list[i];
            card.layout = {};
            if (IsWindowVisible(card.window)) hideCard(card);
        }
    };
    if (!dock || !dock->animating || prepareExpansion) {
        if (dock && dock->window && dock->collapsed && !prepareExpansion) {
            for (auto card : left) {
                card->layout = {};
                if (!card->incomingToDock) hideCard(*card);
            }
        } else {
            column(left, false, maximumOffset - offset);
        }
    }
    if (!scrollStep) column(right, true, 0);
    if (!scrollStep && dock && dock->window && !dock->animating && !prepareExpansion) {
        if (left.empty()) {
            ShowWindow(dock->window, SW_HIDE);
            dock->collapsed = true;
        } else if (!dock->dragging) {
            const LONG bottom = area.bottom - margin;
            const int buttonWidth = ui_button::textButtonWidth(app_language::tr(collapseLabel), Gdiplus::FontStyleRegular) +
                                           collapseIconWidth + collapseIconGap;
            const LONG controlLeft = area.left + margin + (std::min(previewWidth, availableWidth) - buttonWidth) / 2;
            RECT control{controlLeft, bottom - ui_button::textButtonHeight, controlLeft + buttonWidth, bottom};
            if (dock->collapsed && IsRectEmpty(&dock->anchor.bounds))
                dock->anchor = snapDock({area.left, bottom - dockSize, area.left + dockSize, bottom});
            SetWindowTextW(dock->window, dock->collapsed ? app_language::tr(L"Expand screenshots") : app_language::tr(collapseLabel));
            if (!dock->collapsed || !IsWindowVisible(dock->window))
                paintDock(*dock, dock->collapsed ? dockIconBounds(*dock, dock->hovered) : control);
        }
    }
    raisePinnedCards();
}

inline void movePin(Card &card, POINT cursor) {
    if (!card.movingPin) {
        if (std::abs(cursor.x - card.screenDragOrigin.x) < GetSystemMetrics(SM_CXDRAG) &&
            std::abs(cursor.y - card.screenDragOrigin.y) < GetSystemMetrics(SM_CYDRAG)) return;
        KillTimer(card.window, motionTimer);
        card.motion = Motion::None;
        card.manuallyPositioned = card.movingPin = true;
        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
    }
    LONG x = cursor.x - card.dragOrigin.x, y = cursor.y - card.dragOrigin.y;
    if (x == card.layout.left && y == card.layout.top) return;
    OffsetRect(&card.layout, x - card.layout.left, y - card.layout.top);
    place(card, false);
}

inline void keepPinOnScreen(Card &card) {
    RECT area = workArea(card.monitor);
    LONG w = card.layout.right - card.layout.left, h = card.layout.bottom - card.layout.top;
    LONG x = std::clamp(card.layout.left, area.left, std::max(area.left, area.right - w));
    LONG y = std::clamp(card.layout.top, area.top, std::max(area.top, area.bottom - h));
    OffsetRect(&card.layout, x - card.layout.left, y - card.layout.top);
    place(card);
}

inline void finishPinDrag(Card &card) {
    KillTimer(card.window, pinDragTimer);
    card.dragArmed = false;
    if (!card.movingPin) return;
    card.movingPin = false;
    auto previous = card.monitor;
    card.monitor = MonitorFromRect(&card.layout, MONITOR_DEFAULTTONEAREST);
    keepPinOnScreen(card);
    arrange(previous);
}

inline void resizePin(Card &card, POINT cursor, int newWidth, int newHeight, double scale) {
    RECT r = card.layout;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w < 1 || h < 1 || (newWidth == w && newHeight == h && card.pinScale == scale)) return;
    LONG x = cursor.x - MulDiv(cursor.x - r.left, newWidth, w);
    LONG y = cursor.y - MulDiv(cursor.y - r.top, newHeight, h);
    bool wasPositioned = card.manuallyPositioned;
    card.manuallyPositioned = true;
    card.pinScale = scale;
    card.layout = {x, y, x + newWidth, y + newHeight};
    auto entry = std::find_if(cards.begin(), cards.end(), [&](const auto &item) { return item.get() == &card; });
    if (entry != cards.end()) std::rotate(entry, entry + 1, cards.end());
    keepPinOnScreen(card);
    if (newWidth == w && newHeight == h) InvalidateRect(card.window, nullptr, FALSE);
    if (!wasPositioned) arrange(card.monitor);
}

inline void zoomPin(Card &card, POINT cursor, int wheelDelta) {
    if (card.motion != Motion::None || card.dragArmed || !wheelDelta) return;
    RECT area = workArea(card.monitor), r = card.layout;
    int limitW = area.right - area.left, limitH = area.bottom - area.top;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w < 1 || h < 1 || limitW < 1 || limitH < 1) return;
    double current = card.pinScale > 0 ? card.pinScale :
                     std::min(double(w) / card.source.cx, double(h) / card.source.cy);
    double minimum = std::min(1.0, std::min(160.0 / card.source.cx, double(minHeight) / card.source.cy));
    double maximum = std::max({1.0, current, std::min(double(limitW) / card.source.cx,
                                                      double(limitH) / card.source.cy)});
    double scale = std::clamp(current * std::pow(1.14, double(wheelDelta) / WHEEL_DELTA), minimum, maximum);
    double factor = scale / current;
    int newW = int(std::lround(std::max(w * factor, card.source.cx * scale)));
    int newH = int(std::lround(std::max(h * factor, card.source.cy * scale)));
    resizePin(card, cursor, std::clamp(newW, std::min(160, limitW), limitW),
              std::clamp(newH, std::min(minHeight, limitH), limitH), scale);
}

inline void resetPinZoom(Card &card) {
    RECT area = workArea(card.monitor), r = card.layout;
    LONG limitW = area.right - area.left, limitH = area.bottom - area.top;
    if (card.motion != Motion::None || limitW < 1 || limitH < 1) return;
    resizePin(card, {(r.left + r.right) / 2, (r.top + r.bottom) / 2},
              std::clamp(card.source.cx, std::min(160L, limitW), limitW),
              std::clamp(card.source.cy, std::min(LONG(minHeight), limitH), limitH), 1.0);
}

inline void close(Card &card) {
    auto monitor = card.monitor;
    DestroyWindow(card.window);
    if (card.shadow) DestroyWindow(card.shadow);
    auto entry = std::find_if(cards.begin(), cards.end(), [&](const auto &item) { return item.get() == &card; });
    if (entry != cards.end()) cards.erase(entry);
    arrange(monitor);
}

inline void requestClose(Card &card) {
    if (card.motion == Motion::Leaving) return;
    if (!IsWindowVisible(card.window) || !startMotion(card, Motion::Leaving)) {
        close(card);
        return;
    }
    card.hovered = false;
    InvalidateRect(card.window, nullptr, FALSE);
}

inline void pin(Card &card) {
    if (!card.pinned) {
        RECT area = workArea(card.monitor);
        int count = 1;
        for (const auto &item : cards)
            if (item->pinned && !item->manuallyPositioned && item->monitor == card.monitor) ++count;
        if (count * minHeight + (count - 1) * gap + 2 * margin > area.bottom - area.top) {
            toast::show(card.window, app_language::tr(L"The pinned column is full. Close a pinned screenshot and try again."), toast::Kind::Error);
            return;
        }
    }
    card.pinned = !card.pinned;
    card.manuallyPositioned = false;
    card.pinScale = 0;
    KillTimer(card.window, motionTimer);
    card.motion = Motion::None;
    startMotion(card, Motion::Entering);
    card.hovered = false;
    auto entry = std::find_if(cards.begin(), cards.end(), [&](const auto &item) { return item.get() == &card; });
    if (entry != cards.end()) std::rotate(entry, entry + 1, cards.end());
    if (!card.pinned) previewOffset[card.monitor] = 0;
    arrange(card.monitor);
    InvalidateRect(card.window, nullptr, FALSE);
}

inline bool copyImage(HGLOBAL image, HWND clipboardOwner) {
    SIZE_T size = GlobalSize(image);
    if (!size) return false;
    HGLOBAL duplicate = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!duplicate) return false;
    const void *src = GlobalLock(image);
    void *dst = GlobalLock(duplicate);
    if (src && dst) memcpy(dst, src, size);
    if (dst) GlobalUnlock(duplicate);
    if (src) GlobalUnlock(image);
    bool success = false;
    if (src && dst && OpenClipboard(clipboardOwner)) {
        success = EmptyClipboard() && SetClipboardData(CF_DIB, duplicate);
        CloseClipboard();
    }
    if (!success) GlobalFree(duplicate);
    return success;
}
inline bool copy(const Card &card) { return copyImage(card.image, card.window); }

enum Action { Close, Pin, Edit, Upload, Copy, Save, Zoom, ActionCount };
inline constexpr int cornerSize = 30;
inline constexpr int actionWidth = 84;
inline constexpr int actionHeight = 32;
inline constexpr int actionGap = 6;

inline RECT zoomBadge(RECT r) {
    LONG x = (r.right - 52) / 2;
    return {x, 7, x + 52, 31};
}

inline SIZE fittedPreview(SIZE source, RECT r, double scale = 0.0) {
    if (scale > 0)
        return {std::max(1L, std::lround(source.cx * scale)), std::max(1L, std::lround(source.cy * scale))};
    int w = r.right, h = MulDiv(w, source.cy, source.cx);
    if (h > r.bottom) {
        h = r.bottom;
        w = MulDiv(h, source.cx, source.cy);
    }
    return {std::max(1, w), std::max(1, h)};
}

inline std::wstring zoomLabel(SIZE source, RECT r, double scale = 0.0) {
    SIZE visible = fittedPreview(source, r, scale);
    long percent = scale > 0 ? std::lround(scale * 100) :
                   std::min(MulDiv(visible.cx, 100, source.cx), MulDiv(visible.cy, 100, source.cy));
    return percent ? std::to_wstring(percent) + L"%" : L"<1%";
}

inline RECT button(Action action, RECT r) {
    if (action == Zoom) return zoomBadge(r);
    constexpr int edge = 7;
    int x = edge, y = edge;
    if (action == Pin || action == Upload) x = r.right - edge - cornerSize;
    if (action == Edit || action == Upload) y = r.bottom - edge - cornerSize;
    if (action == Copy || action == Save) {
        x = (r.right - actionWidth) / 2;
        y = (r.bottom - 2 * actionHeight - actionGap) / 2;
        if (action == Save) y += actionHeight + actionGap;
        return {x, y, x + actionWidth, y + actionHeight};
    }
    return {x, y, x + cornerSize, y + cornerSize};
}

inline int hitButton(const Card &card, RECT layout, POINT point) {
    for (int i = 0; i < ActionCount; ++i) {
        if (card.pinned ? (i != Close && i != Pin && i != Zoom) : i == Zoom) continue;
        auto bounds = button(static_cast<Action>(i), layout);
        if (PtInRect(&bounds, point)) return i;
    }
    return -1;
}

inline bool enabledButton(int index) {
    return index >= 0 && index != Upload && (index != Edit || editDocument);
}

inline void showFeedback(Card &card, Action action) {
    card.feedbackButton = action;
    card.feedbackStart = GetTickCount64();
    if (!SetTimer(card.window, feedbackTimer, USER_TIMER_MINIMUM, nullptr))
        card.feedbackButton = -1;
    InvalidateRect(card.window, nullptr, FALSE);
}

inline float buttonScale(const Card &card, int index) {
    if (card.pressedButton == index && card.hotButton == index) return 0.94f;
    if (card.feedbackButton != index) return 1.0f;
    double t = std::min(1.0, double(GetTickCount64() - card.feedbackStart) / feedbackPulseMs);
    return float(1.0 + 0.08 * std::sin(3.141592653589793 * t) * (1.0 - t));
}

inline void drawScaledImage(Gdiplus::Graphics &graphics, Gdiplus::Bitmap &image,
                            const Gdiplus::Rect &target) {
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::ImageAttributes edges;
    edges.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
    graphics.DrawImage(&image, target, 0, 0, image.GetWidth(), image.GetHeight(),
                       Gdiplus::UnitPixel, &edges);
}

inline void paintPreview(const Card &card, HDC dc, RECT r) {
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    auto image = static_cast<const BITMAPINFOHEADER *>(GlobalLock(card.image));
    if (image) {
        SIZE visible = fittedPreview(card.source, r, card.pinScale);
        {
            int stride = card.source.cx * 4;
            auto data = reinterpret_cast<const BYTE *>(image + 1) + size_t(card.source.cy - 1) * stride;
            Gdiplus::Bitmap source(card.source.cx, card.source.cy, -stride, PixelFormat32bppARGB,
                                   const_cast<BYTE *>(data));
            Gdiplus::Graphics graphics(dc);
            drawScaledImage(graphics, source, {(r.right - visible.cx) / 2, (r.bottom - visible.cy) / 2,
                                               int(visible.cx), int(visible.cy)});
        }
        GlobalUnlock(card.image);
    }
}

inline void gaussianPass(const DWORD *source, DWORD *dest, int w, int h, bool horizontal, int sampleScale = 1) {
    constexpr int weights[] = {4, 6, 9, 12, 15, 19, 22, 25, 28, 30, 31,
                               30, 28, 25, 22, 19, 15, 12, 9, 6, 4};
    constexpr int kernelRadius = int(ARRAYSIZE(weights) / 2);
    const int radius = kernelRadius / sampleScale;
    int divisor = 0;
    for (int k = -radius; k <= radius; ++k) divisor += weights[kernelRadius + k * sampleScale];
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned red = 0, green = 0, blue = 0;
            for (int k = -radius; k <= radius; ++k) {
                int sx = horizontal ? std::clamp(x + k, 0, w - 1) : x;
                int sy = horizontal ? y : std::clamp(y + k, 0, h - 1);
                DWORD color = source[size_t(sy) * w + sx];
                unsigned weight = weights[kernelRadius + k * sampleScale];
                blue += weight * (color & 255);
                green += weight * ((color >> 8) & 255);
                red += weight * ((color >> 16) & 255);
            }
            dest[size_t(y) * w + x] = ((red + divisor / 2) / divisor << 16) |
                                     ((green + divisor / 2) / divisor << 8) |
                                     ((blue + divisor / 2) / divisor);
        }
    }
}

inline bool paintBlurredPreview(Card &card, HDC dc, RECT r) {
    int w = r.right, h = r.bottom;
    if (w < 1 || h < 1) return false;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    if (card.blurredSize.cx != w || card.blurredSize.cy != h) {
        void *storage = nullptr;
        HDC preview = CreateCompatibleDC(dc);
        HBITMAP dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &storage, nullptr, 0);
        auto old = preview && dib ? SelectObject(preview, dib) : nullptr;
        if (old && storage) {
            paintPreview(card, preview, r);
            GdiFlush();
            std::vector<DWORD> horizontal(size_t(w) * h);
            card.blurredPreview.resize(horizontal.size());
            gaussianPass(static_cast<const DWORD *>(storage), horizontal.data(), w, h, true);
            gaussianPass(horizontal.data(), card.blurredPreview.data(), w, h, false);
            card.blurredSize = {w, h};
            SelectObject(preview, old);
        }
        if (dib) DeleteObject(dib);
        if (preview) DeleteDC(preview);
        if (card.blurredSize.cx != w || card.blurredSize.cy != h) return false;
    }
    return SetDIBitsToDevice(dc, 0, 0, w, h, 0, 0, 0, h, card.blurredPreview.data(),
                            &info, DIB_RGB_COLORS) != 0;
}

enum class RemovalIcon { Close, Delete };

inline void paintButtons(const Card &card, Gdiplus::Graphics &g, RECT r, POINT origin, float sampling,
                         POINT destination = {}, RemovalIcon removal = RemovalIcon::Close) {
    g.ScaleTransform(sampling, sampling);
    g.TranslateTransform(float(destination.x - origin.x), float(destination.y - origin.y));
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    Gdiplus::SolidBrush veil(Gdiplus::Color(166, 15, 15, 15));
    if (!card.pinned) g.FillRectangle(&veil, 0, 0, int(r.right), int(r.bottom));
    Gdiplus::Color light, dark;
    light.SetFromCOLORREF(theme::background);
    dark.SetFromCOLORREF(theme::primary);
    if (card.pinned) {
        const auto label = zoomLabel(card.source, r, card.pinScale);
        ui_button::paintText(g, zoomBadge(r), {dark, light},
                             {card.hotButton == Zoom, card.pressedButton == Zoom}, label.c_str());
    }
    for (int i = 0; i < ActionCount; ++i) {
        if (i == Zoom) continue;
        if (card.pinned && i != Close && i != Pin) continue;
        auto action = static_cast<Action>(i);
        auto b = button(action, r);
        int w = b.right - b.left, h = b.bottom - b.top;
        g.ResetTransform();
        g.ScaleTransform(sampling, sampling);
        float scale = buttonScale(card, i);
        g.TranslateTransform(destination.x + b.left - origin.x + (b.right - b.left) * (1.0f - scale) / 2,
                             destination.y + b.top - origin.y + (b.bottom - b.top) * (1.0f - scale) / 2);
        g.ScaleTransform(scale, scale);
        ui_button::paint(g, {0.0f, 0.0f, float(w), float(h)}, {light, dark},
                         {card.hotButton == i, card.pressedButton == i, enabledButton(i)},
                         [&](Gdiplus::Color color) {
            Gdiplus::SolidBrush ink(color);
            ui_button::IconPen pen(color, 1.6f);
            if (action == Copy || action == Save) {
                const wchar_t *label = action == Save ? app_language::tr(L"Save") : app_language::tr(L"Copy");
                ui_button::buttonLabel(g, label, {0, 0, w, h}, color,
                                       Gdiplus::FontStyleRegular);
                return;
            }
            const float iconInset = (w - 24) / 2.0f;
            g.TranslateTransform(iconInset, iconInset);
            if (action == Close && removal == RemovalIcon::Delete) {
                g.DrawLine(&pen, 6, 8, 18, 8);
                g.DrawLine(&pen, 10, 5, 14, 5);
                const Gdiplus::Point bin[] = {{8, 8}, {9, 18}, {15, 18}, {16, 8}};
                g.DrawLines(&pen, bin, ARRAYSIZE(bin));
                g.DrawLine(&pen, 12, 11, 12, 15);
            } else if (action == Close) {
                ui_button::drawCloseIcon(g, color, 12, 12, ui_button::iconScale);
            } else if (action == Pin) {
                Gdiplus::Point head[] = {{12,6},{18,12},{14,13},{12,16},{8,12},{11,10},{12,6}};
                if (card.pinned) g.FillPolygon(&ink, head, ARRAYSIZE(head));
                g.DrawLines(&pen, head, ARRAYSIZE(head));
                g.DrawLine(&pen, 10, 14, 6, 18);
            } else if (action == Edit) {
                Gdiplus::Point pencil[] = {{7,17},{8,13},{14,7},{17,10},{11,16},{7,17}};
                g.DrawLines(&pen, pencil, ARRAYSIZE(pencil));
            } else {
                Gdiplus::Point arrow[] = {{8,11},{12,7},{16,11}};
                g.DrawLines(&pen, arrow, ARRAYSIZE(arrow));
                g.DrawLine(&pen, 12, 7, 12, 15);
                g.DrawLine(&pen, 7, 17, 17, 17);
            }
        });
    }
}

inline DWORD averageSamples(const DWORD *top, const DWORD *bottom) {
    DWORD redBlue = (top[0] & 0xff00ff) + (top[1] & 0xff00ff) +
                    (bottom[0] & 0xff00ff) + (bottom[1] & 0xff00ff);
    DWORD green = (top[0] & 0xff00) + (top[1] & 0xff00) +
                  (bottom[0] & 0xff00) + (bottom[1] & 0xff00);
    return (((redBlue + 0x020002) >> 2) & 0xff00ff) | (((green + 0x0200) >> 2) & 0xff00);
}

inline void paintSmoothRegion(const Card &card, DWORD *surface, RECT r, RECT region) {
    if (!IntersectRect(&region, &region, &r)) return;
    int w = region.right - region.left, h = region.bottom - region.top;
    DWORD *origin = surface + size_t(region.top) * r.right + region.left;
    int scaledWidth = w * 2, scaledHeight = h * 2;
    std::vector<DWORD> samples(size_t(scaledWidth) * scaledHeight);
    Gdiplus::Bitmap backdrop(w, h, r.right * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE *>(origin));
    Gdiplus::Bitmap oversampled(scaledWidth, scaledHeight, scaledWidth * 4, PixelFormat32bppRGB,
                                reinterpret_cast<BYTE *>(samples.data()));
    {
        Gdiplus::Graphics g(&oversampled);
        drawScaledImage(g, backdrop, {0, 0, scaledWidth, scaledHeight});
        paintButtons(card, g, r, {region.left, region.top}, 2);
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    // Locking the bitmap also synchronizes GDI+ implementations that stage external pixels.
    Gdiplus::Rect area(0, 0, scaledWidth, scaledHeight);
    Gdiplus::BitmapData data{};
    if (oversampled.LockBits(&area, Gdiplus::ImageLockModeRead, PixelFormat32bppRGB, &data) != Gdiplus::Ok)
        return;
    auto source = static_cast<const BYTE *>(data.Scan0);
    for (int y = 0; y < h; ++y) {
        auto top = reinterpret_cast<const DWORD *>(source + ptrdiff_t(2 * y) * data.Stride);
        auto bottom = reinterpret_cast<const DWORD *>(reinterpret_cast<const BYTE *>(top) + data.Stride);
        for (int x = 0; x < w; ++x)
            origin[size_t(y) * r.right + x] = averageSamples(top + 2 * x, bottom + 2 * x);
    }
    oversampled.UnlockBits(&data);
}

inline void paintSmoothOverlay(const Card &card, DWORD *surface, RECT r) {
    if (!card.pinned) {
        paintSmoothRegion(card, surface, r, r);
        return;
    }
    paintSmoothRegion(card, surface, r, button(Close, r));
    paintSmoothRegion(card, surface, r, zoomBadge(r));
    paintSmoothRegion(card, surface, r, button(Pin, r));
}


inline DWORD roundedCornerAlpha(int x, int y, int w, int h, int cornerRadius = cardRadius) {
    int radius = std::min({cornerRadius, w / 2, h / 2});
    int dx = radius - std::min(x, w - 1 - x);
    int dy = radius - std::min(y, h - 1 - y);
    if (dx <= 0 || dy <= 0) return 255;
    double distance = std::hypot(dx - 0.5, dy - 0.5);
    return DWORD(std::lround(255 * std::clamp(radius + 0.5 - distance, 0.0, 1.0)));
}

inline void roundPreview(DWORD *surfacePixels, int w, int h) {
    for (int y = 0; y < h; ++y) {
        auto row = surfacePixels + size_t(y) * w;
        for (int x = 0; x < w; ++x) {
            DWORD alpha = roundedCornerAlpha(x, y, w, h);
            if (alpha == 255) {
                row[x] |= 0xff000000;
                continue;
            }
            DWORD rgb = row[x];
            row[x] = (alpha << 24) | ((((rgb >> 16) & 255) * alpha + 127) / 255 << 16) |
                     ((((rgb >> 8) & 255) * alpha + 127) / 255 << 8) |
                     (((rgb & 255) * alpha + 127) / 255);
        }
    }
}

inline void render(Card &card, HDC dc, RECT r, POINT *position, BYTE opacity) {
    SIZE size{r.right, r.bottom};
    if (size.cx <= 0 || size.cy <= 0) return;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    void *surfacePixels = nullptr;
    HDC buffer = CreateCompatibleDC(dc);
    HBITMAP surface = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &surfacePixels, nullptr, 0);
    auto old = buffer && surface ? SelectObject(buffer, surface) : nullptr;
    if (old && surfacePixels) {
        if (card.dockPreview) {
            Gdiplus::Graphics graphics(buffer);
            graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
            graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            graphics.DrawImage(card.dockPreview.get(), 0, 0, int(size.cx), int(size.cy));
        } else if (card.pinned || !card.hovered || !paintBlurredPreview(card, buffer, r)) {
            paintPreview(card, buffer, r);
        }
        GdiFlush();
        if (card.hovered) paintSmoothOverlay(card, static_cast<DWORD *>(surfacePixels), r);
        roundPreview(static_cast<DWORD *>(surfacePixels), size.cx, size.cy);
        POINT source{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, opacity, AC_SRC_ALPHA};
        if (UpdateLayeredWindow(card.window, nullptr, position, &size, buffer, &source, 0, &blend, ULW_ALPHA))
            card.renderedSize = size;
        SelectObject(buffer, old);
    }
    if (surface) DeleteObject(surface);
    if (buffer) DeleteDC(buffer);
}

inline void moveDockWindow(Dock &dock, RECT bounds) {
    dock.controlBounds = bounds;
    const LONG inset = floating_card::shadowInset;
    const RECT surface{bounds.left - inset, bounds.top - inset, bounds.right + inset, bounds.bottom + inset};
    if ((dock.collapsed || dock.animating) && !dock.dragging) {
        RECT clipped{};
        IntersectRect(&clipped, &surface, &dock.anchor.work);
        OffsetRect(&clipped, -surface.left, -surface.top);
        HRGN region = CreateRectRgnIndirect(&clipped);
        if (region && !SetWindowRgn(dock.window, region, FALSE)) DeleteObject(region);
    } else {
        RECT old{};
        if (GetWindowRgnBox(dock.window, &old) != ERROR) SetWindowRgn(dock.window, nullptr, FALSE);
    }
    SetWindowPos(dock.window, HWND_TOPMOST, surface.left, surface.top, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

inline void paintDock(Dock &dock, RECT bounds) {
    if (!dock.window || IsRectEmpty(&bounds)) return;
    using namespace Gdiplus;
    const HINSTANCE app = GetModuleHandleW(nullptr);
    static const HICON logo = static_cast<HICON>(LoadImageW(app, MAKEINTRESOURCEW(100), IMAGE_ICON, 36, 36, LR_SHARED));
    Color light, dark;
    light.SetFromCOLORREF(theme::background);
    dark.SetFromCOLORREF(theme::primary);
    const bool showLogo = dock.collapsed || dock.animating;
    const POINT origin{bounds.left - floating_card::shadowInset, bounds.top - floating_card::shadowInset};
    const LONG bodyWidth = bounds.right - bounds.left;
    const LONG bodyHeight = bounds.bottom - bounds.top;
    floating_card::update(dock.window, origin, {bodyWidth, bodyHeight}, [&](Graphics &g) {
        if (showLogo) {
            if (logo) {
                Bitmap artwork(logo);
                g.DrawImage(&artwork, 1, 1, 36, 36);
            }
        } else {
            ui_button::paint(g, {0, 0, float(bodyWidth), float(bodyHeight)}, {Color(0, 0, 0, 0), dark},
                             {dock.hovered, dock.pressed}, [&](Color ink) {
                ui_button::IconPen pen(ink, 1.7f);
                constexpr int x = ui_button::textButtonPadding + collapseIconWidth / 2;
                const int y = bodyHeight / 2;
                const Point arrow[] = {{x - 5, y - 4}, {x, y + 1}, {x + 5, y - 4}};
                g.DrawLines(&pen, arrow, ARRAYSIZE(arrow));
                g.DrawLine(&pen, x - 5, y + 5, x + 5, y + 5);
                ui_button::buttonLabel(g, app_language::tr(collapseLabel), {collapseIconWidth + collapseIconGap, 0, bodyWidth, bodyHeight},
                                       ink, FontStyleRegular);
            });
        }
    }, showLogo ? Color(0, 0, 0, 0) : light, !showLogo, bodyHeight / 2.f);
    moveDockWindow(dock, bounds);
}

inline DockAnchor snapDock(RECT bounds) {
    RECT work = workArea(MonitorFromRect(&bounds, MONITOR_DEFAULTTONEAREST));
    const LONG x = std::clamp(bounds.left, work.left, std::max(work.left, work.right - dockSize));
    const LONG y = std::clamp(bounds.top, work.top, std::max(work.top, work.bottom - dockSize));
    const LONG distances[] = {x - work.left, work.right - x - dockSize, y - work.top, work.bottom - y - dockSize};
    const auto edge = std::min_element(std::begin(distances), std::end(distances)) - distances;
    const LONG left = edge == 0 ? work.left : edge == 1 ? work.right - dockSize : x;
    const LONG top = edge == 2 ? work.top : edge == 3 ? work.bottom - dockSize : y;
    return {{left, top, left + dockSize, top + dockSize}, work, static_cast<DockEdge>(edge)};
}

inline RECT dockIconBounds(const Dock &dock, bool revealed) {
    RECT bounds = dock.anchor.bounds;
    if (!revealed) {
        switch (dock.anchor.edge) {
        case DockEdge::Left: OffsetRect(&bounds, -dockSize / 2, 0); break;
        case DockEdge::Right: OffsetRect(&bounds, dockSize / 2, 0); break;
        case DockEdge::Top: OffsetRect(&bounds, 0, -dockSize / 2); break;
        case DockEdge::Bottom: OffsetRect(&bounds, 0, dockSize / 2); break;
        }
    }
    return bounds;
}

inline bool insideDockHoverArea(const Dock &dock, POINT cursor) {
    // Keep the hover area fixed while the artwork moves underneath the pointer.
    const RECT hidden = dockIconBounds(dock, false);
    const RECT revealed = dock.anchor.bounds;
    RECT area{};
    UnionRect(&area, &hidden, &revealed);
    InflateRect(&area, 4, 4);
    return PtInRect(&area, cursor) != FALSE;
}

inline void animateDockHover(Dock &dock) {
    dock.hoverFrom = dock.controlBounds;
    dock.hoverTo = dockIconBounds(dock, dock.hovered);
    if (EqualRect(&dock.hoverFrom, &dock.hoverTo)) {
        if (dock.hovered) SetTimer(dock.window, dockHoverTimer, 50, nullptr);
        else KillTimer(dock.window, dockHoverTimer);
        return;
    }
    dock.hoverStarted = GetTickCount64();
    if (!SetTimer(dock.window, dockHoverTimer, USER_TIMER_MINIMUM, nullptr))
        moveDockWindow(dock, dock.hoverTo);
}

inline void updateDockHover(Dock &dock, ULONGLONG now) {
    const float remaining = 1.0f - std::min(1.0f, float(now - dock.hoverStarted) / dockHoverMs);
    const float progress = 1.0f - remaining * remaining * remaining;
    RECT next = dock.hoverFrom;
    OffsetRect(&next, std::lround((dock.hoverTo.left - next.left) * progress),
               std::lround((dock.hoverTo.top - next.top) * progress));
    if (!EqualRect(&next, &dock.controlBounds)) moveDockWindow(dock, next);
    if (remaining == 0) {
        if (dock.hovered) SetTimer(dock.window, dockHoverTimer, 50, nullptr);
        else KillTimer(dock.window, dockHoverTimer);
    }
}

inline std::unique_ptr<Gdiplus::Bitmap> snapshotForDock(const Card &card, RECT bounds) {
    auto preview = std::make_unique<Gdiplus::Bitmap>(bounds.right - bounds.left, bounds.bottom - bounds.top,
                                                     PixelFormat32bppRGB);
    if (!preview || preview->GetLastStatus() != Gdiplus::Ok) return {};
    Gdiplus::Graphics graphics(preview.get());
    HDC dc = graphics.GetHDC();
    if (!dc) return {};
    paintPreview(card, dc, {0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top});
    graphics.ReleaseHDC(dc);
    return preview;
}

inline void drawDockFlight(Card &card, RECT icon, float open) {
    const float iconX = (icon.left + icon.right) / 2.f;
    const float iconY = (icon.top + icon.bottom) / 2.f;
    const RECT r = card.flightBounds;
    const float bend = (1 - open) * open;
    const float centerX = iconX + ((r.left + r.right) / 2.f - iconX) * open + 28 * bend;
    const float centerY = iconY + ((r.top + r.bottom) / 2.f - iconY) * open - 20 * bend;
    const float scale = 0.06f + 0.94f * open;
    const int w = std::max(1L, std::lround((r.right - r.left) * scale));
    const int h = std::max(1L, std::lround((r.bottom - r.top) * scale));
    POINT destination{std::lround(centerX - w / 2.f), std::lround(centerY - h / 2.f)};
    const BYTE opacity = BYTE(std::clamp(open * 3.0f, 0.0f, 1.0f) * 255);
    render(card, nullptr, {0, 0, w, h}, &destination, opacity);
    ShowWindow(card.window, SW_SHOWNOACTIVATE);
}

inline void stopIncomingDockFlight(Card &card) {
    KillTimer(card.window, incomingDockTimer);
    card.incomingToDock = false;
    card.dockPreview.reset();
    card.renderedSize = {};
    hideCard(card);
}

inline void updateIncomingDockFlight(Card &card, ULONGLONG now) {
    const auto found = docks.find(card.monitor);
    const float t = std::min(1.f, float(now - card.motionStart) / dockFlightMs);
    if (found == docks.end() || !found->second.collapsed || t >= 1.f) {
        stopIncomingDockFlight(card);
        return;
    }
    auto &dock = found->second;
    RECT visible{};
    if (!IntersectRect(&visible, &dock.controlBounds, &dock.anchor.work)) visible = dock.anchor.bounds;
    drawDockFlight(card, visible, 1.f - t * t * t);
    SetWindowPos(dock.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    raisePinnedCards();
}

inline void startIncomingDockFlight(Card &card, RECT origin) {
    POINT center{};
    if (IsRectEmpty(&origin)) {
        if (!GetCursorPos(&center)) return;
    } else {
        center = {(origin.left + origin.right) / 2, (origin.top + origin.bottom) / 2};
    }
    const RECT work = workArea(card.monitor);
    const SIZE size = fittedPreview(card.source, {0, 0, previewWidth, 220});
    if (size.cx <= 0 || size.cy <= 0) return;
    const LONG left = std::clamp(center.x - size.cx / 2, work.left, std::max(work.left, work.right - size.cx));
    const LONG top = std::clamp(center.y - size.cy / 2, work.top, std::max(work.top, work.bottom - size.cy));
    card.flightBounds = {left, top, left + size.cx, top + size.cy};
    card.dockPreview = snapshotForDock(card, card.flightBounds);
    if (!card.dockPreview) return;
    if (!SetTimer(card.window, incomingDockTimer, USER_TIMER_MINIMUM, nullptr)) {
        card.dockPreview.reset();
        return;
    }
    card.incomingToDock = true;
    card.motionStart = GetTickCount64();
    updateIncomingDockFlight(card, card.motionStart);
}

inline void updateDockFlight(Dock &dock, ULONGLONG now) {
    const auto elapsed = now - dock.started;
    unsigned index = 0;
    bool flying = false;
    const RECT icon = dock.anchor.bounds;
    for (auto &card : cards) {
        if (card->monitor != dock.monitor || !card->dockPreview || card->incomingToDock) continue;
        const auto delay = std::min(index++ * 24U, 144U);
        const float t = std::clamp((float(elapsed) - delay) / dockFlightMs, 0.f, 1.f);
        if (t >= 1) {
            card->dockPreview.reset();
            card->renderedSize = {};
            if (dock.collapsed) hideCard(*card);
            else place(*card, false);
            continue;
        }
        flying = true;
        const float open = dock.collapsed ? 1 - t * t * t : float(motionProgress(Motion::Entering, t));
        drawDockFlight(*card, icon, open);
    }
    if (flying) {
        moveDockWindow(dock, icon);
        raisePinnedCards();
        return;
    }
    KillTimer(dock.window, dockTimer);
    dock.animating = false;
    arrange(dock.monitor);
    if (dock.collapsed) animateDockHover(dock);
}

inline void toggleDock(Dock &dock) {
    if (dock.animating) return;
    const bool collapse = !dock.collapsed;
    if (collapse && IsRectEmpty(&dock.anchor.bounds)) {
        RECT next = dock.controlBounds;
        next.top = next.bottom - dockSize;
        OffsetRect(&next, workArea(dock.monitor).left - next.left, 0);
        dock.anchor = snapDock(next);
    }
    KillTimer(dock.window, dockHoverTimer);
    dock.hovered = false;
    if (!collapse) {
        for (auto &card : cards)
            if (card->monitor == dock.monitor && card->incomingToDock) stopIncomingDockFlight(*card);
        arrange(dock.monitor, true);
    }
    dock.collapsed = collapse;
    dock.animating = true;
    dock.started = GetTickCount64();
    for (auto &card : cards) {
        if (card->monitor != dock.monitor || card->pinned || card->motion == Motion::Leaving ||
            IsRectEmpty(&card->layout) || (collapse && !IsWindowVisible(card->window))) continue;
        RECT bounds = card->layout;
        if (collapse) GetWindowRect(card->window, &bounds);
        card->dockPreview = snapshotForDock(*card, bounds);
        if (!card->dockPreview) continue;
        KillTimer(card->window, motionTimer);
        card->motion = Motion::None;
        card->flightBounds = bounds;
        hideCard(*card);
        SetWindowRgn(card->window, nullptr, FALSE);
    }
    SetWindowTextW(dock.window, collapse ? app_language::tr(L"Expand screenshots") : app_language::tr(collapseLabel));
    paintDock(dock, dock.anchor.bounds);
    if (SetTimer(dock.window, dockTimer, USER_TIMER_MINIMUM, nullptr)) updateDockFlight(dock, dock.started);
    else updateDockFlight(dock, dock.started + dockFlightMs + 144);
}

inline void scrollPreviews(HMONITOR monitor, int delta) {
    const auto dock = docks.find(monitor);
    if (!delta || (dock != docks.end() && (dock->second.collapsed || dock->second.animating))) return;
    arrange(monitor, false, delta);
}

inline LRESULT CALLBACK dockProcedure(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    if (msg == WM_NCCREATE) {
        auto data = reinterpret_cast<CREATESTRUCTW *>(value)->lpCreateParams;
        SetWindowLongPtrW(wnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
    }
    auto dock = reinterpret_cast<Dock *>(GetWindowLongPtrW(wnd, GWLP_USERDATA));
    if (!dock) return DefWindowProcW(wnd, msg, key, value);
    POINT cursor{};
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCHITTEST:
        cursor = {GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        return PtInRect(&dock->controlBounds, cursor) ? HTCLIENT : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (LOWORD(value) != HTCLIENT) break;
        SetCursor(LoadCursorW(nullptr, dock->dragging ? IDC_SIZEALL : IDC_HAND));
        return TRUE;
    case WM_LBUTTONDOWN:
        if (!dock->animating && GetCursorPos(&cursor)) {
            KillTimer(wnd, dockHoverTimer);
            dock->press = cursor;
            dock->grab = {cursor.x - dock->controlBounds.left, cursor.y - dock->controlBounds.top};
            dock->pressed = true;
            SetCapture(wnd);
            if (!dock->collapsed) paintDock(*dock, dock->controlBounds);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (dock->pressed && dock->collapsed && GetCursorPos(&cursor)) {
            dock->dragging = dock->dragging ||
                std::abs(cursor.x - dock->press.x) >= GetSystemMetrics(SM_CXDRAG) ||
                std::abs(cursor.y - dock->press.y) >= GetSystemMetrics(SM_CYDRAG);
            if (dock->dragging) {
                const LONG x = cursor.x - dock->grab.x, y = cursor.y - dock->grab.y;
                moveDockWindow(*dock, {x, y, x + dockSize, y + dockSize});
            }
        } else if (!dock->hovered && !dock->animating) {
            if (dock->collapsed) {
                dock->hovered = true;
                animateDockHover(*dock);
                return 0;
            }
            TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, wnd};
            if (TrackMouseEvent(&event)) {
                dock->hovered = true;
                paintDock(*dock, dock->controlBounds);
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        if (dock->collapsed || dock->animating) return 0;
        dock->hovered = false;
        if (!dock->pressed) paintDock(*dock, dock->controlBounds);
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (dock->pressed) {
            const bool activate = msg == WM_LBUTTONUP && GetCursorPos(&cursor) &&
                                  PtInRect(&dock->controlBounds, cursor);
            dock->pressed = false;
            const bool dragged = dock->dragging;
            dock->dragging = false;
            if (GetCapture() == wnd) ReleaseCapture();
            if (dragged) {
                dock->anchor = snapDock(dock->controlBounds);
                moveDockWindow(*dock, dock->anchor.bounds);
                dock->hovered = GetCursorPos(&cursor) && PtInRect(&dock->anchor.bounds, cursor);
                animateDockHover(*dock);
            } else if (activate) {
                toggleDock(*dock);
            } else if (dock->collapsed) {
                dock->hovered = GetCursorPos(&cursor) && PtInRect(&dock->controlBounds, cursor);
                animateDockHover(*dock);
            } else {
                paintDock(*dock, dock->controlBounds);
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        scrollPreviews(dock->monitor, GET_WHEEL_DELTA_WPARAM(key));
        return 0;
    case WM_TIMER:
        if (key == dockTimer && dock->animating) updateDockFlight(*dock, GetTickCount64());
        if (key == dockHoverTimer && dock->collapsed && !dock->animating && !dock->pressed) {
            if (dock->hovered && GetCursorPos(&cursor) && !insideDockHoverArea(*dock, cursor)) {
                dock->hovered = false;
                animateDockHover(*dock);
            } else {
                updateDockHover(*dock, GetTickCount64());
            }
        }
        return 0;
    }
    return DefWindowProcW(wnd, msg, key, value);
}

inline LRESULT CALLBACK procedure(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    if (msg == WM_NCCREATE) {
        auto card = static_cast<Card *>(reinterpret_cast<CREATESTRUCTW *>(value)->lpCreateParams);
        SetWindowLongPtrW(wnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(card));
    }
    auto card = reinterpret_cast<Card *>(GetWindowLongPtrW(wnd, GWLP_USERDATA));
    if (!card) return DefWindowProcW(wnd, msg, key, value);
    if (card->dockPreview) {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_PAINT) { ValidateRect(wnd, nullptr); return 0; }
    }
    RECT r{};
    GetClientRect(wnd, &r);
    switch (msg) {
    case WM_TIMER:
        if (key == incomingDockTimer) {
            if (card->incomingToDock) updateIncomingDockFlight(*card, GetTickCount64());
            return 0;
        }
        if (key == pinDragTimer) {
            if (card->pinned && card->dragArmed) {
                POINT cursor{};
                if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) && GetCursorPos(&cursor))
                    movePin(*card, cursor);
                else {
                    finishPinDrag(*card);
                    if (GetCapture() == wnd) ReleaseCapture();
                }
            }
            return 0;
        }
        if (key == feedbackTimer) {
            auto elapsed = GetTickCount64() - card->feedbackStart;
            if (elapsed >= feedbackHoldMs) {
                KillTimer(wnd, feedbackTimer);
                card->feedbackButton = -1;
            } else if (elapsed >= feedbackPulseMs) {
                SetTimer(wnd, feedbackTimer, UINT(feedbackHoldMs - elapsed), nullptr);
            }
            if (card->hovered) InvalidateRect(wnd, nullptr, FALSE);
            return 0;
        }
        if (key != motionTimer) break;
        if (card->motion == Motion::Leaving && GetTickCount64() - card->motionStart >= leaveMs) {
            close(*card);
            return 0;
        }
        if (card->motion == Motion::Entering && GetTickCount64() - card->motionStart >= enterMs) {
            card->entryOrigin = {};
            KillTimer(wnd, motionTimer);
            card->motion = Motion::None;
        }
        place(*card, false);
        return 0;
    case WM_SIZE:
        return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR:
        if (card->pinned && LOWORD(value) == HTCLIENT) {
            POINT cursor{};
            if (GetCursorPos(&cursor) && ScreenToClient(wnd, &cursor)) {
                bool overButton = card->hovered && hitButton(*card, r, cursor) >= 0;
                SetCursor(LoadCursorW(nullptr, overButton ? IDC_HAND : IDC_SIZEALL));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN: {
        if (card->motion == Motion::Leaving) return 0;
        POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        int target = card->hovered ? hitButton(*card, r, p) : -1;
        if (target >= 0) {
            if (enabledButton(target)) {
                card->hotButton = card->pressedButton = target;
                SetCapture(wnd);
                InvalidateRect(wnd, nullptr, FALSE);
            }
            return 0;
        }
        card->dragOrigin = p;
        card->dragArmed = true;
        if (card->pinned) {
            card->screenDragOrigin = p;
            ClientToScreen(wnd, &card->screenDragOrigin);
            SetTimer(wnd, pinDragTimer, USER_TIMER_MINIMUM, nullptr);
        }
        SetCapture(wnd);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (card->pinned && card->dragArmed) finishPinDrag(*card);
        card->dragArmed = false;
        if (card->pressedButton >= 0) {
            card->pressedButton = -1;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        if (card->motion == Motion::Leaving) return 0;
        POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        if (card->pinned && card->dragArmed) {
            POINT cursor{};
            if ((key & MK_LBUTTON) && GetCursorPos(&cursor)) movePin(*card, cursor);
            return 0;
        }
        if (card->dragArmed && (key & MK_LBUTTON) &&
            (std::abs(p.x - card->dragOrigin.x) >= GetSystemMetrics(SM_CXDRAG) ||
             std::abs(p.y - card->dragOrigin.y) >= GetSystemMetrics(SM_CYDRAG))) {
            auto entry = std::find_if(cards.begin(), cards.end(),
                                      [card](const auto &item) { return item.get() == card; });
            if (entry == cards.end()) return 0;
            auto active = *entry;
            card->dragArmed = card->hovered = false;
            ReleaseCapture();
            InvalidateRect(wnd, nullptr, FALSE);
            if (FAILED(dragImage(*active)) && IsWindow(wnd))
                toast::show(wnd, app_language::tr(L"Could not drag the screenshot. Try again."), toast::Kind::Error);
            return 0;
        }
        if (!card->hovered) {
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, wnd, 0};
            if (TrackMouseEvent(&tracking)) {
                card->hovered = true;
                InvalidateRect(wnd, nullptr, FALSE);
            }
        }
        int target = hitButton(*card, r, p);
        if (card->hotButton != target) {
            card->hotButton = target;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        card->hovered = false;
        card->hotButton = -1;
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL:
        if (card->pinned) {
            zoomPin(*card, {GET_X_LPARAM(value), GET_Y_LPARAM(value)}, GET_WHEEL_DELTA_WPARAM(key));
        } else {
            scrollPreviews(card->monitor, GET_WHEEL_DELTA_WPARAM(key));
        }
        return 0;
    case WM_LBUTTONUP: {
        if (card->motion == Motion::Leaving) return 0;
        if (card->dragArmed) {
            if (card->pinned) finishPinDrag(*card);
            card->dragArmed = false;
            if (GetCapture() == wnd) ReleaseCapture();
            return 0;
        }
        POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        int pressed = card->pressedButton;
        card->pressedButton = -1;
        if (GetCapture() == wnd) ReleaseCapture();
        if (pressed >= 0) InvalidateRect(wnd, nullptr, FALSE);
        if (enabledButton(pressed) && pressed == hitButton(*card, r, p)) {
            auto action = static_cast<Action>(pressed);
            if (action == Close) requestClose(*card);
            if (action == Pin) pin(*card);
            if (action == Edit && editDocument) editDocument(*card);
            if (action == Zoom) resetPinZoom(*card);
            if (action == Copy) {
                if (copy(*card)) {
                    showFeedback(*card, Copy);
                    toast::show(wnd, app_language::tr(L"Screenshot copied."), toast::Kind::Success);
                }
                else toast::show(wnd, app_language::tr(L"Could not copy the screenshot. Try again."), toast::Kind::Error);
            }
            if (action == Save) {
                auto entry = std::find_if(cards.begin(), cards.end(),
                                          [card](const auto &item) { return item.get() == card; });
                if (entry == cards.end()) return 0;
                auto savedCard = *entry;
                wchar_t path[MAX_PATH] = L"VeilShot.png";
                OPENFILENAMEW dialog{sizeof(dialog)};
                dialog.hwndOwner = wnd;
                dialog.lpstrFilter = (app_language::isChinese() ? L"PNG 图像\0*.png\0" : L"PNG image\0*.png\0");
                dialog.lpstrFile = path;
                dialog.lpstrInitialDir = save_location::initialDirectory();
                dialog.nMaxFile = MAX_PATH;
                dialog.lpstrDefExt = L"png";
                dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (GetSaveFileNameW(&dialog)) {
                    if (!savePng(savedCard->image, path))
                        toast::show(wnd, app_language::tr(L"Could not save the screenshot. Try again."), toast::Kind::Error);
                    else {
                        if (reinterpret_cast<Card *>(GetWindowLongPtrW(wnd, GWLP_USERDATA)) == savedCard.get())
                            showFeedback(*savedCard, Save);
                        toast::show(wnd, app_language::tr(L"Screenshot saved."), toast::Kind::Success);
                    }
                }
            }
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(wnd, &ps);
        render(*card, dc, r);
        EndPaint(wnd, &ps);
        return 0;
    }
    case WM_CLOSE: requestClose(*card); return 0;
    }
    return DefWindowProcW(wnd, msg, key, value);
}

inline bool registerWindow(HINSTANCE app) {
    WNDCLASSW wc{};
    wc.hInstance = app;
    wc.lpszClassName = className;
    wc.lpfnWndProc = procedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc)) return false;
    wc.lpszClassName = dockClass;
    wc.lpfnWndProc = dockProcedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    return RegisterClassW(&wc) != 0;
}

inline bool show(HWND parent, HGLOBAL image, SIZE size, HMONITOR monitor, RECT entryOrigin = {}) {
    auto card = std::make_shared<Card>();
    card->image = image;
    card->source = size;
    card->monitor = monitor;
    if (parent) card->entryOrigin = entryOrigin;
    card->window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, className, L"VeilShot",
                                  WS_POPUP, 0, 0, 0, 0, parent, nullptr, GetModuleHandleW(nullptr), card.get());
    if (!card->window) return false;
    card->shadow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW |
                                   WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                   L"STATIC", nullptr, WS_POPUP, 0, 0, 0, 0, parent, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
    cards.push_back(std::move(card));
    previewOffset[monitor] = 0;
    const auto &dock = getDock(monitor, parent);
    const bool collapsed = dock.window && dock.collapsed;
    if (parent && !collapsed && !dock.animating)
        startMotion(*cards.back(), Motion::Entering);
    arrange(monitor);
    if (collapsed) startIncomingDockFlight(*cards.back(), entryOrigin);
    return true;
}

inline void shutdown() {
    while (!cards.empty()) close(*cards.back());
    for (auto &entry : docks)
        if (entry.second.window) DestroyWindow(entry.second.window);
    docks.clear();
    previewOffset.clear();
    for (const auto &path : droppedFiles) DeleteFileW(path.c_str());
    droppedFiles.clear();
    if (!dragDirectory.empty()) RemoveDirectoryW(dragDirectory.c_str());
    dragDirectory.clear();
}
}
