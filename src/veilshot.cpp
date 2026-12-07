#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <algorithm>
#include <array>
#include <deque>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_set>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <memory>
#include <optional>
#include <cmath>
#include <unordered_map>
#include "translation.h"
#include "theme.h"
#include "toast.h"
#include "translation_panel.h"
#include "scroll_capture.h"

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comctl32.lib")

namespace {
enum Command {
    Region = 1,
    Full,
    Copy,
    Save,
    Mask,
    Undo,
    Redo,
    Cancel,
    Quit,
    Live,
    Freeze,
    Settings,
    Translate,
    Extract,
    ExtractRegion,
    Workbench,
    ScrollRegion
};
enum class Stage { Idle, Selecting, Recognizing, Editing, Redacting, Reading, ScrollSelecting, ScrollReady, Scrolling };
enum class CaptureKind { Region, Full, Text, Workbench, Scroll };
constexpr UINT trayEvent = WM_APP + 1;
HWND owner, overlay, reader;
constexpr UINT showWorkbenchMessage = WM_APP + 18;
NOTIFYICONDATAW tray{};
bool trayVersion4;
HDC snapshot;
HDC frameBuffer;
HBITMAP frameSurface;
constexpr int frameThickness = 2;

constexpr UINT translationDone = WM_APP + 2;
unsigned revision;
translation::Handle cancelEvent;
std::thread translationWorker;
std::mutex resultMutex;
std::wstring workerText;
unsigned workerRevision;
bool workerReady;
bool workerClipboard;
bool workerCompleted;
HGLOBAL pendingClipboardImage;
std::wstring clipboardText;
unsigned clipboardAttempts;
constexpr UINT_PTR translationTimer = 73;
constexpr UINT_PTR clipboardTimer = 74;
constexpr UINT_PTR loadingTimer = 75;
RECT loadingBounds{};

void cancelTranslation() {
    std::lock_guard<std::mutex> lock(resultMutex);
    if (cancelEvent.h) SetEvent(cancelEvent.h);
    std::wstring().swap(workerText);
}
bool translationPending;
RECT selection{};
RECT toolbar(RECT s);
void positionPanel() {
    RECT selected=selection, tools=toolbar(selection);
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN), y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    OffsetRect(&selected,x,y);OffsetRect(&tools,x,y);
    translation_panel::position(selected,tools,false);
}
RECT initialSelection;
int gesture; // 0 selects or draws, 1 moves, 2–9 resize using the eight handles.
HDC mosaicDC;
HBITMAP mosaicBitmap;
BYTE *mosaicPixels;
HBITMAP bitmap;
HGDIOBJ oldBitmap;
BYTE *pixels;
int width, height;
Stage stage = Stage::Idle;
POINT anchor;

bool selectingRegion() {
    return stage == Stage::Selecting || stage == Stage::ScrollSelecting;
}

bool scrollSessionActive() {
    return stage == Stage::ScrollSelecting || stage == Stage::ScrollReady || stage == Stage::Scrolling;
}

bool dragging;
bool regionDrag;
bool extractingSelection;
bool captureForWorkbench;
HWND scrollControls;
HWND scrollMask;
bool scrollMaskPrepared;
HWND scrollPreview;
RECT scrollControlBounds{};
int scrollButtonHover = -1, scrollButtonPressed = -1;
scroll_capture::Session scrolling;
constexpr UINT_PTR scrollTimer = 76;
constexpr UINT scrollSampleInterval = 75;
constexpr BYTE scrollMaskOpacity = 128;
std::vector<DWORD> scrollBackdrop;
SIZE scrollBackdropSize{};
std::vector<RECT> windowTargets;
constexpr int mosaicTile = 14;
using MaskStroke = std::vector<RECT>;
std::vector<MaskStroke> masks, undoneMasks;
MaskStroke stroke;
std::unordered_set<size_t> strokeTiles;
POINT lastBrushPoint;
HCURSOR eraserCursor;
HCURSOR extractCursor;
void showWorkbench();
void hideWorkbench();
bool workbenchVisible();

void commitMask(MaskStroke cells) {
    masks.push_back(std::move(cells));
    undoneMasks.clear();
}

RECT brushSegment(POINT from, POINT to) {
    // Sample more frequently than the brush radius so fast moves leave no gaps.
    constexpr int radius = mosaicTile / 2;
    LONG dx = to.x-from.x, dy = to.y-from.y;
    int steps = std::max<LONG>(1, (std::max(std::abs(dx), std::abs(dy)) + radius-1) / radius);
    RECT dirty{};
    for (int i = 0; i <= steps; ++i) {
        LONG x = from.x + MulDiv(dx,i,steps), y = from.y + MulDiv(dy,i,steps);
        RECT brush{x-radius,y-radius,x+radius+1,y+radius+1}, inside{};
        if (!IntersectRect(&inside,&selection,&brush)) continue;
        for (LONG row = inside.top/mosaicTile; row <= (inside.bottom-1)/mosaicTile; ++row)
            for (LONG col = inside.left/mosaicTile; col <= (inside.right-1)/mosaicTile; ++col) {
                size_t key = size_t(row)*width + col;
                if (!strokeTiles.insert(key).second) continue;
                RECT tile{col*mosaicTile,row*mosaicTile,(col+1)*mosaicTile,(row+1)*mosaicTile}, cell{};
                IntersectRect(&cell,&tile,&selection);
                stroke.push_back(cell);
                UnionRect(&dirty,&dirty,&cell);
            }
    }
    return dirty;
}
bool stepMaskHistory(UINT action) {
    auto &from = action == Undo ? masks : undoneMasks;
    auto &to = action == Undo ? undoneMasks : masks;
    if (from.empty())
        return false;
    to.push_back(std::move(from.back()));
    from.pop_back();
    return true;
}

constexpr WORD defaults[] = {MAKEWORD('A', MOD_CONTROL | MOD_ALT),
                             MAKEWORD('F', MOD_CONTROL | MOD_ALT),
                             MAKEWORD('E', MOD_CONTROL | MOD_ALT),
                             MAKEWORD('S', MOD_CONTROL | MOD_ALT)};
constexpr int shortcutCount = ARRAYSIZE(defaults);
constexpr Command shortcutCommands[] = {Region, Full, ExtractRegion, ScrollRegion};
constexpr int shortcutControls[] = {110, 112, 116, 118};
constexpr const wchar_t *shortcutNames[] = {L"Region capture", L"Full-screen capture", L"Extract text", L"Scrolling capture"};
constexpr BYTE modifiers[] = {MOD_CONTROL,
                              MOD_ALT,
                              MOD_SHIFT,
                              MOD_CONTROL | MOD_ALT,
                              MOD_CONTROL | MOD_SHIFT,
                              MOD_ALT | MOD_SHIFT,
                              MOD_CONTROL | MOD_ALT | MOD_SHIFT};
constexpr const wchar_t *modifierNames[] = {
    L"Ctrl", L"Alt", L"Shift", L"Ctrl+Alt", L"Ctrl+Shift", L"Alt+Shift", L"Ctrl+Alt+Shift"};
constexpr wchar_t settingsPath[] = L"Software\\VeilShot";
void migrateSettings(const wchar_t *legacyPath = L"Software\\SCREEN", const wchar_t *targetPath = settingsPath) {
    HKEY legacy{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, legacyPath, 0, KEY_READ, &legacy) != ERROR_SUCCESS) return;
    HKEY settings{};
    DWORD disposition{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, targetPath, 0, nullptr, 0, KEY_READ | KEY_WRITE,
                        nullptr, &settings, &disposition) == ERROR_SUCCESS) {
        if (disposition == REG_CREATED_NEW_KEY) {
            RegCopyTreeW(legacy, nullptr, settings);
        } else {
            // Setup may already have saved a new screenshot folder before the first launch.
            constexpr const wchar_t *values[] = {L"Shortcuts", L"ShortcutsV2", L"HideHomeOnCapture",
                                                 L"ScreenshotSaveFolder", L"ScreenshotArchiveFolders"};
            for (const auto *value : values) {
                DWORD type{}, bytes{};
                if (RegQueryValueExW(settings, value, nullptr, nullptr, nullptr, nullptr) != ERROR_FILE_NOT_FOUND ||
                    RegQueryValueExW(legacy, value, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
                    !bytes || bytes > 128 * 1024) continue;
                std::vector<BYTE> data(bytes);
                if (RegQueryValueExW(legacy, value, nullptr, &type, data.data(), &bytes) == ERROR_SUCCESS)
                    RegSetValueExW(settings, value, 0, type, data.data(), bytes);
            }
        }
        RegCloseKey(settings);
    }
    RegCloseKey(legacy);
}

#include "save_location.h"
WORD shortcuts[] = {defaults[0], defaults[1], defaults[2], defaults[3]};
int hotkeyIds[shortcutCount]{};
bool hideWorkbenchOnCapture;
bool restoreWorkbenchAfterCapture;

std::wstring keyLabel(BYTE k) {
    if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9'))
        return std::wstring(1, wchar_t(k));
    if (k >= VK_F1 && k <= VK_F12)
        return L"F" + std::to_wstring(k - VK_F1 + 1);
    return {};
}
std::wstring shortcutLabel(WORD shortcut) {
    auto key = keyLabel(LOBYTE(shortcut));
    if (!key.empty())
        for (size_t i = 0; i < ARRAYSIZE(modifiers); ++i)
            if (modifiers[i] == HIBYTE(shortcut))
                return modifierNames[i] + (L"+" + key);
    return {};
}
int bindShortcut(WORD shortcut, int id) {
    return RegisterHotKey(owner, id, HIBYTE(shortcut) | MOD_NOREPEAT, LOBYTE(shortcut)) ? id : 0;
}
bool uniqueShortcuts(const WORD (&values)[shortcutCount]) {
    for (int i = 0; i < shortcutCount; ++i)
        if (std::find(values, values + i, values[i]) != values + i) return false;
    return true;
}

void readShortcuts(const wchar_t *path, WORD (&values)[shortcutCount]) {
    auto chooseScrollShortcut = [](WORD (&keys)[shortcutCount]) {
        for (BYTE key : {'S', 'G', 'L', 'R'}) {
            const WORD candidate = MAKEWORD(key, MOD_CONTROL | MOD_ALT);
            if (std::find(keys, keys + 3, candidate) == keys + 3) {
                keys[3] = candidate;
                return;
            }
        }
    };
    ULONGLONG packed = 0;
    DWORD size = sizeof(packed);
    if (RegGetValueW(HKEY_CURRENT_USER, path, L"ShortcutsV2", RRF_RT_REG_QWORD, nullptr,
                     &packed, &size) == ERROR_SUCCESS) {
        WORD stored[shortcutCount]{};
        for (int i = 0; i < shortcutCount; ++i) stored[i] = WORD(packed >> (16 * i));
        if (!stored[3]) chooseScrollShortcut(stored);
        if (uniqueShortcuts(stored) &&
            std::all_of(std::begin(stored), std::end(stored), [](WORD k) { return !shortcutLabel(k).empty(); })) {
            std::copy(std::begin(stored), std::end(stored), values);
            return;
        }
    }
    DWORD legacy = 0;
    size = sizeof(legacy);
    if (RegGetValueW(HKEY_CURRENT_USER, path, L"Shortcuts", RRF_RT_REG_DWORD, nullptr,
                     &legacy, &size) == ERROR_SUCCESS &&
        LOWORD(legacy) != HIWORD(legacy) && !shortcutLabel(LOWORD(legacy)).empty() &&
        !shortcutLabel(HIWORD(legacy)).empty()) {
        values[0] = LOWORD(legacy);
        values[1] = HIWORD(legacy);
        for (BYTE key : {'E', 'T', 'X'}) {
            WORD candidate = MAKEWORD(key, MOD_CONTROL | MOD_ALT);
            if (candidate != values[0] && candidate != values[1]) {
                values[2] = candidate;
                break;
            }
        }
        chooseScrollShortcut(values);
    }
}

void loadShortcuts() {
    readShortcuts(settingsPath, shortcuts);
    for (int i = 0; i < shortcutCount; ++i)
        hotkeyIds[i] = bindShortcut(shortcuts[i], 1000 + i);
}
// Keep existing registrations until the new bindings and their persistent value are ready.
std::wstring applyShortcuts(const WORD (&requested)[shortcutCount]) {
    if (!uniqueShortcuts(requested))
        return app_language::tr(L"Each capture action needs a different shortcut.");
    int next[shortcutCount]{};
    bool fresh[shortcutCount]{};
    std::wstring error;
    for (int i = 0; i < shortcutCount; ++i) {
        for (int j = 0; j < shortcutCount; ++j)
            if (requested[i] == shortcuts[j])
                next[i] = hotkeyIds[j];
        if (next[i])
            continue;
        int id = 1000;
        while (std::find(std::begin(hotkeyIds), std::end(hotkeyIds), id) != std::end(hotkeyIds) ||
               std::find(next, next + i, id) != next + i)
            ++id;
        next[i] = bindShortcut(requested[i], id);
        if (!next[i]) {
            error = std::wstring(app_language::tr(shortcutNames[i])) + app_language::tr(L" shortcut is unavailable. Try another combination.");
            break;
        }
        fresh[i] = true;
    }
    ULONGLONG packed = 0;
    for (int i = 0; i < shortcutCount; ++i) packed |= ULONGLONG(requested[i]) << (16 * i);
    if (error.empty() && RegSetKeyValueW(HKEY_CURRENT_USER, settingsPath, L"ShortcutsV2", REG_QWORD, &packed,
                                  sizeof(packed)) != ERROR_SUCCESS)
        error = app_language::tr(L"Could not save shortcuts. The previous shortcuts are still active.");
    if (!error.empty()) {
        for (int i = 0; i < shortcutCount; ++i)
            if (fresh[i])
                UnregisterHotKey(owner, next[i]);
        return error;
    }
    for (int old : hotkeyIds)
        if (old && std::find(std::begin(next), std::end(next), old) == std::end(next))
            UnregisterHotKey(owner, old);
    for (int i = 0; i < shortcutCount; ++i) {
        hotkeyIds[i] = next[i];
        shortcuts[i] = requested[i];
    }
    return {};
}
void selectShortcut(HWND dlg, int row, WORD shortcut) {
    int mod = shortcutControls[row];
    for (int i = 0; i < int(ARRAYSIZE(modifiers)); ++i)
        if (modifiers[i] == HIBYTE(shortcut))
            SendDlgItemMessageW(dlg, mod, CB_SETCURSEL, i, 0);
    HWND keys = GetDlgItem(dlg, mod + 1);
    int index = int(SendMessageW(keys, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                 reinterpret_cast<LPARAM>(keyLabel(LOBYTE(shortcut)).c_str())));
    SendMessageW(keys, CB_SETCURSEL, index, 0);
}
void initShortcuts(HWND dlg) {
        for (int i = 0; i < shortcutCount; ++i) {
            int mod = shortcutControls[i];
            for (auto name : modifierNames)
                SendDlgItemMessageW(dlg, mod, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
            for (int k = 0; k < 256; ++k) {
                auto label = keyLabel(BYTE(k));
                if (label.empty())
                    continue;
                auto idx = SendDlgItemMessageW(dlg, mod + 1, CB_ADDSTRING, 0,
                                               reinterpret_cast<LPARAM>(label.c_str()));
                SendDlgItemMessageW(dlg, mod + 1, CB_SETITEMDATA, idx, k);
            }
            selectShortcut(dlg, i, shortcuts[i]);
        }
}
void saveShortcuts(HWND dlg) {
        WORD requested[shortcutCount]{};
        for (int i = 0; i < shortcutCount; ++i) {
            int mod = shortcutControls[i];
            auto m = SendDlgItemMessageW(dlg, mod, CB_GETCURSEL, 0, 0);
            auto k = SendDlgItemMessageW(dlg, mod + 1, CB_GETCURSEL, 0, 0);
            if (m < 0 || m >= int(ARRAYSIZE(modifiers)) || k < 0)
                return;
            requested[i] = MAKEWORD(SendDlgItemMessageW(dlg, mod + 1, CB_GETITEMDATA, k, 0), modifiers[m]);
        }
        auto error=applyShortcuts(requested);
        toast::show(dlg, error.empty() ? app_language::tr(L"Shortcuts saved.") : error.c_str(),
                    error.empty() ? toast::Kind::Success : toast::Kind::Error);
}
RECT rectangle(POINT a, POINT b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
}
POINT clampPoint(POINT p, RECT r) {
    return {std::clamp(p.x, r.left, r.right), std::clamp(p.y, r.top, r.bottom)};
}
void releaseFrame() {
    if (frameBuffer) DeleteDC(frameBuffer);
    if (frameSurface) DeleteObject(frameSurface);
    frameBuffer = nullptr;
    frameSurface = nullptr;
    if (snapshot && oldBitmap)
        SelectObject(snapshot, oldBitmap);
    if (bitmap)
        DeleteObject(bitmap);
    if (snapshot)
        DeleteDC(snapshot);
    snapshot = nullptr;
    oldBitmap = nullptr;
    bitmap = nullptr;
    pixels = nullptr;
}
namespace region_editor { void close(); }
void tintSelection(HDC dc, RECT dirty, RECT selected) {
    RECT inside{};
    if (!IntersectRect(&inside, &dirty, &selected)) return;
    Gdiplus::Graphics graphics(dc);
    Gdiplus::SolidBrush tint(Gdiplus::Color(52, 32, 32, 32));
    graphics.FillRectangle(&tint, int(inside.left), int(inside.top),
                          int(inside.right - inside.left), int(inside.bottom - inside.top));
}
void tintOutsideSelection(HDC dc, RECT dirty, RECT selected, Gdiplus::Color color) {
    Gdiplus::Graphics graphics(dc);
    if (!IsRectEmpty(&selected)) {
        const Gdiplus::Rect opening(selected.left, selected.top,
                                    selected.right - selected.left, selected.bottom - selected.top);
        graphics.SetClip(opening, Gdiplus::CombineModeExclude);
    }
    Gdiplus::SolidBrush shade(color);
    graphics.FillRectangle(&shade, int(dirty.left), int(dirty.top),
                           int(dirty.right - dirty.left), int(dirty.bottom - dirty.top));
}

void tintOutsideScrollSelection(HDC dc, RECT dirty, RECT selected) {
    tintOutsideSelection(dc, dirty, selected, Gdiplus::Color(scrollMaskOpacity, 0, 0, 0));
}

void tintOutsideRegionSelection(HDC dc, RECT dirty, RECT selected) {
    if (IsRectEmpty(&selected)) return;
    constexpr COLORREF navy = theme::primary;
    tintOutsideSelection(dc, dirty, selected, Gdiplus::Color(64, navy & 255, (navy >> 8) & 255, (navy >> 16) & 255));
}
void closeFrame() {
    const bool returnToWorkbench = captureForWorkbench || restoreWorkbenchAfterCapture;
    captureForWorkbench = restoreWorkbenchAfterCapture = false;
    KillTimer(owner, scrollTimer);
    if (scrollControls) ShowWindow(scrollControls, SW_HIDE);
    if (scrollMask) ShowWindow(scrollMask, SW_HIDE);
    scrollMaskPrepared = false;
    if (scrollPreview) ShowWindow(scrollPreview, SW_HIDE);
    std::vector<DWORD>().swap(scrollBackdrop);
    scrollBackdropSize = {};
    scrollButtonHover = scrollButtonPressed = -1;
    scrollControlBounds = {};
    scrolling.reset();
    cancelTranslation();
    if (pendingClipboardImage) GlobalFree(pendingClipboardImage);
    pendingClipboardImage = nullptr;
    KillTimer(owner, clipboardTimer);
    KillTimer(overlay, loadingTimer);
    loadingBounds = {};
    std::wstring().swap(clipboardText);
    translation_panel::clear();
    translationPending=false;
    ++revision;
    gesture = 0;
    if (mosaicDC)
        DeleteDC(mosaicDC);
    if (mosaicBitmap)
        DeleteObject(mosaicBitmap);
    mosaicDC = nullptr;
    mosaicBitmap = nullptr;
    mosaicPixels = nullptr;
    dragging = false;
    regionDrag = false;
    extractingSelection = false;
    windowTargets.clear();
    region_editor::close();
    if (GetCapture() == overlay || (scrollControls && GetCapture() == scrollControls))
        ReleaseCapture();
    ShowWindow(overlay, SW_HIDE);
    ShowWindow(reader, SW_HIDE);
    releaseFrame();
    stage = Stage::Idle;
    masks.clear();
    undoneMasks.clear();
    stroke.clear();
    strokeTiles.clear();
    if (returnToWorkbench) showWorkbench();
}
bool prepareMosaic() {
    if (!snapshot || !pixels || !image_bounds::pixelBytes(width, height)) return false;
    if (mosaicPixels)
        return true;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, image_bounds::pixelBytes(width, height)};
    void *out = nullptr;
    mosaicDC = CreateCompatibleDC(snapshot);
    mosaicBitmap = CreateDIBSection(snapshot, &info, DIB_RGB_COLORS, &out, nullptr, 0);
    if (!out || !mosaicDC || !mosaicBitmap || !SelectObject(mosaicDC, mosaicBitmap)) {
        if (mosaicDC)
            DeleteDC(mosaicDC);
        if (mosaicBitmap)
            DeleteObject(mosaicBitmap);
        mosaicDC = nullptr;
        mosaicBitmap = nullptr;
        return false;
    }
    mosaicPixels = static_cast<BYTE *>(out);
    constexpr int tile = mosaicTile;
    for (int y = 0; y < height; y += tile)
        for (int x = 0; x < width; x += tile) {
            int bottom = std::min(height, y + tile), right = std::min(width, x + tile);
            unsigned sum[3]{};
            for (int j = y; j < bottom; ++j)
                for (int i = x; i < right; ++i) {
                    auto src = pixels + 4 * (size_t(j) * width + i);
                    for (int c = 0; c < 3; ++c)
                        sum[c] += src[c];
                }
            DWORD color = 0xff000000;
            for (int c = 0; c < 3; ++c)
                color |= (sum[c] / ((bottom - y) * (right - x))) << (8 * c);
            for (int j = y; j < bottom; ++j) {
                auto row = reinterpret_cast<DWORD *>(mosaicPixels) + size_t(j) * width;
                std::fill(row + x, row + right, color);
            }
        }
    return true;
}
void fail(const wchar_t *msg) {
    toast::show(stage == Stage::Idle ? owner : overlay, msg, toast::Kind::Error);
}
void showCaptureCard();
bool openRegionEditor();

struct WindowTargetContext {
    LONG x, y;
    RECT desktop;
};

BOOL CALLBACK collectWindowTarget(HWND wnd, LPARAM value) {
    const auto &context = *reinterpret_cast<const WindowTargetContext *>(value);
    if (!IsWindowVisible(wnd) || IsIconic(wnd) || wnd == GetShellWindow() ||
        (GetWindowLongPtrW(wnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(wnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
        return TRUE;
    RECT bounds{};
    if (FAILED(DwmGetWindowAttribute(wnd, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))) &&
        !GetWindowRect(wnd, &bounds)) return TRUE;
    OffsetRect(&bounds, -context.x, -context.y);
    RECT visible{};
    if (IntersectRect(&visible, &bounds, &context.desktop)) windowTargets.push_back(visible);
    return TRUE;
}

RECT windowAt(POINT point) {
    for (const auto &target : windowTargets)
        if (PtInRect(&target, point)) return target;
    return {};
}

void prepareScrollBackdrop();

void begin(CaptureKind kind, const RECT *area = nullptr) {
    if (scrollSessionActive()) return;
    const bool full = kind == CaptureKind::Full;
    const bool extract = kind == CaptureKind::Text;
    const bool workbench = kind == CaptureKind::Workbench;
    closeFrame();
    captureForWorkbench = workbench;
    if (hideWorkbenchOnCapture && workbenchVisible()) {
        restoreWorkbenchAfterCapture = true;
        hideWorkbench();
        DwmFlush();
    }
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!image_bounds::pixelBytes(width, height)) {
        fail(app_language::tr(L"The desktop is larger than the supported size."));
        closeFrame();
        return;
    }
    HDC desktop = GetDC(nullptr);
    if (!desktop) { fail(app_language::tr(L"Could not read the desktop.")); closeFrame(); return; }
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, image_bounds::pixelBytes(width, height)};
    snapshot = CreateCompatibleDC(desktop);
    void *data = nullptr;
    bitmap = CreateDIBSection(desktop, &info, DIB_RGB_COLORS, &data, nullptr, 0);
    pixels = static_cast<BYTE *>(data);
    if (bitmap && snapshot)
        oldBitmap = SelectObject(snapshot, bitmap);
    BOOL ok = FALSE;
    if (snapshot && pixels && oldBitmap) {
        toast::HideDuringCapture hideToasts({x, y, x + width, y + height});
        if (!hideToasts.hidden.empty()) DwmFlush();
        ok = BitBlt(snapshot, 0, 0, width, height, desktop, x, y, SRCCOPY | CAPTUREBLT);
    }
    if (ok) {
        frameBuffer = CreateCompatibleDC(desktop);
        frameSurface = CreateCompatibleBitmap(desktop, width, height);
        if (!frameBuffer || !frameSurface || !SelectObject(frameBuffer, frameSurface)) {
            if (frameBuffer) DeleteDC(frameBuffer);
            if (frameSurface) DeleteObject(frameSurface);
            frameBuffer = nullptr;
            frameSurface = nullptr;
        }
    }
    ReleaseDC(nullptr, desktop);
    if (!ok) {
        fail(app_language::tr(L"Could not capture the desktop."));
        closeFrame();
        return;
    }
    GdiFlush();
    if (kind == CaptureKind::Scroll) prepareScrollBackdrop();
    selection = full ? RECT{0, 0, width, height} : RECT{};
    if (area) {
        selection = *area;
        OffsetRect(&selection, -x, -y);
        RECT desktopBounds{0, 0, width, height};
        if (!IntersectRect(&selection, &selection, &desktopBounds)) {
            closeFrame();
            return;
        }
    } else if (!full) {
        WindowTargetContext context{x, y, {0, 0, width, height}};
        EnumWindows(collectWindowTarget, reinterpret_cast<LPARAM>(&context));
        POINT cursor{};
        if (GetCursorPos(&cursor)) selection = windowAt({cursor.x - x, cursor.y - y});
    }
    stage = area || full ? Stage::Editing : kind == CaptureKind::Scroll ? Stage::ScrollSelecting : Stage::Selecting;
    extractingSelection = extract;
    if ((area || full) && !openRegionEditor()) return;
    SetWindowPos(overlay, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
    SetForegroundWindow(overlay);
    SetFocus(overlay);
    if (extract && extractCursor) SetCursor(extractCursor);
    InvalidateRect(overlay, nullptr, FALSE);
}

// CF_DIB uses a bottom-up pixel array. All export paths use this same flattened image.
HGLOBAL flatten() {
    if (selection.left < 0 || selection.top < 0 || selection.right > width ||
        selection.bottom > height || selection.right <= selection.left || selection.bottom <= selection.top)
        return nullptr;
    int w = selection.right - selection.left, h = selection.bottom - selection.top;
    if (!pixels || !image_bounds::pixelBytes(w, h))
        return nullptr;
    size_t stride = size_t(w) * 4;
    if (stride > (SIZE_MAX - sizeof(BITMAPINFOHEADER)) / size_t(h))
        return nullptr;
    HGLOBAL result = GlobalAlloc(GHND, sizeof(BITMAPINFOHEADER) + stride * h);
    if (!result)
        return nullptr;
    auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(result));
    if (!header) {
        GlobalFree(result);
        return nullptr;
    }
    *header = {sizeof(*header), w, h, 1, 32, BI_RGB, image_bounds::pixelBytes(w, h)};
    auto data = reinterpret_cast<BYTE *>(header + 1);
    for (int y = 0; y < h; ++y) {
        BYTE *dest = data + stride * (h - 1 - y);
        memcpy(dest, pixels + (size_t(selection.top + y) * width + selection.left) * 4, stride);
    }
    for (const auto &path : masks) {
        for (const RECT &cell : path) {
            RECT r{};
            if (!mosaicPixels || !IntersectRect(&r, &cell, &selection)) continue;
            for (LONG y = r.top; y < r.bottom; ++y)
                memcpy(data + stride * (selection.bottom - 1 - y) + size_t(r.left-selection.left)*4,
                       mosaicPixels + (size_t(y)*width + r.left)*4, size_t(r.right-r.left)*4);
        }
    }
    for (int y = 0; y < h; ++y) {
        BYTE *dest = data + stride * y;
        for (int i = 0; i < w; ++i)
            dest[4 * size_t(i) + 3] = 255;
    }
    GlobalUnlock(result);
    return result;
}
bool savePng(HGLOBAL dib, const wchar_t *path) {
    wchar_t temp[MAX_PATH]{};
    std::wstring directory(path);
    auto slash = directory.find_last_of(L'\\');
    if (slash == std::wstring::npos) return false;
    directory.resize(slash + 1);
    if (!GetTempFileNameW(directory.c_str(), L"SCR", 0, temp))
        return false;
    auto h = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
    if (!h) {
        DeleteFileW(temp);
        return false;
    }
    auto available = GlobalSize(dib);
    auto size = available >= sizeof(*h) ? image_bounds::dibBytes(*h) : 0;
    if (!size || size > available) {
        GlobalUnlock(dib);
        DeleteFileW(temp);
        return false;
    }
    int stride = h->biWidth * 4;
    BYTE *top = reinterpret_cast<BYTE *>(h + 1) + size_t(h->biHeight - 1) * stride;
    CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    bool ok;
    {
        Gdiplus::Bitmap img(h->biWidth, h->biHeight, -stride, PixelFormat32bppARGB, top);
        ok = img.Save(temp, &png, nullptr) == Gdiplus::Ok;
    }
    GlobalUnlock(dib);
    if (ok)
        ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok)
        DeleteFileW(temp);
    return ok;
}
#include "capture_cards.h"
#include "image_editor.h"

std::weak_ptr<capture_cards::Card> workbenchSource;

void showWorkbench() { image_editor::show(); }
void hideWorkbench() { ShowWindow(image_editor::state.window, SW_HIDE); }
bool workbenchVisible() {
    return IsWindowVisible(image_editor::state.window) && !IsIconic(image_editor::state.window);
}
void workbenchNewImage() { workbenchSource.reset(); }
void workbenchScreenshot() { begin(CaptureKind::Workbench); }
#include "screenshot_history.h"
POINT handlePoint(RECT r, int i);
RECT dimensions(RECT r);
#include "region_editor.h"

void editCaptureCard(capture_cards::Card &card) {
    auto &cards = capture_cards::cards;
    auto entry = std::find_if(cards.begin(), cards.end(), [&](const auto &item) { return item.get() == &card; });
    if (entry == cards.end()) return;
    auto current = *entry;
    if (image_editor::openDib(current->image)) workbenchSource = current;
}

bool finishWorkbench(HGLOBAL dib) {
    if (auto source = workbenchSource.lock();
        source && std::find(capture_cards::cards.begin(), capture_cards::cards.end(), source) != capture_cards::cards.end()) {
        GlobalFree(source->image);
        source->image = dib;
        source->blurredSize = {};
        source->blurredPreview.clear();
        InvalidateRect(source->window, nullptr, FALSE);
        return true;
    }
    SIZE size{image_editor::imageWidth(), image_editor::imageHeight()};
    HMONITOR monitor = MonitorFromWindow(image_editor::state.window, MONITOR_DEFAULTTONEAREST);
    return capture_cards::show(owner, dib, size, monitor);
}

void presentCapture(HGLOBAL dib, SIZE size, HMONITOR monitor, RECT entryOrigin = {}) {
    screenshot_history::record(dib);
    if (captureForWorkbench) {
        captureForWorkbench = false;
        closeFrame();
        if (image_editor::openDib(dib, false)) workbenchNewImage();
        else {
            showWorkbench();
            toast::show(image_editor::state.window, app_language::tr(L"Could not open the capture in the Workbench."), toast::Kind::Error);
        }
        GlobalFree(dib);
        return;
    }
    closeFrame();
    if (!capture_cards::show(owner, dib, size, monitor, entryOrigin))
        fail(app_language::tr(L"Could not open the capture preview."));
}

bool copyCapture(HGLOBAL dib, HWND clipboardOwner, bool (*copyImage)(HGLOBAL, HWND) = capture_cards::copyImage) {
    if (copyImage(dib, clipboardOwner)) {
        toast::show(clipboardOwner, app_language::tr(L"Screenshot copied."), toast::Kind::Success);
        return true;
    }
    GlobalFree(dib);
    toast::show(clipboardOwner, app_language::tr(L"Could not copy the screenshot. Try again."), toast::Kind::Error);
    return false;
}

void finishRegionCapture(bool (*copyImage)(HGLOBAL, HWND) = capture_cards::copyImage) {
    HGLOBAL dib = region_editor::exportSelection(true);
    if (!dib) {
        fail(app_language::tr(L"Not enough memory to export the selection."));
        return;
    }
    if (!copyCapture(dib, overlay, copyImage)) return;
    RECT origin = selection;
    const HMONITOR monitor = region_editor::selectionMonitor(selection);
    OffsetRect(&origin, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN));
    const SIZE size{origin.right - origin.left, origin.bottom - origin.top};
    RECT visibleOrigin{};
    MONITORINFO monitorInfo{sizeof(monitorInfo)};
    if (!GetMonitorInfoW(monitor, &monitorInfo) || !IntersectRect(&visibleOrigin, &origin, &monitorInfo.rcMonitor))
        visibleOrigin = origin;
    restoreWorkbenchAfterCapture |= captureForWorkbench;
    captureForWorkbench = false;
    presentCapture(dib, size, monitor, visibleOrigin);
}

void showCaptureCard() {
    HGLOBAL dib = flatten();
    if (!dib) {
        fail(app_language::tr(L"Could not read the selection. Capture it again."));
        closeFrame();
        return;
    }
    SIZE size{selection.right - selection.left, selection.bottom - selection.top};
    POINT end{};
    if (!GetCursorPos(&end)) {
        end = {selection.left + GetSystemMetrics(SM_XVIRTUALSCREEN),
               selection.top + GetSystemMetrics(SM_YVIRTUALSCREEN)};
    }
    presentCapture(dib, size, MonitorFromPoint(end, MONITOR_DEFAULTTONEAREST));
}

scroll_capture::Result sampleScrolling(bool final = false) {
    toast::HideDuringCapture hideToasts(scrolling.area);
    if (!hideToasts.hidden.empty()) DwmFlush();
    return scrolling.sample(final);
}

void finishScrollingCapture(scroll_capture::Result result,
                            bool (*copyImage)(HGLOBAL, HWND) = capture_cards::copyImage) {
    if (stage != Stage::Scrolling) return;
    if (scrolling.total == scrolling.h) {
        const wchar_t *status = result == scroll_capture::Result::Gap ?
            app_language::tr(L"The frames do not overlap. Return to the start and scroll down slowly.") :
            app_language::tr(L"No additional frames captured. Scroll down inside the selection.");
        toast::show(scrollControls, status);
        return;
    }
    const auto monitor = MonitorFromRect(&scrolling.area, MONITOR_DEFAULTTONEAREST);
    const SIZE size{scrolling.w, scrolling.total};
    HGLOBAL dib = scrolling.exportDib();
    if (!dib) {
        closeFrame();
        fail(app_language::tr(L"Could not create a scrolling capture."));
        return;
    }
    if (!copyCapture(dib, scrollControls, copyImage)) return;
    presentCapture(dib, size, monitor, scrolling.area);
    if (result == scroll_capture::Result::Limit)
        toast::show(owner, app_language::tr(L"Size limit reached. The captured portion has been stitched."));
}

void finishScrolling() {
    if (stage == Stage::Scrolling) finishScrollingCapture(sampleScrolling(true));
}

constexpr int scrollBarWidth = 124;
constexpr int scrollBarHeight = image_editor::toolSize + 2 * image_editor::groupVerticalPadding;
constexpr int scrollPanelGap = 6;

void startScrolling();

std::array<RECT, 2> scrollButtons(bool ready) {
    constexpr int y = image_editor::groupVerticalPadding;
    if (ready) return {RECT{4, y, scrollBarWidth - 4, scrollBarHeight - y}, RECT{}};
    return {RECT{4, y, 60, scrollBarHeight - y}, RECT{64, y, scrollBarWidth - 4, scrollBarHeight - y}};
}

int scrollHitButton(POINT point) {
    const auto buttons = scrollButtons(stage == Stage::ScrollReady);
    for (int i = 0; i < int(buttons.size()); ++i)
        if (PtInRect(&buttons[i], point)) return i;
    return -1;
}

void paintScrollButtons(Gdiplus::Graphics &graphics, bool ready) {
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    const auto buttons = scrollButtons(ready);
    Gdiplus::Color light, dark, canvas;
    light.SetFromCOLORREF(theme::background);
    dark.SetFromCOLORREF(theme::primary);
    canvas.SetFromCOLORREF(theme::canvasBackground);
    if (!ready) {
        Gdiplus::SolidBrush rail(canvas);
        ui_button::fillCapsule(graphics, rail, 0, 0, scrollBarWidth, scrollBarHeight);
        Gdiplus::Pen divider(Gdiplus::Color(35, dark.GetR(), dark.GetG(), dark.GetB()));
        constexpr int center = scrollBarWidth / 2;
        graphics.DrawLine(&divider, center, 8, center, scrollBarHeight - 8);
    }
    const wchar_t *labels[] = {ready ? app_language::tr(L"Start scrolling") : app_language::tr(L"Cancel"), app_language::tr(L"Done")};
    for (int i = 0; i < (ready ? 1 : 2); ++i) {
        const auto &r = buttons[i];
        const bool primary = !ready && i == 1;
        const Gdiplus::Color background = ready ? light : primary ? dark : Gdiplus::Color(0, 0, 0, 0);
        ui_button::paintText(graphics, r, {background, primary ? light : dark},
                             {scrollButtonHover == i, scrollButtonPressed == i}, labels[i]);
    }
}

bool updateScrollButtons(HWND wnd) {
    SIZE size{scrollBarWidth, scrollBarHeight};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    void *buttonPixels = nullptr;
    HBITMAP buttonBitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &buttonPixels, nullptr, 0);
    HDC buffer = CreateCompatibleDC(nullptr);
    auto previous = buffer && buttonBitmap ? SelectObject(buffer, buttonBitmap) : nullptr;
    bool updated = false;
    if (previous && buttonPixels) {
        {
            Gdiplus::Bitmap surface(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB,
                                    static_cast<BYTE *>(buttonPixels));
            Gdiplus::Graphics graphics(&surface);
            paintScrollButtons(graphics, stage == Stage::ScrollReady);
        }
        POINT source{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        updated = UpdateLayeredWindow(wnd, nullptr, nullptr, &size, buffer, &source, 0, &blend, ULW_ALPHA) != FALSE;
        SelectObject(buffer, previous);
    }
    if (buttonBitmap) DeleteObject(buttonBitmap);
    if (buffer) DeleteDC(buffer);
    return updated;
}

LRESULT CALLBACK scrollControlsProc(HWND wnd, UINT message, WPARAM key, LPARAM value) {
    POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(wnd, &paint);
        EndPaint(wnd, &paint);
        updateScrollButtons(wnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const int hit = scrollHitButton(p);
        if (hit != scrollButtonHover) {
            scrollButtonHover = hit;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, wnd};
        TrackMouseEvent(&event);
        return 0;
    }
    case WM_MOUSELEAVE:
        scrollButtonHover = -1;
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        scrollButtonPressed = scrollHitButton(p);
        if (scrollButtonPressed >= 0) SetCapture(wnd);
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        const int pressed = scrollButtonPressed;
        scrollButtonPressed = -1;
        if (GetCapture() == wnd) ReleaseCapture();
        InvalidateRect(wnd, nullptr, FALSE);
        if (pressed < 0 || pressed != scrollHitButton(p)) return 0;
        if (stage == Stage::ScrollReady) startScrolling();
        else if (stage == Stage::Scrolling) {
            if (pressed == 0) closeFrame();
            else finishScrolling();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        scrollButtonPressed = -1;
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_CLOSE: closeFrame(); return 0;
    }
    return DefWindowProcW(wnd, message, key, value);
}

RECT findScrollBar(RECT area, RECT work, bool allowOverlap = false) {
    if (work.right - work.left < scrollBarWidth || work.bottom - work.top < scrollBarHeight) return {};
    const int centered = (area.left + area.right - scrollBarWidth) / 2;
    const POINT candidates[] = {{centered, area.bottom + scrollPanelGap},
                                {centered, area.top - scrollBarHeight - scrollPanelGap},
                                {area.right + scrollPanelGap, area.bottom - scrollBarHeight},
                                {area.left - scrollBarWidth - scrollPanelGap, area.bottom - scrollBarHeight}};
    for (POINT p : candidates) {
        p.x = std::clamp(p.x, work.left, work.right - scrollBarWidth);
        p.y = std::clamp(p.y, work.top, work.bottom - scrollBarHeight);
        RECT candidate{p.x, p.y, p.x + scrollBarWidth, p.y + scrollBarHeight}, overlap{};
        if (!IntersectRect(&overlap, &area, &candidate)) return candidate;
    }
    if (!allowOverlap) return {};
    const LONG left = std::clamp<LONG>(centered, work.left, work.right - scrollBarWidth);
    const LONG top = std::clamp<LONG>(area.bottom - scrollBarHeight - scrollPanelGap,
                                      work.top, work.bottom - scrollBarHeight);
    return {left, top, left + scrollBarWidth, top + scrollBarHeight};
}

RECT scrollSelectionOnScreen() {
    RECT area = selection;
    OffsetRect(&area, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN));
    return area;
}

RECT scrollControlsFor(RECT area, bool allowOverlap) {
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &monitor)) return {};
    RECT bounds = findScrollBar(area, monitor.rcWork);
    if (IsRectEmpty(&bounds)) bounds = findScrollBar(area, monitor.rcMonitor);
    if (allowOverlap && IsRectEmpty(&bounds)) bounds = findScrollBar(area, monitor.rcWork, true);
    return bounds;
}

void moveScrollControls() {
    const RECT bounds = scrollControlsFor(scrollSelectionOnScreen(), true);
    if (IsRectEmpty(&bounds) || EqualRect(&bounds, &scrollControlBounds)) return;
    scrollControlBounds = bounds;
    SetWindowPos(scrollControls, nullptr, bounds.left, bounds.top, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
}

HWND createScrollPopup(const wchar_t *name, WNDPROC procedure, DWORD additionalStyles = 0) {
    const HINSTANCE app = GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.hInstance = app;
    type.lpszClassName = name;
    type.lpfnWndProc = procedure;
    type.hCursor = LoadCursorW(nullptr, IDC_HAND);
    if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | additionalStyles, name, nullptr, WS_POPUP,
                           0, 0, 0, 0, owner, nullptr, app, nullptr);
}

bool showScrollControls() {
    if (!scrollControls) {
        scrollControls = createScrollPopup(L"VeilShotScrollControls", scrollControlsProc, WS_EX_LAYERED);
        if (!scrollControls) return false;
    }
    const RECT r = scrollControlBounds;
    scrollButtonHover = scrollButtonPressed = -1;
    const bool shown = SetWindowPos(scrollControls, HWND_TOPMOST, r.left, r.top, scrollBarWidth,
                                    scrollBarHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW) != FALSE;
    return shown && updateScrollButtons(scrollControls);
}

RECT findScrollPreview(RECT area, RECT work, RECT controls) {
    constexpr int minWidth = 76, maxWidth = 200, gap = 10;
    const int h = std::min({int(work.bottom - work.top), int(area.bottom - area.top), 480});
    if (h < 32) return {};
    const LONG y = std::clamp(area.top, work.top, work.bottom - h);
    const int leftWidth = std::min(maxWidth, int(area.left - gap - work.left));
    const int rightWidth = std::min(maxWidth, int(work.right - area.right - gap));
    const RECT candidates[] = {{area.left - gap - leftWidth, y, area.left - gap, y + h},
                                {area.right + gap, y, area.right + gap + rightWidth, y + h}};
    for (const auto &candidate : candidates) {
        RECT overlap{};
        if (candidate.right - candidate.left >= minWidth && !IntersectRect(&overlap, &candidate, &controls))
            return candidate;
    }
    return {};
}

LRESULT CALLBACK scrollPreviewProc(HWND wnd, UINT message, WPARAM key, LPARAM value) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_ERASEBKGND) return 1;
    if (message != WM_PAINT) return DefWindowProcW(wnd, message, key, value);
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(wnd, &paint);
    RECT bounds{};
    GetClientRect(wnd, &bounds);
    {
        Gdiplus::Graphics graphics(dc);
        graphics.Clear(Gdiplus::Color(37, 37, 37));
        if (!scrolling.image.empty()) {
            constexpr int padding = 5;
            const int w = bounds.right - 2 * padding, h = bounds.bottom - 2 * padding;
            const double scale = std::min({double(w) / scrolling.w, double(h) / scrolling.total, 1.0});
            const int previewW = std::max(1, int(std::lround(scrolling.w * scale)));
            const int previewH = std::max(1, int(std::lround(scrolling.total * scale)));
            Gdiplus::Bitmap image(scrolling.w, scrolling.total, scrolling.w * int(sizeof(DWORD)),
                                  PixelFormat32bppRGB, reinterpret_cast<BYTE *>(scrolling.image.data()));
            capture_cards::drawScaledImage(graphics, image,
                                          {(bounds.right - previewW) / 2, padding, previewW, previewH});
        }
    }
    EndPaint(wnd, &paint);
    return 0;
}

void showScrollPreview(RECT area) {
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const RECT r = findScrollPreview(area, monitor.rcWork, scrollControlBounds);
    if (IsRectEmpty(&r)) return;
    if (!scrollPreview) {
        scrollPreview = createScrollPopup(L"VeilShotScrollPreview", scrollPreviewProc, WS_EX_LAYERED | WS_EX_TRANSPARENT);
        if (!scrollPreview) return;
        SetLayeredWindowAttributes(scrollPreview, 0, 255, LWA_ALPHA);
    }
    const int w = r.right - r.left, h = r.bottom - r.top;
    auto shape = CreateRoundRectRgn(0, 0, w + 1, h + 1, 12, 12);
    if (shape && !SetWindowRgn(scrollPreview, shape, FALSE)) DeleteObject(shape);
    SetWindowPos(scrollPreview, HWND_TOPMOST, r.left, r.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(scrollPreview, nullptr, FALSE);
}

void prepareScrollBackdrop() {
    // Blur at half resolution, resampling the card kernel to retain its on-screen radius.
    const int w = (width + 1) / 2, h = (height + 1) / 2;
    try {
        std::vector<DWORD> sampled(size_t(w) * h), horizontal(sampled.size());
        const auto desktopPixels = reinterpret_cast<const DWORD *>(pixels);
        for (int y = 0; y < h; ++y) {
            const auto top = desktopPixels + size_t(y * 2) * width;
            const auto bottom = desktopPixels + size_t(std::min(y * 2 + 1, height - 1)) * width;
            for (int x = 0; x < w; ++x) {
                const int left = x * 2, right = std::min(left + 1, width - 1);
                const DWORD pairTop[] = {top[left], top[right]};
                const DWORD pairBottom[] = {bottom[left], bottom[right]};
                sampled[size_t(y) * w + x] = capture_cards::averageSamples(pairTop, pairBottom);
            }
        }
        capture_cards::gaussianPass(sampled.data(), horizontal.data(), w, h, true, 2);
        capture_cards::gaussianPass(horizontal.data(), sampled.data(), w, h, false, 2);
        auto dim = [](unsigned channel) { return (channel * (255 - scrollMaskOpacity) + 127) / 255; };
        for (auto &pixel : sampled) {
            pixel = (dim((pixel >> 16) & 255) << 16) | (dim((pixel >> 8) & 255) << 8) | dim(pixel & 255);
        }
        scrollBackdrop = std::move(sampled);
        scrollBackdropSize = {w, h};
    } catch (...) {
        scrollBackdropSize = {};
    }
}

void paintScrollBackdrop(HDC dc, RECT dirty, const RECT *opening = nullptr) {
    if (scrollBackdrop.empty()) {
        if (opening) tintOutsideScrollSelection(dc, dirty, *opening);
        else FillRect(dc, &dirty, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        return;
    }
    Gdiplus::Graphics graphics(dc);
    graphics.SetClip(Gdiplus::Rect(dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top));
    if (opening && !IsRectEmpty(opening)) {
        graphics.SetClip(Gdiplus::Rect(opening->left, opening->top, opening->right - opening->left,
                                       opening->bottom - opening->top), Gdiplus::CombineModeExclude);
    }
    const int sourceW = scrollBackdropSize.cx, sourceH = scrollBackdropSize.cy;
    Gdiplus::Bitmap backdrop(sourceW, sourceH, sourceW * 4, PixelFormat32bppRGB,
                             reinterpret_cast<BYTE *>(scrollBackdrop.data()));
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeBilinear);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::ImageAttributes edges;
    edges.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
    graphics.DrawImage(&backdrop, Gdiplus::Rect(0, 0, width, height), 0, 0, sourceW, sourceH,
                       Gdiplus::UnitPixel, &edges);
}

HRGN scrollMaskRegion(RECT desktop, RECT area) {
    OffsetRect(&area, -desktop.left, -desktop.top);
    const auto outside = CreateRectRgn(0, 0, desktop.right - desktop.left, desktop.bottom - desktop.top);
    const auto inside = CreateRectRgnIndirect(&area);
    const bool valid = outside && inside && CombineRgn(outside, outside, inside, RGN_DIFF) != ERROR;
    if (inside) DeleteObject(inside);
    if (valid) return outside;
    if (outside) DeleteObject(outside);
    return nullptr;
}

LRESULT CALLBACK scrollMaskProc(HWND wnd, UINT message, WPARAM key, LPARAM value) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_ERASEBKGND) return 1;
    return DefWindowProcW(wnd, message, key, value);
}

bool uploadScrollMask(HWND wnd, RECT desktop) {
    POINT destination{desktop.left, desktop.top}, source{};
    SIZE size{desktop.right - desktop.left, desktop.bottom - desktop.top};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    HDC buffer = CreateCompatibleDC(nullptr);
    void *surfaceBits = nullptr;
    HBITMAP surface = buffer ? CreateDIBSection(buffer, &info, DIB_RGB_COLORS, &surfaceBits, nullptr, 0) : nullptr;
    auto previous = surface ? SelectObject(buffer, surface) : nullptr;
    bool uploaded = false;
    if (previous) {
        paintScrollBackdrop(buffer, {0, 0, size.cx, size.cy});
        GdiFlush();
        BLENDFUNCTION blend{AC_SRC_OVER, 0, scrollBackdrop.empty() ? scrollMaskOpacity : BYTE(255), 0};
        uploaded = UpdateLayeredWindow(wnd, nullptr, &destination, &size, buffer, &source, 0, &blend, ULW_ALPHA) != FALSE;
        SelectObject(buffer, previous);
    }
    if (surface) DeleteObject(surface);
    if (buffer) DeleteDC(buffer);
    return uploaded;
}

RECT scrollMaskDesktop() {
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + width, y + height};
}

bool setScrollMaskOpening(RECT area) {
    auto region = scrollMaskRegion(scrollMaskDesktop(), area);
    if (!region) return false;
    if (!SetWindowRgn(scrollMask, region, FALSE)) {
        DeleteObject(region);
        return false;
    }
    return true;
}

void prepareScrollMask(RECT area) {
    scrollMaskPrepared = false;
    if (!scrollMask) {
        scrollMask = createScrollPopup(L"VeilShotScrollMask", scrollMaskProc, WS_EX_LAYERED | WS_EX_TRANSPARENT);
        if (!scrollMask) return;
        const BOOL disableTransitions = TRUE;
        DwmSetWindowAttribute(scrollMask, DWMWA_TRANSITIONS_FORCEDISABLED, &disableTransitions, sizeof(disableTransitions));
    }
    scrollMaskPrepared = setScrollMaskOpening(area) && uploadScrollMask(scrollMask, scrollMaskDesktop());
}

void startScrolling() {
    if (stage != Stage::ScrollReady || dragging) return;
    const RECT area = scrollSelectionOnScreen();
    const RECT controls = scrollControlsFor(area, false);
    if (IsRectEmpty(&controls)) {
        toast::show(scrollControls, app_language::tr(L"Move or resize the selection to leave room for the controls."),
                    toast::Kind::Error);
        return;
    }
    scrollControlBounds = controls;
    SetWindowPos(scrollControls, nullptr, controls.left, controls.top, 0, 0,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
    if (!scrollMaskPrepared || !setScrollMaskOpening(area)) prepareScrollMask(area);
    if (scrollMaskPrepared)
        SetWindowPos(scrollMask, scrollControls, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ShowWindow(overlay, SW_HIDE);
    releaseFrame();
    if (!scrolling.start(area)) {
        closeFrame();
        fail(app_language::tr(L"Could not start scrolling capture. Select an area at least 24 × 32 pixels."));
        return;
    }
    const POINT center{(area.left + area.right) / 2, (area.top + area.bottom) / 2};
    if (HWND target = GetAncestor(WindowFromPoint(center), GA_ROOT)) SetForegroundWindow(target);
    DwmFlush();
    if (sampleScrolling(true) != scroll_capture::Result::Same ||
        !SetTimer(owner, scrollTimer, scrollSampleInterval, nullptr)) {
        closeFrame();
        fail(app_language::tr(L"Could not read the first frame of the scrolling capture."));
        return;
    }
    stage = Stage::Scrolling;
    showScrollControls();
    showScrollPreview(area);
}

void prepareScrolling() {
    if (stage != Stage::ScrollSelecting) return;
    const RECT area = scrollSelectionOnScreen();
    if (area.right - area.left < 24 || area.bottom - area.top < 32) {
        closeFrame();
        fail(app_language::tr(L"Select an area at least 24 × 32 pixels."));
        return;
    }
    scrollControlBounds = scrollControlsFor(area, true);
    stage = Stage::ScrollReady;
    if (IsRectEmpty(&scrollControlBounds) || !showScrollControls()) {
        closeFrame();
        fail(app_language::tr(L"Could not show scrolling capture controls. Select the area again."));
        return;
    }
    prepareScrollMask(area);
    InvalidateRect(overlay, nullptr, FALSE);
}
void exportFrame(bool file) {
    wchar_t path[MAX_PATH] = L"VeilShot.png";
    if (file) {
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = overlay;
        dialog.lpstrFilter = (app_language::isChinese() ? L"PNG 图像\0*.png\0" : L"PNG image\0*.png\0");
        dialog.lpstrFile = path;
        dialog.lpstrInitialDir = save_location::initialDirectory();
        dialog.nMaxFile = MAX_PATH;
        dialog.lpstrDefExt = L"png";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&dialog))
            return;
    }
    HGLOBAL dib = flatten();
    if (!dib) {
        fail(app_language::tr(L"Not enough memory to export the selection."));
        return;
    }
    bool ok = false;
    if (file)
        ok = savePng(dib, path);
    else if (OpenClipboard(owner)) {
        ok = EmptyClipboard() && SetClipboardData(CF_DIB, dib);
        if (ok) {
            screenshot_history::record(dib);
            dib = nullptr;
        }
        CloseClipboard();
    }
    if (ok && file) screenshot_history::record(dib);
    if (dib)
        GlobalFree(dib);
    if (ok) {
        toast::show(overlay, file ? app_language::tr(L"Screenshot saved.") : app_language::tr(L"Screenshot copied."), toast::Kind::Success);
        closeFrame();
    } else {
        fail(app_language::tr(L"Export failed. Your selection is still available."));
    }
}
Command panelAction() { return translation_panel::extracting ? Extract : Translate; }

bool startTextWorker(HGLOBAL image, bool english, translation::Operation operation, bool copyResult) {
    cancelEvent.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!cancelEvent.h || !SetTimer(owner, translationTimer, 250, nullptr)) {
        GlobalFree(image);
        cancelEvent.close();
        return false;
    }
    try {
        translationWorker = std::thread([image, english, operation, copyResult, version = revision, target = owner] {
            std::wstring result;
            bool completed = false;
            try {
                result = translation::processText(image, translation::directory(), english, operation,
                                                  &completed, cancelEvent.h);
            } catch (...) {
                completed = false;
            }
            GlobalFree(image);
            {
                std::lock_guard<std::mutex> lock(resultMutex);
                bool current = WaitForSingleObject(cancelEvent.h, 0) == WAIT_TIMEOUT;
                if (current) workerText.swap(result);
                workerCompleted = current && completed;
                workerClipboard = copyResult;
                workerRevision = version;
                workerReady = true;
            }
            PostMessageW(target, translationDone, 0, 0);
        });
    } catch (...) {
        KillTimer(owner, translationTimer);
        cancelEvent.close();
        GlobalFree(image);
        return false;
    }
    return true;
}

void extractToClipboard() {
    HGLOBAL image = flatten();
    if (!image) {
        closeFrame();
        return;
    }
    stage = Stage::Recognizing;
    RECT work{0, 0, width, height};
    int originX = GetSystemMetrics(SM_XVIRTUALSCREEN), originY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    POINT center{(selection.left + selection.right) / 2, (selection.top + selection.bottom) / 2};
    MONITORINFO monitor{sizeof(monitor)};
    if (GetMonitorInfoW(MonitorFromPoint({center.x + originX, center.y + originY}, MONITOR_DEFAULTTONEAREST),
                        &monitor)) {
        work = monitor.rcWork;
        OffsetRect(&work, -originX, -originY);
    }
    constexpr LONG badgeW = 182, badgeH = 38;
    LONG x = std::clamp(center.x - badgeW / 2, work.left, std::max(work.left, work.right - badgeW));
    LONG y = std::clamp(center.y - badgeH / 2, work.top, std::max(work.top, work.bottom - badgeH));
    loadingBounds = {x, y, x + badgeW, y + badgeH};
    SetTimer(overlay, loadingTimer, 33, nullptr);
    InvalidateRect(overlay, &loadingBounds, FALSE);
    if (translationWorker.joinable()) {
        pendingClipboardImage = image;
    } else if (!startTextWorker(image, false, translation::Operation::Extract, true)) {
        closeFrame();
    }
}

bool copyText(const std::wstring &text) {
    return translation_panel::copyText(owner, text);
}

#include "settings_panels.h"

void run(UINT id) {
    switch (id) {
    case Region:
    case Full:
        begin(id == Full ? CaptureKind::Full : CaptureKind::Region);
        break;
    case ExtractRegion:
        begin(CaptureKind::Text);
        break;
    case ScrollRegion:
        begin(CaptureKind::Scroll);
        break;
    case Workbench:
        showWorkbench();
        break;
    case Live: {
        if (scrollSessionActive()) break;
        RECT r = selection;
        OffsetRect(&r, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN));
        closeFrame();
        stage = Stage::Reading;
        SetWindowPos(reader, HWND_TOPMOST, r.left - 4, r.top - 24, r.right - r.left + 8,
                     r.bottom - r.top + 28, SWP_SHOWWINDOW);
        SetForegroundWindow(reader);
        break;
    }
    case Freeze: {
        RECT r;
        GetWindowRect(reader, &r);
        r.left += 4;
        r.top += 24;
        r.right -= 4;
        r.bottom -= 4;
        begin(CaptureKind::Region, &r);
        break;
    }
    case Copy:
    case Save:
        if (region_editor::active()) {
            if (id == Copy) finishRegionCapture();
        } else if (stage == Stage::Editing || stage == Stage::Redacting)
            exportFrame(id == Save);
        break;
    case Mask:
        if (stage == Stage::Redacting)
            stage = Stage::Editing;
        else if (stage == Stage::Editing && prepareMosaic())
            stage = Stage::Redacting;
        else if (stage == Stage::Editing)
            fail(app_language::tr(L"Could not create the mosaic preview."));
        InvalidateRect(overlay, nullptr, FALSE);
        break;
    case Extract:
    case Translate: {
        if(stage!=Stage::Editing && stage!=Stage::Redacting) break;
        bool extract = id == Extract;
        translation_panel::setMode(extract);
        translation_panel::setText(extract ? app_language::tr(L"Extracting text…") : app_language::tr(L"Recognizing and translating text…"), false);
        positionPanel();
        if(translationWorker.joinable()){cancelTranslation();translationPending=true;break;}
        translationPending=false;
        bool english=translation_panel::english;
        HGLOBAL image = region_editor::exportSelection(true);
        if (!image) {
            translation_panel::setText(app_language::tr(L"Could not read the selection."), false);positionPanel();
            break;
        }
        auto operation = extract ? translation::Operation::Extract : translation::Operation::Translate;
        if (!startTextWorker(image, english, operation, false))
            translation_panel::setText(app_language::tr(L"Could not start text recognition."), false);
        break;
    }
    case Undo:
    case Redo:
        if (stepMaskHistory(id)) {
            ++revision;
            InvalidateRect(overlay, nullptr, FALSE);
            if(IsWindowVisible(translation_panel::window))run(panelAction());
        }
        break;
    case Cancel:
        closeFrame();
        break;
    case Quit:
        PostQuitMessage(0);
        break;
    case Settings:
        if (stage != Stage::Idle) closeFrame();
        showWorkbench();
        image_editor::showSettings(image_editor::SystemSettings);
        break;
    }
}
#include "tray_popup.h"

void trayMenu(POINT point) {
    using tray_popup::Icon;
    constexpr Icon shortcutIcons[] = {Icon::Region, Icon::Full, Icon::Text, Icon::Scroll};
    static_assert(ARRAYSIZE(shortcutIcons) == shortcutCount);
    std::vector<tray_popup::Entry> entries{{Workbench, Icon::Workbench, app_language::tr(L"Workbench"), {}}};
    for (int i = 0; i < shortcutCount; ++i) {
        std::wstring label = app_language::tr(shortcutNames[i]);
        if (!hotkeyIds[i]) label += app_language::tr(L" (Unavailable)");
        entries.push_back({UINT(shortcutCommands[i]), shortcutIcons[i], std::move(label), shortcutLabel(shortcuts[i])});
    }
    entries.push_back({Settings, Icon::Settings, app_language::tr(L"Settings…"), {}});
    entries.push_back({Quit, Icon::Exit, app_language::tr(L"Exit VeilShot"), {}});
    NOTIFYICONIDENTIFIER icon{sizeof(icon), owner, tray.uID, {}};
    RECT iconRect;
    POINT cursor{};
    GetCursorPos(&cursor);
    bool useKeyboard = false;
    if (FAILED(Shell_NotifyIconGetRect(&icon, &iconRect))) {
        useKeyboard = trayVersion4 && point.x == -1 && point.y == -1;
        if (!trayVersion4 || useKeyboard) point = cursor;
        iconRect = {point.x, point.y, point.x, point.y};
    } else if (trayVersion4) {
        RECT hitArea = iconRect;
        InflateRect(&hitArea, 8, 8);
        useKeyboard = !PtInRect(&hitArea, cursor) &&
                      (std::abs(point.x - cursor.x) > 8 || std::abs(point.y - cursor.y) > 8);
    }
    tray_popup::show(owner, iconRect, std::move(entries), useKeyboard);
}
LRESULT CALLBACK readerProc(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    constexpr int edge = 4, title = 24;
    RECT r;
    GetClientRect(wnd, &r);
    switch (msg) {
    case WM_SIZE: {
        HRGN border = CreateRectRgn(0, 0, r.right, r.bottom);
        HRGN hole = CreateRectRgn(edge, title, r.right - edge, r.bottom - edge);
        CombineRgn(border, border, hole, RGN_DIFF);
        DeleteObject(hole);
        if (!SetWindowRgn(wnd, border, TRUE))
            DeleteObject(border);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto m = reinterpret_cast<MINMAXINFO *>(value);
        m->ptMinTrackSize = {32, 40};
        return 0;
    }
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
        ScreenToClient(wnd, &p);
        bool left = p.x < edge, right = p.x >= r.right - edge, top = p.y < edge,
             bottom = p.y >= r.bottom - edge;
        if (top)
            return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
        if (bottom)
            return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
        if (left || right)
            return left ? HTLEFT : HTRIGHT;
        return HTCAPTION;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(wnd, &ps);
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        RECT label{6, 1, r.right - 4, title};
        DrawTextW(dc, app_language::tr(L"VeilShot  ·  Drag to move / Double-click to capture"), -1, &label,
                  DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        EndPaint(wnd, &ps);
        return 0;
    }
    case WM_NCLBUTTONDBLCLK:
        if (key == HTCAPTION)
            run(Freeze);
        return 0;
    case WM_KEYDOWN:
        if (key == VK_RETURN)
            run(Freeze);
        else if (key == VK_ESCAPE)
            closeFrame();
        return 0;
    case WM_CLOSE:
    case WM_DISPLAYCHANGE:
        if (stage == Stage::Reading)
            closeFrame();
        return 0;
    }
    return DefWindowProcW(wnd, msg, key, value);
}
constexpr int toolbarPadding = 10;
constexpr int iconSize = 20;
constexpr int cellWidth = iconSize + 2 * toolbarPadding;
constexpr UINT standardActions[] = {Mask, Extract, Translate, Cancel, Copy};
constexpr UINT mosaicActions[] = {Mask, Undo, Redo, Extract, Translate, Cancel, Copy};
int actionCount() { return stage == Stage::Redacting ? ARRAYSIZE(mosaicActions) : ARRAYSIZE(standardActions); }
UINT actionAt(int index) { return stage == Stage::Redacting ? mosaicActions[index] : standardActions[index]; }
bool actionEnabled(UINT action) {
    return (action != Undo || !masks.empty()) && (action != Redo || !undoneMasks.empty());
}
RECT toolbar(RECT s) {
    if (region_editor::active()) return region_editor::panelBounds(s, region_editor::monitorLimits(s));
    POINT pt{s.right - 1 + GetSystemMetrics(SM_XVIRTUALSCREEN),
             s.bottom - 1 + GetSystemMetrics(SM_YVIRTUALSCREEN)};
    MONITORINFO info{sizeof(info)};
    RECT limits{0, 0, width, height};
    if (GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &info)) {
        limits = info.rcMonitor;
        OffsetRect(&limits, -GetSystemMetrics(SM_XVIRTUALSCREEN),
                   -GetSystemMetrics(SM_YVIRTUALSCREEN));
    }
    const LONG barWidth = cellWidth * actionCount();
    LONG x = std::clamp<LONG>(s.right - barWidth, limits.left,
                              std::max(limits.left, limits.right - barWidth));
    LONG y = s.bottom + 10;
    if (y + cellWidth > limits.bottom)
        y = s.top - 10 - cellWidth;
    y = std::clamp<LONG>(y, limits.top, std::max(limits.top, limits.bottom - cellWidth));
    return {x, y, x + barWidth, y + cellWidth};
}
RECT dimensions(RECT s) {
    LONG x = std::clamp<LONG>(s.left, 0, std::max(0, width - 125));
    LONG y = s.top >= 24 ? s.top - 24 : s.top + 5;
    return {x, y, x + 125, y + 20};
}
POINT handlePoint(RECT r, int i) {
    return {r.left + (r.right - r.left) * (i % 3) / 2, r.top + (r.bottom - r.top) * (i / 3) / 2};
}
int hitHandle(POINT p) {
    for (int i = 0; i < 9; ++i)
        if (i != 4) {
            auto h = handlePoint(selection, i);
            if (abs(p.x - h.x) <= 5 && abs(p.y - h.y) <= 5)
                return i + 2;
        }
    return 0;
}
int selectionGesture(POINT point, bool moveInside, bool moveModifier = false) {
    const int handle = hitHandle(point);
    if (handle) return handle;
    RECT border = selection;
    InflateRect(&border, 5, 5);
    if (!PtInRect(&border, point)) return 0;
    if (moveModifier && PtInRect(&selection, point)) return 1;
    const LONG left = std::abs(point.x - selection.left), right = std::abs(point.x - selection.right);
    const LONG top = std::abs(point.y - selection.top), bottom = std::abs(point.y - selection.bottom);
    const LONG nearest = std::min({left, top, right, bottom});
    if (nearest <= 5) {
        if (left == nearest) return 5;
        if (right == nearest) return 7;
        return top == nearest ? 3 : 9;
    }
    return moveInside && PtInRect(&selection, point) ? 1 : 0;
}

LPCWSTR selectionCursor(int action) {
    const LPCWSTR cursors[] = {IDC_CROSS, IDC_SIZEALL, IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW,
                                   IDC_SIZEWE, IDC_SIZEALL, IDC_SIZEWE, IDC_SIZENESW, IDC_SIZENS, IDC_SIZENWSE};
    return cursors[action];
}
void decoration(HDC dc, RECT r) {
    auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));

    RECT border = r;
    for (int i = 0; i < frameThickness && !IsRectEmpty(&border); ++i) {
        SetDCBrushColor(dc, i == 0 ? RGB(34, 34, 34) : RGB(210, 210, 210));
        FrameRect(dc, &border, brush);
        InflateRect(&border, -1, -1);
    }
    if (selectingRegion() || stage == Stage::Recognizing || stage == Stage::ScrollReady) return;
    for (int i = 0; i < 9; ++i)
        if (i != 4) {
            auto h = handlePoint(r, i);
            RECT square{h.x - 4, h.y - 4, h.x + 4, h.y + 4};
            SetDCBrushColor(dc,theme::white);
            FillRect(dc, &square, brush);
            FrameRect(dc,&square,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        }
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    auto title = std::to_wstring(r.right - r.left) + L" × " + std::to_wstring(r.bottom - r.top);
    RECT label = dimensions(r);
    SetDCBrushColor(dc, theme::surface);
    SIZE extent{};
    GetTextExtentPoint32W(dc, title.c_str(), int(title.size()), &extent);
    label.right = label.left + extent.cx + 12;
    FillRect(dc, &label, brush);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, title.c_str(), -1, &label, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    if (selectingRegion() || dragging)
        return;
    RECT bar = toolbar(r);
    SelectObject(dc, brush);
    SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, bar.left, bar.top, bar.right, bar.bottom, 12, 12);
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    for (int i = 0; i < actionCount(); ++i) {
        const int x = bar.left + i * cellWidth + toolbarPadding;
        const int y = bar.top + toolbarPadding;
        graphics.ResetTransform();
        graphics.TranslateTransform(float(x), float(y));
        const UINT action = actionAt(i);
        COLORREF ink = actionEnabled(action) ? theme::body : theme::disabled;
        if (action == Copy) ink = theme::white;
        if (action == Mask && stage == Stage::Redacting) {
            Gdiplus::SolidBrush activeTile(Gdiplus::Color(255,245,245,245));
            graphics.FillRectangle(&activeTile,-4,-4,28,28);
            ink = theme::black;
        }
        Gdiplus::Color color(255, GetRValue(ink), GetGValue(ink), GetBValue(ink));
        ui_button::IconPen pen(color, action == Copy ? 2.3f : 1.7f);
        switch (action) {
        case Undo:
        case Redo: {
            auto xAt = [action](int value) { return action == Undo ? value : 20 - value; };
            Gdiplus::Point head[] = {{xAt(7), 3}, {xAt(2), 8}, {xAt(7), 13}};
            graphics.DrawLines(&pen, head, ARRAYSIZE(head));
            graphics.DrawBezier(&pen, xAt(2), 8, xAt(12), 8, xAt(18), 6, xAt(18), 16);
            break;
        }
        case Mask: {
            ui_button::drawMosaicIcon(graphics, pen, color);
            break;
        }
        case Extract: {
            Gdiplus::Point corners[][3] = {
                {{2,7},{2,2},{7,2}}, {{13,2},{18,2},{18,7}},
                {{18,13},{18,18},{13,18}}, {{7,18},{2,18},{2,13}}
            };
            for (auto &corner : corners) graphics.DrawLines(&pen, corner, 3);
            graphics.DrawLine(&pen, 6, 8, 14, 8);
            graphics.DrawLine(&pen, 6, 12, 12, 12);
            break;
        }
        case Translate: {
            // A compact translation mark, drawn with the same strokes as the other icons.
            graphics.DrawLine(&pen, 6, 2, 7, 4);
            graphics.DrawLine(&pen, 1, 5, 13, 5);
            Gdiplus::Point left[] = {{10, 5}, {8, 9}, {5, 12}, {2, 14}};
            Gdiplus::Point right[] = {{4, 7}, {6, 10}, {10, 13}};
            Gdiplus::Point latin[] = {{10, 18}, {14, 8}, {18, 18}};
            graphics.DrawLines(&pen, left, ARRAYSIZE(left));
            graphics.DrawLines(&pen, right, ARRAYSIZE(right));
            graphics.DrawLines(&pen, latin, ARRAYSIZE(latin));
            graphics.DrawLine(&pen, 12, 15, 16, 15);
            break;
        }
        case Cancel:
            ui_button::drawCloseIcon(graphics, color, 10, 10, 1);
            break;
        case Copy: {
            Gdiplus::Point check[] = {{2, 10}, {8, 16}, {18, 4}};
            graphics.DrawLines(&pen, check, ARRAYSIZE(check));
            break;
        }
        }
    }
}
void invalidateDecorations(HWND wnd, RECT r) {
    if (selectingRegion()) return;
    RECT bar = toolbar(r), label = dimensions(r);
    if (region_editor::active() || stage == Stage::ScrollReady) {
        InflateRect(&bar, 12, 14);
        // The frame and shadow extend beyond the capture pixels. Repaint both
        // sides of every edge when the frame moves, including its old position.
        constexpr int edge = region_editor::frameShadowSpread + 2;
        const RECT bands[] = {
            {r.left - edge, r.top - edge, r.right + edge, r.top + edge},
            {r.left - edge, r.bottom - edge, r.right + edge, r.bottom + edge},
            {r.left - edge, r.top, r.left + edge, r.bottom},
            {r.right - edge, r.top, r.right + edge, r.bottom}
        };
        for (const auto &band : bands) InvalidateRect(wnd, &band, FALSE);
    }
    if (stage != Stage::ScrollReady) {
        InvalidateRect(wnd, &bar, FALSE);
        InvalidateRect(wnd, &label, FALSE);
    }
    for (int i = 0; i < 9; ++i)
        if (i != 4) {
            auto h = handlePoint(r, i);
            RECT rect{h.x - 5, h.y - 5, h.x + 5, h.y + 5};
            InvalidateRect(wnd, &rect, FALSE);
        }
}
RECT adjustSelection(POINT p) {
    RECT r = initialSelection;
    LONG dx = p.x - anchor.x, dy = p.y - anchor.y;
    if (gesture == 1)
        OffsetRect(&r, std::clamp(dx, -r.left, width - r.right),
                   std::clamp(dy, -r.top, height - r.bottom));
    else {
        const LONG minWidth = stage == Stage::ScrollReady ? 24 : 1;
        const LONG minHeight = stage == Stage::ScrollReady ? 32 : 1;
        int i = gesture - 2;
        if (i % 3 == 0)
            r.left = std::clamp<LONG>(r.left + dx, 0, r.right - minWidth);
        if (i % 3 == 2)
            r.right = std::clamp<LONG>(r.right + dx, r.left + minWidth, width);
        if (i / 3 == 0)
            r.top = std::clamp<LONG>(r.top + dy, 0, r.bottom - minHeight);
        if (i / 3 == 2)
            r.bottom = std::clamp<LONG>(r.bottom + dy, r.top + minHeight, height);
    }
    return r;
}

void updateSelection(HWND wnd, RECT next) {
    if (EqualRect(&selection, &next)) return;
    RECT old = selection;
    selection = next;
    if (IsWindowVisible(translation_panel::window)) positionPanel();
    if (stage == Stage::Selecting && !extractingSelection && IsRectEmpty(&old) != IsRectEmpty(&next)) {
        InvalidateRect(wnd, nullptr, FALSE);
        return;
    }
    invalidateDecorations(wnd, old);
    invalidateDecorations(wnd, next);
    RECT common{};
    if (IntersectRect(&common, &old, &next))
        InflateRect(&common, -frameThickness, -frameThickness);
    auto invalidateEdges = [wnd, common](RECT r) {
        if (IsRectEmpty(&common)) {
            InvalidateRect(wnd, &r, FALSE);
            return;
        }
        RECT strips[] = {{r.left, r.top, r.right, common.top},
                         {r.left, common.bottom, r.right, r.bottom},
                         {r.left, common.top, common.left, common.bottom},
                         {common.right, common.top, r.right, common.bottom}};
        for (auto &strip : strips) InvalidateRect(wnd, &strip, FALSE);
    };
    invalidateEdges(old);
    invalidateEdges(next);
}

void drawRecognitionLoading(HDC dc, RECT r) {
    const int w = r.right - r.left, h = r.bottom - r.top;
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.TranslateTransform(float(r.left), float(r.top));
    Gdiplus::GraphicsPath pill;
    pill.AddArc(0, 0, h, h, 90, 180);
    pill.AddArc(w - h, 0, h, h, 270, 180);
    pill.CloseFigure();
    Gdiplus::SolidBrush surface(Gdiplus::Color(240, 24, 24, 24));
    Gdiplus::SolidBrush ink(Gdiplus::Color(250, 250, 250));
    ui_button::IconPen track(Gdiplus::Color(72, 253, 252, 252), 2);
    ui_button::IconPen spinner(Gdiplus::Color(253, 252, 252), 2);
    graphics.FillPath(&surface, &pill);
    const wchar_t *message = app_language::tr(L"Recognizing text…");
    constexpr float diameter = 14, gap = 9;
    Gdiplus::FontFamily fontFamily(L"Microsoft YaHei UI");
    Gdiplus::GraphicsPath label;
    Gdiplus::RectF glyphs;
    bool haveOutline = label.AddString(message, -1, &fontFamily, Gdiplus::FontStyleRegular, 14,
                                       Gdiplus::PointF(0, 0), Gdiplus::StringFormat::GenericTypographic()) ==
                           Gdiplus::Ok &&
                       label.GetBounds(&glyphs) == Gdiplus::Ok && glyphs.Width > 0;
    float labelWidth = haveOutline ? glyphs.Width : 58;
    float spinnerX = (w - diameter - gap - labelWidth) / 2;
    float spinnerY = (h - diameter) / 2;
    graphics.DrawEllipse(&track, spinnerX, spinnerY, diameter, diameter);
    float angle = float(GetTickCount64() % 900) * 0.4f;
    graphics.DrawArc(&spinner, spinnerX, spinnerY, diameter, diameter, angle, 116.0f);
    float labelX = spinnerX + diameter + gap;
    if (haveOutline) {
        Gdiplus::Matrix offset;
        offset.Translate(labelX - glyphs.X, (h - glyphs.Height) / 2 - glyphs.Y);
        label.Transform(&offset);
        graphics.FillPath(&ink, &label);
    } else {
        Gdiplus::Font font(L"Segoe UI", 14, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::StringFormat format;
        format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        graphics.DrawString(message, -1, &font, Gdiplus::RectF(labelX, 0, labelWidth, float(h)), &format, &ink);
    }
}

bool openRegionEditor() {
    if (region_editor::open([](bool english) {
        translation_panel::english = english;
        run(Translate);
    })) return true;
    closeFrame();
    fail(app_language::tr(L"Could not open the capture preview."));
    return false;
}

void runRegionTool(image_editor::Tool tool) {
    if (tool == image_editor::CloseWindow) {
        closeFrame();
        return;
    }
    if (tool == image_editor::Done) {
        finishRegionCapture();
        return;
    }
    if (tool == image_editor::Extract) {
        run(Extract);
        return;
    }
    auto &session = *region_editor::session;
    image_editor::EditorScope scope(session);
    if (tool == image_editor::Translate) {
        image_editor::finishTextInput(true);
        if (session.pickerWindow) image_editor::showPicker(image_editor::Picker::Translation);
        else run(Translate);
        return;
    }
    if (tool == image_editor::Pan) {
        image_editor::finishTextInput(true);
        session.tool = image_editor::Pan;
        InvalidateRect(overlay, nullptr, FALSE);
        return;
    }
    if (image_editor::drawingTool(tool) && !region_editor::ensureImage()) {
        fail(app_language::tr(L"Could not open the capture preview."));
        return;
    }
    const auto before = session.revision;
    image_editor::activate(tool);
    if (before != session.revision && IsWindowVisible(translation_panel::window)) {
        ++revision;
        run(panelAction());
    }
}

std::optional<LRESULT> regionFrameInput(HWND wnd, UINT msg, WPARAM key, LPARAM value, POINT p) {
    using namespace image_editor;
    auto &region = *region_editor::session;
    EditorScope scope(region);
    switch (msg) {
    case WM_SETCURSOR: {
        POINT point{};
        GetCursorPos(&point);
        ScreenToClient(wnd, &point);
        const int tool = hitTool(point);
        if (!dragging && tool >= 0) {
            SetCursor(LoadCursorW(nullptr, region_editor::toolEnabled(static_cast<Tool>(tool)) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        const int edge = dragging ? gesture : selectionGesture(point, region.tool == Pan, panModifierHeld());
        if (edge) {
            SetCursor(LoadCursorW(nullptr, selectionCursor(edge)));
            return TRUE;
        }
        return procedure(wnd, msg, key, value);
    }
    case WM_LBUTTONDOWN: {
        const int tool = hitTool(p);
        if (tool >= 0) {
            if (region_editor::toolEnabled(static_cast<Tool>(tool))) {
                region.pressed = tool;
                SetCapture(wnd);
                InvalidateRect(wnd, &region.buttons[tool], FALSE);
            }
            return 0;
        }
        gesture = selectionGesture(p, region.tool == Pan, panModifierHeld());
        if (gesture) {
            finishTextInput(true);
            anchor = p;
            initialSelection = selection;
            dragging = true;
            ++revision;
            cancelTranslation();
            SetCapture(wnd);
            return 0;
        }
        return region.image ? procedure(wnd, msg, key, value) : 0;
    }
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
        if (dragging) {
            updateSelection(wnd, adjustSelection(p));
            region_editor::syncLayout();
            if (msg == WM_LBUTTONUP) {
                dragging = false;
                gesture = 0;
                ReleaseCapture();
                if (IsWindowVisible(translation_panel::window)) run(panelAction());
            }
            return 0;
        }
        if (msg == WM_LBUTTONUP && region.pressed >= 0) {
            const auto pressed = static_cast<Tool>(region.pressed);
            region.pressed = -1;
            ReleaseCapture();
            InvalidateRect(wnd, &region.buttons[pressed], FALSE);
            if (pressed == hitTool(p)) {
                // Closing the selection destroys its editor. Leave the scoped dispatch first.
                PostMessageW(wnd, region_editor::toolActivated, pressed, region_editor::generation);
            }
            return 0;
        }
        {
            const auto before = region.revision;
            const auto result = procedure(wnd, msg, key, value);
            if (before != region.revision && IsWindowVisible(translation_panel::window)) {
                ++revision;
                run(panelAction());
            }
            return result;
        }
    case WM_CAPTURECHANGED:
        if (dragging) {
            dragging = false;
            gesture = 0;
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return procedure(wnd, msg, key, value);
    case WM_MOUSELEAVE:
    case WM_COMMAND:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_KEYUP:
        return procedure(wnd, msg, key, value);
    case WM_KEYDOWN:
        if (key == VK_ESCAPE) return std::nullopt;
        if (key == VK_RETURN && !dragging && !region.dragging) {
            PostMessageW(wnd, region_editor::toolActivated, image_editor::Done, region_editor::generation);
        } else if (!dragging && GetKeyState(VK_CONTROL) < 0) {
            if (key == 'Z') runRegionTool(GetKeyState(VK_SHIFT) < 0 ? image_editor::Redo : image_editor::Undo);
            if (key == 'Y') runRegionTool(image_editor::Redo);
        } else if (!dragging && !region.dragging) {
            if (key == 'M') runRegionTool(image_editor::Mosaic);
            if (key == 'L') PostMessageW(owner, WM_COMMAND, Live, 0);
        }
        return 0;
    }
    return std::nullopt;
}

LRESULT CALLBACK frameProc(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
    RECT desktop{0, 0, width, height};
    if (region_editor::active()) {
        if (msg == region_editor::toolActivated) {
            if (UINT_PTR(value) == region_editor::generation)
                runRegionTool(static_cast<image_editor::Tool>(key));
            return 0;
        }
        if (auto result = regionFrameInput(wnd, msg, key, value, p)) return *result;
    }
    switch (msg) {
    case WM_TIMER:
        if (key == loadingTimer && stage == Stage::Recognizing)
            InvalidateRect(wnd, &loadingBounds, FALSE);
        return 0;
    case translation_panel::dismiss:
        cancelTranslation();
        translationPending = false;
        ++revision;
        translation_panel::clear();
        return 0;
    case translation_panel::changeDirection:
        ++revision;run(panelAction());return 0;
    case WM_SETCURSOR: {
        if (stage == Stage::ScrollReady) {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(wnd, &point);
            const int action = dragging ? gesture : selectionGesture(point, true);
            SetCursor(LoadCursorW(nullptr, action ? selectionCursor(action) : IDC_ARROW));
            return TRUE;
        }
        if (stage == Stage::Recognizing) {
            SetCursor(LoadCursorW(nullptr, IDC_APPSTARTING));
            return TRUE;
        }
        if (selectingRegion() && extractingSelection && extractCursor) {
            SetCursor(extractCursor);
            return TRUE;
        }
        POINT mouse;
        GetCursorPos(&mouse);
        ScreenToClient(wnd, &mouse);
        int handle = selectingRegion() ? 0 : hitHandle(mouse);
        LPCWSTR cursor = IDC_CROSS;
        RECT bar = toolbar(selection);
        if (!selectingRegion() && !dragging && PtInRect(&bar, mouse))
            cursor = actionEnabled(actionAt((mouse.x - bar.left) / cellWidth)) ? IDC_HAND : IDC_ARROW;
        else if (handle) {
            LPCWSTR cursors[] = {IDC_SIZENWSE, IDC_SIZENS,   IDC_SIZENESW, IDC_SIZEWE,  IDC_SIZEALL,
                                 IDC_SIZEWE,   IDC_SIZENESW, IDC_SIZENS,   IDC_SIZENWSE};
            cursor = cursors[handle - 2];
        } else if (stage == Stage::Redacting && PtInRect(&selection, mouse) && eraserCursor) {
            SetCursor(eraserCursor);
            return TRUE;
        } else if (stage == Stage::Editing && PtInRect(&selection, mouse))
            cursor = IDC_SIZEALL;
        SetCursor(LoadCursor(nullptr, cursor));
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HRGN updateRegion = (region_editor::active() || stage == Stage::ScrollReady) && frameBuffer ?
                            CreateRectRgn(0, 0, 0, 0) : nullptr;
        const bool clipped = updateRegion && GetUpdateRgn(wnd, updateRegion, FALSE) > NULLREGION &&
                             SelectClipRgn(frameBuffer, updateRegion) != ERROR;
        if (updateRegion) DeleteObject(updateRegion);
        HDC display = BeginPaint(wnd, &ps);
        HDC dc = frameBuffer ? frameBuffer : display;
        auto r = ps.rcPaint;
        if (snapshot) {
            BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   snapshot, r.left, r.top, SRCCOPY);
            if (stage == Stage::ScrollSelecting || stage == Stage::ScrollReady)
                paintScrollBackdrop(dc, r, &selection);
            else if (region_editor::active() || (stage == Stage::Selecting && !extractingSelection))
                tintOutsideRegionSelection(dc, r, selection);
            else if (stage == Stage::Selecting || stage == Stage::Recognizing)
                tintSelection(dc, r, selection);
        }
        auto paintMask = [&](RECT mask) {
            RECT clip{}, dirty{};
            if (mosaicDC && IntersectRect(&clip, &mask, &selection) &&
                IntersectRect(&dirty, &clip, &r))
                BitBlt(dc, dirty.left, dirty.top, dirty.right - dirty.left,
                       dirty.bottom - dirty.top, mosaicDC, dirty.left, dirty.top, SRCCOPY);
        };
        for (const auto &path : masks)
            for (const RECT &cell : path) paintMask(cell);
        if (dragging && stage == Stage::Redacting && !gesture)
            for (const RECT &cell : stroke) paintMask(cell);
        if (region_editor::active())
            region_editor::paint(dc, r);
        else if (stage == Stage::ScrollReady) {
            Gdiplus::Graphics graphics(dc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            Gdiplus::Color navy, white;
            navy.SetFromCOLORREF(theme::primary);
            white.SetFromCOLORREF(theme::background);
            region_editor::paintSelectionFrame(graphics, selection, navy, white);
        }
        else if (!IsRectEmpty(&selection) && !scrollSessionActive())
            decoration(dc, selection);
        RECT dirtyLoading{};
        if (stage == Stage::Recognizing && IntersectRect(&dirtyLoading, &r, &loadingBounds))
            drawRecognitionLoading(dc, loadingBounds);
        if (frameBuffer)
            BitBlt(display, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   frameBuffer, r.left, r.top, SRCCOPY);
        if (clipped) SelectClipRgn(frameBuffer, nullptr);
        EndPaint(wnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN: {
        if (stage == Stage::Recognizing) return 0;
        if (stage == Stage::ScrollReady) {
            gesture = selectionGesture(p, true);
            if (gesture) {
                anchor = p;
                initialSelection = selection;
                dragging = true;
                SetCapture(wnd);
            }
            return 0;
        }
        if (selectingRegion()) {
            updateSelection(wnd, windowAt(p));
            regionDrag = false;
        }
        if (!selectingRegion()) {
            RECT bar = toolbar(selection);
            if (PtInRect(&bar, p)) {
                UINT action = actionAt((p.x - bar.left) / cellWidth);
                if (actionEnabled(action))
                    run(action);
                return 0;
            }
        }
        gesture = selectingRegion() ? 0 : hitHandle(p);
        if (!gesture && stage == Stage::Editing && PtInRect(&selection, p))
            gesture = 1;
        if (gesture || selectingRegion() ||
            (stage == Stage::Redacting && PtInRect(&selection, p))) {
            cancelTranslation();
            ++revision;
            anchor = p;
            initialSelection = selection;
            dragging = true;
            if(IsWindowVisible(translation_panel::window)){
                translation_panel::setText(translation_panel::extracting ? app_language::tr(L"Release to update the extracted text.") : app_language::tr(L"Release to update the translation."), false);positionPanel();
            }
            stroke.clear();
            strokeTiles.clear();
            if (stage == Stage::Redacting && !gesture) {
                lastBrushPoint = p;
                RECT dirty = brushSegment(p,p);
                InvalidateRect(wnd,&dirty,FALSE);
            }
            SetCapture(wnd);
            invalidateDecorations(wnd, selection);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
        if (stage == Stage::ScrollReady) {
            if (dragging) {
                updateSelection(wnd, adjustSelection(p));
                moveScrollControls();
                if (msg == WM_LBUTTONUP) {
                    dragging = false;
                    gesture = 0;
                    ReleaseCapture();
                }
            }
            return 0;
        }
        if (selectingRegion() && !dragging && msg == WM_MOUSEMOVE) {
            updateSelection(wnd, windowAt(p));
            return 0;
        }
        if (dragging) {
            if (selectingRegion()) {
                int thresholdX = IsRectEmpty(&initialSelection) ? 1 : GetSystemMetrics(SM_CXDRAG);
                int thresholdY = IsRectEmpty(&initialSelection) ? 1 : GetSystemMetrics(SM_CYDRAG);
                regionDrag = regionDrag || std::abs(p.x - anchor.x) >= thresholdX ||
                             std::abs(p.y - anchor.y) >= thresholdY;
                if (regionDrag) updateSelection(wnd, rectangle(anchor, clampPoint(p, desktop)));
            } else if (gesture) {
                updateSelection(wnd, adjustSelection(p));
            } else {
                RECT dirty = brushSegment(lastBrushPoint,p);
                lastBrushPoint = p;
                if (!IsRectEmpty(&dirty)) InvalidateRect(wnd,&dirty,FALSE);
            }
            if (msg == WM_LBUTTONUP) {
                dragging = false;
                ReleaseCapture();
                if (selectingRegion()) {
                    if (IsRectEmpty(&selection))
                        closeFrame();
                    else if (stage == Stage::ScrollSelecting)
                        prepareScrolling();
                    else if (extractingSelection)
                        extractToClipboard();
                    else {
                        stage = Stage::Editing;
                        if (openRegionEditor()) InvalidateRect(wnd, nullptr, FALSE);
                    }
                    return 0;
                } else if (!gesture && !stroke.empty())
                    commitMask(std::move(stroke));
                gesture = 0;
                invalidateDecorations(wnd, selection);
                if(IsWindowVisible(translation_panel::window))run(panelAction());
            }
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (dragging) {
            dragging = false;
            if (selectingRegion()) {
                POINT cursor{};
                if (GetCursorPos(&cursor) && ScreenToClient(wnd, &cursor))
                    updateSelection(wnd, windowAt(cursor));
            }
            stroke.clear();
            strokeTiles.clear();
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    case WM_RBUTTONUP:
        closeFrame();
        return 0;
    case WM_KEYDOWN:
        if (key == VK_ESCAPE)
            closeFrame();
        else if (!dragging && stage != Stage::Recognizing && !scrollSessionActive()) {
            if (key == VK_RETURN)
                run(Copy);
            if (key == 'S')
                run(Save);
            if (key == 'L' && stage == Stage::Editing)
                run(Live);
            if (key == 'M')
                run(Mask);
            if (key == 'Z' && GetKeyState(VK_CONTROL) < 0)
                run(GetKeyState(VK_SHIFT) < 0 ? Redo : Undo);
            if (key == 'Y' && GetKeyState(VK_CONTROL) < 0)
                run(Redo);
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_CLOSE:
        closeFrame();
        return 0;
    }
    return DefWindowProcW(wnd, msg, key, value);
}
LRESULT CALLBACK ownerProc(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    if (msg == WM_TIMER && key == scrollTimer) {
        if (stage == Stage::Scrolling) {
            const auto result = sampleScrolling();
            if (result == scroll_capture::Result::Added && scrollPreview)
                InvalidateRect(scrollPreview, nullptr, FALSE);
        }
        return 0;
    }
    if (msg == WM_TIMER && key == clipboardTimer) {
        if (stage == Stage::Recognizing && !clipboardText.empty()) {
            const bool copied = copyText(clipboardText);
            if (copied || --clipboardAttempts == 0) {
                toast::show(reader, copied ? app_language::tr(L"Text copied.") : app_language::tr(L"Could not copy text. Try again."),
                            copied ? toast::Kind::Success : toast::Kind::Error);
                closeFrame();
            }
        }
        return 0;
    }
    if (msg == translationDone || (msg == WM_TIMER && key == translationTimer)) {
        std::wstring result;
        unsigned version;
        bool copyResult, completed;
        {
            std::lock_guard<std::mutex> lock(resultMutex);
            if (!workerReady) return 0;
            result.swap(workerText);
            version = workerRevision;
            copyResult = workerClipboard;
            completed = workerCompleted;
            workerReady = false;
        }
        translationWorker.join();
        cancelEvent.close();
        KillTimer(wnd, translationTimer);
        if (pendingClipboardImage) {
            auto image = pendingClipboardImage;
            pendingClipboardImage = nullptr;
            if (!startTextWorker(image, false, translation::Operation::Extract, true))
                closeFrame();
            return 0;
        }
        if (copyResult && version == revision && stage == Stage::Recognizing) {
            const bool hasText = completed && !result.empty();
            const bool copied = hasText && copyText(result);
            if (hasText && !copied && SetTimer(wnd, clipboardTimer, 35, nullptr)) {
                clipboardAttempts = 8;
                clipboardText = std::move(result);
            } else {
                toast::show(reader, copied ? app_language::tr(L"Text copied.") : hasText ? app_language::tr(L"Could not copy text. Try again.") : app_language::tr(L"No text found."),
                            copied ? toast::Kind::Success : toast::Kind::Error);
                closeFrame();
            }
            return 0;
        }
        if(IsWindowVisible(translation_panel::window) && !dragging){
            if(translationPending)run(panelAction());
            else if(!copyResult && version==revision){
                translation_panel::setText(result.empty() ? app_language::tr(L"Could not process the text.") : result, !result.empty());positionPanel();
            }
        }
        return 0;
    }
    const UINT trayAction = msg == trayEvent ? (trayVersion4 ? LOWORD(value) : UINT(value)) : 0;
    if (msg == showWorkbenchMessage || trayAction == NIN_SELECT || trayAction == NIN_KEYSELECT ||
        (!trayVersion4 && trayAction == WM_LBUTTONUP)) {
        if (tray_popup::window) DestroyWindow(tray_popup::window);
        if (stage != Stage::Idle) closeFrame();
        showWorkbench();
        return 0;
    }
    if (trayAction == WM_CONTEXTMENU || (!trayVersion4 && trayAction == WM_RBUTTONUP)) {
        trayMenu({GET_X_LPARAM(key), GET_Y_LPARAM(key)});
        return 0;
    }
    if (msg == WM_HOTKEY) {
        if (tray_popup::window) DestroyWindow(tray_popup::window);
        for (int i = 0; i < shortcutCount; ++i)
            if (hotkeyIds[i] && int(key) == hotkeyIds[i]) {
                run(shortcutCommands[i]);
                break;
            }
        return 0;
    }
    if (msg == WM_COMMAND) {
        run(LOWORD(key));
        return 0;
    }
    return DefWindowProcW(wnd, msg, key, value);
}
} // namespace
int WINAPI wWinMain(_In_ HINSTANCE app, _In_opt_ HINSTANCE, _In_ PWSTR args, _In_ int) {
    eraserCursor = LoadCursorW(app, MAKEINTRESOURCEW(102));
    extractCursor = LoadCursorW(app, MAKEINTRESOURCEW(103));
    if (!wcscmp(args, L"--self-test")) {
        const RECT desktop{0, 0, 1280, 800}, scrollArea{360, 120, 1020, 620};
        const auto controls = findScrollBar(scrollArea, desktop);
        const auto livePreview = findScrollPreview(scrollArea, desktop, controls);
        RECT obstruction{};
        if (controls.top != scrollArea.bottom + scrollPanelGap || livePreview.right >= scrollArea.left ||
            IsRectEmpty(&livePreview) || IntersectRect(&obstruction, &scrollArea, &controls) ||
            IntersectRect(&obstruction, &scrollArea, &livePreview))
            return 25;
        const RECT leftEdge{0, 100, 850, 550};
        if (findScrollPreview(leftEdge, desktop, findScrollBar(leftEdge, desktop)).left <= leftEdge.right)
            return 25;
        const auto readyButtons = scrollButtons(true), activeButtons = scrollButtons(false);
        if (IsRectEmpty(&readyButtons[0]) || !IsRectEmpty(&readyButtons[1]) ||
            IsRectEmpty(&activeButtons[0]) || IsRectEmpty(&activeButtons[1]))
            return 25;
        auto screenMask = scrollMaskRegion({-100, -20, 180, 140}, {-90, 2, -26, 74});
        if (!screenMask) return 25;
        const bool outsideOnly = PtInRegion(screenMask, 9, 22) && PtInRegion(screenMask, 74, 93) &&
                                 !PtInRegion(screenMask, 10, 22) && !PtInRegion(screenMask, 73, 93);
        DeleteObject(screenMask);
        if (!outsideOnly) return 25;
        scroll_capture::Session stitch;
        stitch.w = 64;
        stitch.h = 72;
        auto makeScrollViewport = [&](int offset) {
            std::vector<DWORD> result(size_t(stitch.w) * stitch.h);
            for (int row = 0; row < stitch.h; ++row) {
                const DWORD tone = row < 5 ? 200u : row >= stitch.h - 5 ? 220u : DWORD(row + offset);
                std::fill_n(result.data() + size_t(row) * stitch.w, stitch.w, tone);
            }
            return result;
        };
        const auto firstViewport = makeScrollViewport(0), secondViewport = makeScrollViewport(20),
                   thirdViewport = makeScrollViewport(40);
        if (stitch.addFrame(firstViewport.data()) != scroll_capture::Result::Same ||
            stitch.addFrame(secondViewport.data()) != scroll_capture::Result::Added ||
            stitch.addFrame(thirdViewport.data()) != scroll_capture::Result::Added ||
            stitch.addFrame(secondViewport.data(), true) != scroll_capture::Result::Gap || stitch.total != 112)
            return 25;
        HGLOBAL stitched = stitch.exportDib();
        if (!stitched) return 25;
        auto stitchedHeader = static_cast<const BITMAPINFOHEADER *>(GlobalLock(stitched));
        bool continuous = stitchedHeader && stitchedHeader->biHeight == 112;
        if (continuous) {
            const auto stitchedPixels = reinterpret_cast<const DWORD *>(stitchedHeader + 1);
            for (int y = 5; y < 107; ++y)
                continuous = continuous && (stitchedPixels[size_t(111 - y) * 64] & 0xffffff) == DWORD(y);
        }
        if (stitchedHeader) GlobalUnlock(stitched);
        GlobalFree(stitched);
        stitch.reset();
        if (!continuous) return 25;
        stitch.w = 240;
        stitch.h = 180;
        auto makeArticleFrame = [&](int offset, DWORD animation) {
            std::vector<DWORD> result(size_t(stitch.w) * stitch.h, 0xffffff);
            for (int y = 0; y < stitch.h; ++y) {
                for (int x = 0; x < stitch.w; ++x) {
                    DWORD &pixel = result[size_t(y) * stitch.w + x];
                    if (y < 18 || y >= stitch.h - 10) {
                        pixel = 0x242424;
                    } else if (x >= 154) {
                        pixel = animation ^ (DWORD(y) << 12);
                    } else if ((y + offset) % 16 < 9) {
                        const unsigned glyph = unsigned(y + offset) * 48271u + unsigned(x / 3) * 7919u;
                        if (((glyph ^ (glyph >> 7)) & 7u) < 3) pixel = 0x161616;
                    }
                }
            }
            return result;
        };
        const auto articleStart = makeArticleFrame(0, 0x880000),
                   animatedArticle = makeArticleFrame(0, 0x6600),
                   articleNext = makeArticleFrame(131, 0xff00),
                   articleEnd = makeArticleFrame(197, 0xaa8800);
        if (stitch.addFrame(articleStart.data()) != scroll_capture::Result::Same ||
            stitch.addFrame(animatedArticle.data()) != scroll_capture::Result::Same ||
            stitch.addFrame(articleNext.data()) != scroll_capture::Result::Added ||
            stitch.addFrame(articleEnd.data()) != scroll_capture::Result::Added || stitch.total != 377)
            return 25;
        stitch.reset();
        windowTargets = {{20, 20, 80, 80}, {0, 0, 100, 100}};
        RECT front = windowAt({30, 30}), back = windowAt({10, 10}), outside = windowAt({100, 100});
        if (!EqualRect(&front, &windowTargets[0]) || !EqualRect(&back, &windowTargets[1]) ||
            !IsRectEmpty(&outside)) return 15;
        windowTargets.clear();
        const DWORD edge[]{0, 0, 0, 0xffffff, 0xffffff, 0xffffff};
        DWORD softened[ARRAYSIZE(edge)]{};
        capture_cards::gaussianPass(edge, softened, ARRAYSIZE(edge), 1, true);
        if (softened[2] == 0 || softened[3] == 0xffffff || softened[2] >= softened[3]) return 13;
        DWORD rounded[20 * 20];
        std::fill_n(rounded, ARRAYSIZE(rounded), DWORD(0xffffff));
        capture_cards::roundPreview(rounded, 20, 20);
        auto partialAlpha = [](DWORD pixel) { return pixel > 0 && pixel < 0xffffffff; };
        if (rounded[0] || rounded[210] != 0xffffffff ||
            std::none_of(rounded, rounded + ARRAYSIZE(rounded), partialAlpha)) return 14;
        width = 4;
        height = 3;
        BYTE sample[48];
        memset(sample, 127, sizeof(sample));
        pixels = sample;
        selection = rectangle({4, 3}, {1, 1});
        BYTE mosaicSample[48]{};
        mosaicPixels = mosaicSample;
        masks = {{{2, 2, 4, 3}}};
        HGLOBAL output = flatten();
        if (!output)
            return 3;
        auto h = static_cast<BITMAPINFOHEADER *>(GlobalLock(output));
        if (!h) { GlobalFree(output); return 3; }
        auto bytes = reinterpret_cast<BYTE *>(h + 1);
        bool valid = h->biWidth == 3 && h->biHeight == 2 && bytes[0] == 127 && bytes[4] == 0 &&
                     bytes[8] == 0 && bytes[11] == 255 && bytes[16] == 127;
        GlobalUnlock(output);
        GlobalFree(output);
        valid = valid && extractCursor && eraserCursor && stepMaskHistory(Undo) && masks.empty() &&
                stepMaskHistory(Redo) && masks.size() == 1 && !stepMaskHistory(Redo);
        stepMaskHistory(Undo);
        commitMask({{1, 1, 2, 2}});
        valid = valid && !stepMaskHistory(Redo) && masks.size() == 1;
        // A fast L-shaped drag covers both legs, leaving its interior intact.
        masks.clear();
        width = height = 100;
        selection = {3, 3, 97, 97};
        std::vector<BYTE> original(100*100*4,127), covered(original.size(),0);
        pixels = original.data();
        mosaicPixels = covered.data();
        brushSegment({3,3},{85,3});
        brushSegment({85,3},{85,85});
        commitMask(std::move(stroke));
        strokeTiles.clear();
        auto curved = flatten();
        auto image = curved ? static_cast<BITMAPINFOHEADER *>(GlobalLock(curved)) : nullptr;
        if (!image) return 3;
        auto channel = [&](int x, int y) {
            return reinterpret_cast<BYTE *>(image+1)[4*((96-y)*94+x-3)];
        };
        valid = valid && channel(3,3)==0 && channel(45,3)==0 && channel(85,50)==0 &&
                channel(85,85)==0 && channel(45,50)==127 && masks.front().front().left==3;
        GlobalUnlock(curved);
        GlobalFree(curved);
        valid = valid && stepMaskHistory(Undo) && masks.empty() && stepMaskHistory(Redo);
        masks.clear();
        undoneMasks.clear();
        mosaicPixels = nullptr;
        Gdiplus::GdiplusStartupInput init;
        ULONG_PTR graphicsToken;
        if (Gdiplus::GdiplusStartup(&graphicsToken, &init, nullptr) != Gdiplus::Ok)
            return 6;
        {
            const SIZE menuSize{320, 260};
            const RECT work{-1280, 0, 0, 720};
            const auto above = tray_popup::place({-80, 720, -56, 744}, work, menuSize, 8);
            const auto below = tray_popup::place({-1270, 5, -1246, 29}, work, menuSize, 8);
            const int inset = tray_popup::shadow.inset;
            valid = valid && above.x + inset + menuSize.cx == -56 && above.y + inset + menuSize.cy == 712 &&
                    below.x + inset == work.left && below.y + inset == 37;
            tray_popup::entries.resize(7);
            tray_popup::scale = 1.5f;
            tray_popup::width = 320;
            auto at = [&](float x, float y) {
                return tray_popup::hitRow({inset + LONG(x * tray_popup::scale), inset + LONG(y * tray_popup::scale)});
            };
            for (int i = 0; i < 7; ++i)
                valid = valid && at(30, tray_popup::rowTop(i, 7) + 10) == i;
            valid = valid && at(4, 20) == -1 && at(30, 42) == -1 &&
                    at(30, tray_popup::rowTop(5, 7) - 3) == -1;
            tray_popup::entries[0] = {Workbench, tray_popup::Icon::Workbench, L"Workbench", {}};
            tray_popup::entries[1] = {Region, tray_popup::Icon::Region, L"Region capture", L"Ctrl+Shift+S"};
            tray_popup::body = {480, LONG((tray_popup::rowTop(6, 7) + tray_popup::rowHeight +
                                          tray_popup::padding) * tray_popup::scale)};
            tray_popup::destination = {100, 100};
            HWND testOwner = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, app, nullptr);
            valid = valid && testOwner;
            if (testOwner) {
                for (UINT dismiss : {UINT(WM_KEYDOWN), UINT(WM_ACTIVATE), UINT(WM_LBUTTONUP)}) {
                    HWND popup = tray_popup::window = tray_popup::createWindow(testOwner, tray_popup::destination);
                    valid = valid && popup;
                    if (!popup) break;
                    valid = valid && tray_popup::render(popup);
                    tray_popup::selected = tray_popup::pressed = -1;
                    SendMessageW(popup, WM_KEYDOWN, VK_DOWN, 0);
                    valid = valid && tray_popup::selected == 0;
                    const LPARAM rowPoint = MAKELPARAM(inset + 60, inset +
                        LONG((tray_popup::rowTop(1, 7) + 10) * tray_popup::scale));
                    SendMessageW(popup, WM_MOUSEMOVE, 0, rowPoint);
                    valid = valid && tray_popup::selected == 1;
                    if (dismiss == WM_LBUTTONUP) SendMessageW(popup, WM_LBUTTONDOWN, MK_LBUTTON, rowPoint);
                    SendMessageW(popup, dismiss, dismiss == WM_KEYDOWN ? VK_ESCAPE : 0, rowPoint);
                    valid = valid && !tray_popup::window;
                    if (IsWindow(popup)) DestroyWindow(popup);
                    if (dismiss == WM_LBUTTONUP) {
                        MSG command{};
                        const bool found = PeekMessageW(&command, testOwner, WM_COMMAND, WM_COMMAND, PM_REMOVE) != 0;
                        valid = valid && found && command.wParam == Region;
                    }
                }
                tray_popup::keyboardMenu = false;
                if (HWND popup = tray_popup::window = tray_popup::createWindow(testOwner, tray_popup::destination)) {
                    valid = valid && (GetWindowLongPtrW(popup, GWL_EXSTYLE) & WS_EX_NOACTIVATE) &&
                            SendMessageW(popup, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE;
                    SendMessageW(popup, WM_ACTIVATE, WA_INACTIVE, 0);
                    valid = valid && tray_popup::window == popup;
                    if (tray_popup::window) SendMessageW(popup, WM_CANCELMODE, 0, 0);
                    valid = valid && !tray_popup::window;
                } else valid = false;
                tray_popup::keyboardMenu = true;
                DestroyWindow(testOwner);
            }
            tray_popup::entries.clear();
        }
        {
            Gdiplus::Bitmap disabledGlyph(20, 20, PixelFormat32bppARGB);
            {
                Gdiplus::Graphics graphics(&disabledGlyph);
                graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
                Gdiplus::Color navy;
                navy.SetFromCOLORREF(theme::primary);
                image_editor::icon(graphics, image_editor::Highlighter,
                                   Gdiplus::Color(112, navy.GetR(), navy.GetG(), navy.GetB()));
            }
            Gdiplus::Color side, overlap;
            disabledGlyph.GetPixel(2, 10, &side);
            disabledGlyph.GetPixel(5, 9, &overlap);
            valid = valid && side.GetA() == 112 && overlap.GetA() == side.GetA();
            Gdiplus::Bitmap buttons(scrollBarWidth, scrollBarHeight, PixelFormat32bppPARGB);
            {
                Gdiplus::Graphics g(&buttons);
                paintScrollButtons(g, false);
            }
            Gdiplus::Color gap, corner, button;
            buttons.GetPixel(62, scrollBarHeight / 2, &gap);
            buttons.GetPixel(0, 0, &corner);
            buttons.GetPixel(20, scrollBarHeight / 2, &button);
            valid = valid && gap.GetA() == 255 && corner.GetA() == 0 && button.GetA() == 255;
        }
        {
            constexpr int previewWidth = 270, previewHeight = 88;
            const RECT layout{0, 0, previewWidth, previewHeight};
            capture_cards::Card sampleCard;
            std::vector<DWORD> overlayPixels(previewWidth * previewHeight, 0x202020);
            capture_cards::paintSmoothOverlay(sampleCard, overlayPixels.data(), layout);
            RECT copyBounds = capture_cards::button(capture_cards::Copy, layout);
            auto shade = [&](int x, int y) { return overlayPixels[size_t(y) * previewWidth + x] & 255; };
            valid = valid && shade((copyBounds.left + copyBounds.right) / 2, copyBounds.top + 3) > 220 &&
                    shade(copyBounds.left, copyBounds.top) < 40;
            bool smoothEdge = false;
            for (int y = copyBounds.top; y < copyBounds.top + 10; ++y)
                for (int x = copyBounds.left; x < copyBounds.left + 12; ++x)
                    smoothEdge |= shade(x, y) > 40 && shade(x, y) < 220;
            valid = valid && smoothEdge;
            sampleCard.pinned = true;
            sampleCard.source = {540, 176};
            std::fill(overlayPixels.begin(), overlayPixels.end(), 0x606060);
            capture_cards::paintSmoothOverlay(sampleCard, overlayPixels.data(), layout);
            RECT badge = capture_cards::zoomBadge(layout);
            valid = valid && capture_cards::zoomLabel(sampleCard.source, layout) == L"50%" &&
                    shade(badge.left + 10, badge.top + 5) < 96 &&
                    shade(previewWidth / 2, previewHeight - 5) == 96;
        }
        width = 48;
        height = 48;
        snapshot = CreateCompatibleDC(nullptr);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), 48, -48, 1, 32, BI_RGB, 48 * 48 * 4};
        void *buffer = nullptr;
        bitmap = CreateDIBSection(snapshot, &info, DIB_RGB_COLORS, &buffer, nullptr, 0);
        if (!snapshot || !bitmap || !buffer)
            return 7;
        oldBitmap = SelectObject(snapshot, bitmap);
        pixels = static_cast<BYTE *>(buffer);
        if (!PatBlt(snapshot, 0, 0, 48, 48, WHITENESS) ||
            !PatBlt(snapshot, 0, 0, 24, 48, BLACKNESS) ||
            !PatBlt(snapshot, 36, 0, 1, 48, BLACKNESS) || !GdiFlush())
            return 7;
        HDC preview = CreateCompatibleDC(snapshot);
        HBITMAP previewBitmap = CreateDIBSection(snapshot, &info, DIB_RGB_COLORS, &buffer, nullptr, 0);
        if (!preview || !previewBitmap) return 7;
        auto previous = SelectObject(preview, previewBitmap);
        BitBlt(preview, 0, 0, 48, 48, snapshot, 0, 0, SRCCOPY);
        tintSelection(preview, {0, 0, 48, 48}, {26, 0, 34, 48});
        valid = valid && GetPixel(preview, 30, 24) != RGB(255, 255, 255) &&
                GetPixel(preview, 24, 24) == RGB(255, 255, 255) &&
                GetPixel(snapshot, 30, 24) == RGB(255, 255, 255);
        BitBlt(preview, 0, 0, 48, 48, snapshot, 0, 0, SRCCOPY);
        tintOutsideScrollSelection(preview, {0, 0, 48, 48}, {26, 0, 34, 48});
        const BYTE maskedWhite = 255 - scrollMaskOpacity;
        valid = valid && GetPixel(preview, 25, 24) == RGB(maskedWhite, maskedWhite, maskedWhite) &&
                GetPixel(preview, 26, 24) == RGB(255, 255, 255) &&
                GetPixel(preview, 33, 24) == RGB(255, 255, 255) &&
                GetPixel(preview, 34, 24) == RGB(maskedWhite, maskedWhite, maskedWhite);
        BitBlt(preview, 0, 0, 48, 48, snapshot, 0, 0, SRCCOPY);
        tintOutsideRegionSelection(preview, {0, 0, 48, 48}, {26, 0, 34, 48});
        const auto regionShade = GetPixel(preview, 25, 24);
        valid = valid && GetRValue(regionShade) < 255 && GetRValue(regionShade) > maskedWhite &&
                GetPixel(preview, 26, 24) == RGB(255, 255, 255) &&
                GetPixel(preview, 34, 24) == regionShade;
        prepareScrollBackdrop();
        BitBlt(preview, 0, 0, 48, 48, snapshot, 0, 0, SRCCOPY);
        const RECT opening{26, 0, 34, 48};
        paintScrollBackdrop(preview, {0, 0, 48, 48}, &opening);
        valid = valid && scrollBackdropSize.cx == 24 &&
                GetRValue(GetPixel(preview, 22, 24)) > 0 &&
                GetRValue(GetPixel(preview, 24, 24)) < maskedWhite &&
                GetPixel(preview, 26, 24) == RGB(255, 255, 255);
        scrollBackdrop.clear();
        scrollBackdropSize = {};
        SelectObject(preview, previous);
        DeleteObject(previewBitmap);
        DeleteDC(preview);
        valid = valid && prepareMosaic();
        if (mosaicPixels)
            valid = valid && GetPixel(mosaicDC, 23, 10) == GetPixel(mosaicDC, 24, 10) &&
                    GetPixel(mosaicDC, 24, 10) != GetPixel(snapshot, 24, 10);
        initialSelection = {5, 5, 25, 25};
        anchor = {10, 10};
        gesture = 1;
        RECT moved = adjustSelection({-100, 100});
        valid =
            valid && moved.left == 0 && moved.top == 28 && moved.right == 20 && moved.bottom == 48;
        gesture = 10;
        RECT resized = adjustSelection({16, 20});
        valid = valid && resized.right == 31 && resized.bottom == 35;
        if (mosaicDC)
            DeleteDC(mosaicDC);
        if (mosaicBitmap)
            DeleteObject(mosaicBitmap);
        valid = valid && capture_cards::registerWindow(app);
        selection = {24, 0, 32, 8};
        HGLOBAL duplicate = flatten();
        if (!duplicate) return 11;
        showCaptureCard();
        auto &cards = capture_cards::cards;
        if (cards.size() != 1) return 11;
        auto &first = *cards.front();
        auto &dock = capture_cards::docks.at(first.monitor);
        valid = valid && dock.collapsed && IsWindowVisible(dock.window) && first.incomingToDock;
        capture_cards::updateIncomingDockFlight(first, first.motionStart + capture_cards::dockFlightMs);
        valid = valid && !IsWindowVisible(first.window);
        const auto finishDock = [&] {
            capture_cards::updateDockFlight(dock, dock.started + capture_cards::dockFlightMs + 144);
        };
        capture_cards::toggleDock(dock);
        finishDock();
        RECT left{}, right{}, second{};
        GetWindowRect(first.window, &left);
        RECT cardArea = capture_cards::workArea(first.monitor);
        // The capture overlay has released its snapshot, while the card retains the original.
        valid = valid && !pixels && left.left == cardArea.left + capture_cards::margin;
        auto cardPixels = static_cast<const BITMAPINFOHEADER *>(GlobalLock(first.image));
        if (!cardPixels) return 11;
        valid = valid && cardPixels->biWidth == 8 && cardPixels->biHeight == 8 &&
                reinterpret_cast<const BYTE *>(cardPixels + 1)[0] == 255;
        GlobalUnlock(first.image);
        if (FAILED(OleInitialize(nullptr)) || !capture_cards::prepareDragDirectory()) return 12;
        auto dropPath = capture_cards::dragDirectory + L"\\test.png";
        capture_cards::droppedFiles.push_back(dropPath);
        IDataObject *dropData = nullptr;
        valid = valid && savePng(first.image, dropPath.c_str()) &&
                SUCCEEDED(capture_cards::fileDropData(dropPath.c_str(), &dropData));
        if (dropData) {
            FORMATETC files{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
            STGMEDIUM medium{};
            if (SUCCEEDED(dropData->GetData(&files, &medium))) {
                wchar_t result[MAX_PATH]{};
                valid = valid && DragQueryFileW(static_cast<HDROP>(medium.hGlobal), 0,
                                                result, ARRAYSIZE(result)) && dropPath == result;
                ReleaseStgMedium(&medium);
            } else valid = false;
            dropData->Release();
        }
        OleUninitialize();
        if (!capture_cards::show(owner, duplicate, first.source, first.monitor)) return 11;
        auto &nextCard = *cards.back();
        capture_cards::showFeedback(nextCard, capture_cards::Copy);
        nextCard.feedbackStart -= capture_cards::feedbackPulseMs / 2;
        valid = valid && capture_cards::buttonScale(nextCard, capture_cards::Copy) > 1.0f &&
                capture_cards::buttonScale(nextCard, capture_cards::Save) == 1.0f;
        nextCard.feedbackStart -= capture_cards::feedbackHoldMs;
        SendMessageW(nextCard.window, WM_TIMER, capture_cards::feedbackTimer, 0);
        valid = valid && nextCard.feedbackButton == -1;
        GetWindowRect(first.window, &left);
        GetWindowRect(nextCard.window, &second);
        valid = valid && cards.size() == 2 && left.bottom == cardArea.bottom - capture_cards::margin -
                ui_button::textButtonHeight - capture_cards::dockGap &&
                second.left == left.left && second.bottom + capture_cards::gap == left.top &&
                (GetWindowLongPtrW(nextCard.window, GWL_EXSTYLE) & WS_EX_TOPMOST) &&
                IsWindowVisible(nextCard.shadow) && nextCard.shadowSize.cx > 0 &&
                nextCard.renderedSize.cx == second.right - second.left;
        const auto beforeDock = cards.size();
        capture_cards::toggleDock(dock);
        valid = valid && dock.collapsed && dock.animating && first.dockPreview && nextCard.dockPreview;
        finishDock();
        valid = valid && !dock.animating && cards.size() == beforeDock && IsWindowVisible(dock.window) &&
                !IsWindowVisible(first.window) && !IsWindowVisible(nextCard.shadow) &&
                dock.anchor.bounds.left == cardArea.left;
        HGLOBAL closedDockImage{};
        {
            Gdiplus::Bitmap closedDockFixture(8, 8, PixelFormat32bppARGB);
            closedDockImage = image_editor::bitmapToDib(closedDockFixture);
        }
        const bool queuedWhileClosed = closedDockImage &&
            capture_cards::show(dock.window, closedDockImage, {8, 8}, first.monitor,
                                {cardArea.left + 220, cardArea.top + 200, cardArea.left + 260, cardArea.top + 240});
        valid = valid && queuedWhileClosed && dock.collapsed && !dock.animating &&
                cards.size() == beforeDock + 1 && cards.back()->incomingToDock && IsWindowVisible(cards.back()->window);
        if (queuedWhileClosed) {
            auto &incoming = *cards.back();
            RECT start{}, inFlight{};
            GetWindowRect(incoming.window, &start);
            capture_cards::updateIncomingDockFlight(incoming, incoming.motionStart + capture_cards::dockFlightMs * 3 / 4);
            GetWindowRect(incoming.window, &inFlight);
            valid = valid && inFlight.right - inFlight.left < start.right - start.left &&
                    IsWindowVisible(incoming.window);
            capture_cards::updateIncomingDockFlight(incoming, incoming.motionStart + capture_cards::dockFlightMs);
            valid = valid && !incoming.incomingToDock && !IsWindowVisible(incoming.window) && dock.collapsed;
        }
        capture_cards::updateDockHover(dock, dock.hoverStarted + capture_cards::dockHoverMs);
        RECT visibleLogo{};
        valid = valid && IntersectRect(&visibleLogo, &dock.controlBounds, &cardArea) &&
                visibleLogo.right - visibleLogo.left == capture_cards::dockSize / 2;
        dock.hovered = true;
        capture_cards::animateDockHover(dock);
        SendMessageW(dock.window, WM_MOUSELEAVE, 0, 0);
        valid = valid && dock.hovered && capture_cards::insideDockHoverArea(dock, {visibleLogo.left, visibleLogo.top}) &&
                !capture_cards::insideDockHoverArea(dock, {visibleLogo.right + capture_cards::dockSize, visibleLogo.top});
        capture_cards::updateDockHover(dock, dock.hoverStarted + capture_cards::dockHoverMs);
        valid = valid && EqualRect(&dock.controlBounds, &dock.anchor.bounds);
        const LONG middle = (cardArea.top + cardArea.bottom) / 2;
        const RECT nearRight{cardArea.right - 48, middle, cardArea.right - 10, middle + capture_cards::dockSize};
        dock.anchor = capture_cards::snapDock(nearRight);
        valid = valid && dock.anchor.bounds.right == cardArea.right;
        capture_cards::toggleDock(dock);
        valid = valid && !dock.collapsed && dock.animating && first.dockPreview;
        finishDock();
        if (queuedWhileClosed) {
            valid = valid && IsWindowVisible(cards.back()->window);
            capture_cards::close(*cards.back());
        }
        valid = valid && !dock.animating && IsWindowVisible(first.window) && IsWindowVisible(nextCard.shadow) &&
                dock.controlBounds.left + dock.controlBounds.right == first.layout.left + first.layout.right &&
                dock.controlBounds.bottom == cardArea.bottom - capture_cards::margin &&
                dock.controlBounds.bottom - dock.controlBounds.top == ui_button::textButtonHeight;
        ValidateRect(first.window, nullptr);
        ValidateRect(nextCard.window, nullptr);
        capture_cards::scrollPreviews(first.monitor, WHEEL_DELTA);
        capture_cards::scrollPreviews(first.monitor, -WHEEL_DELTA);
        valid = valid && capture_cards::previewOffset.at(first.monitor) == 0 &&
                !GetUpdateRect(first.window, nullptr, FALSE) && !GetUpdateRect(nextCard.window, nullptr, FALSE);
        capture_cards::pin(first);
        capture_cards::pin(nextCard);
        GetWindowRect(first.window, &right);
        valid = valid && first.motion == capture_cards::Motion::Entering && right.left > first.layout.left;
        for (auto &card : cards) {
            card->motionStart -= capture_cards::enterMs;
            SendMessageW(card->window, WM_TIMER, capture_cards::motionTimer, 0);
        }
        GetWindowRect(first.window, &right);
        GetWindowRect(cards.back()->window, &second);
        valid = valid && cards.size() == 2 && right.right == cardArea.right - capture_cards::margin &&
                right.right - right.left == capture_cards::pinnedWidth &&
                right.bottom - right.top <= capture_cards::pinnedMaxHeight &&
                second.right == right.right && second.top == right.bottom + capture_cards::gap;
        capture_cards::requestClose(first);
        valid = valid && first.motion == capture_cards::Motion::Leaving;
        first.motionStart -= capture_cards::leaveMs - 30;
        SendMessageW(first.window, WM_TIMER, capture_cards::motionTimer, 0);
        GetWindowRect(first.window, &right);
        valid = valid && right.left > first.layout.left;
        first.motionStart -= capture_cards::leaveMs;
        SendMessageW(first.window, WM_TIMER, capture_cards::motionTimer, 0);
        GetWindowRect(cards.front()->window, &second);
        valid = valid && cards.size() == 1 && second.top == cardArea.top + capture_cards::margin;
        overlay = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0,
                                  nullptr, nullptr, app, nullptr);
        if (!overlay) return 16;
        begin(CaptureKind::Full);
        const RECT fullDesktop{0, 0, width, height};
        valid = valid && stage == Stage::Editing && region_editor::active() && cards.size() == 1 &&
                EqualRect(&selection, &fullDesktop);
        if (!region_editor::active()) return 16;
        finishRegionCapture([](HGLOBAL image, HWND) { return GlobalSize(image) > sizeof(BITMAPINFOHEADER); });
        DestroyWindow(overlay);
        overlay = nullptr;
        if (cards.size() != 2) return 16;
        auto &floating = *cards.front();
        auto &leftCard = *cards.back();
        valid = valid && dock.collapsed && leftCard.incomingToDock;
        capture_cards::toggleDock(dock);
        finishDock();
        RECT pinnedClient{};
        GetClientRect(floating.window, &pinnedClient);
        valid = valid && capture_cards::hitButton(floating, pinnedClient, {12, 12}) == capture_cards::Close &&
                capture_cards::hitButton(floating, pinnedClient, {pinnedClient.right - 12, 12}) == capture_cards::Pin &&
                capture_cards::hitButton(floating, pinnedClient, {pinnedClient.right / 2, pinnedClient.bottom / 2}) < 0;
        floating.dragOrigin = {10, 10};
        floating.screenDragOrigin = {second.left + 10, second.top + 10};
        capture_cards::movePin(floating, {leftCard.layout.left + 10, leftCard.layout.top + 10});
        capture_cards::finishPinDrag(floating);
        RECT movedPin = floating.layout;
        capture_cards::arrange(floating.monitor);
        bool abovePreview = false;
        for (HWND above = GetWindow(leftCard.window, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV))
            if (above == floating.window) { abovePreview = true; break; }
        valid = valid && floating.manuallyPositioned && EqualRect(&movedPin, &floating.layout) &&
                floating.layout.left == leftCard.layout.left && abovePreview;
        POINT zoomAt{(movedPin.left + movedPin.right) / 2, (movedPin.top + movedPin.bottom) / 2};
        capture_cards::zoomPin(floating, zoomAt, WHEEL_DELTA);
        LONG enlarged = floating.layout.right - floating.layout.left;
        valid = valid && enlarged > movedPin.right - movedPin.left;
        capture_cards::zoomPin(floating, zoomAt, -WHEEL_DELTA);
        valid = valid && floating.layout.right - floating.layout.left < enlarged;
        GetClientRect(floating.window, &pinnedClient);
        RECT zoomControl = capture_cards::zoomBadge(pinnedClient);
        POINT onZoom{(zoomControl.left + zoomControl.right) / 2, (zoomControl.top + zoomControl.bottom) / 2};
        valid = valid && capture_cards::hitButton(floating, pinnedClient, onZoom) == capture_cards::Zoom;
        floating.hovered = true;
        SendMessageW(floating.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(onZoom.x, onZoom.y));
        SendMessageW(floating.window, WM_LBUTTONUP, 0, MAKELPARAM(onZoom.x, onZoom.y));
        GetClientRect(floating.window, &pinnedClient);
        valid = valid && capture_cards::zoomLabel(floating.source, pinnedClient, floating.pinScale) == L"100%" &&
                floating.renderedSize.cx == pinnedClient.right && floating.renderedSize.cy == pinnedClient.bottom;
        capture_cards::close(floating);
        valid = valid && cards.size() == 1 && !cards.front()->pinned && stage == Stage::Idle &&
                cards.front()->source.cx == GetSystemMetrics(SM_CXVIRTUALSCREEN) &&
                cards.front()->source.cy == GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (cards.size() == 1) {
            auto &animated = *cards.front();
            RECT entering{};
            valid = valid && capture_cards::startMotion(animated, capture_cards::Motion::Entering);
            capture_cards::place(animated);
            GetWindowRect(animated.window, &entering);
            valid = valid && entering.left < animated.layout.left &&
                    capture_cards::motionProgress(capture_cards::Motion::Entering, 0.8) > 1.0 &&
                    capture_cards::motionProgress(capture_cards::Motion::Leaving, 0.3) < 0.0;
            animated.motionStart -= capture_cards::enterMs;
            SendMessageW(animated.window, WM_TIMER, capture_cards::motionTimer, 0);
            valid = valid && animated.motion == capture_cards::Motion::None;
            capture_cards::requestClose(animated);
            if (cards.size() == 1) {
                valid = valid && animated.motion == capture_cards::Motion::Leaving;
                animated.motionStart -= capture_cards::leaveMs;
                SendMessageW(animated.window, WM_TIMER, capture_cards::motionTimer, 0);
            }
            valid = valid && cards.empty();
        }
        capture_cards::shutdown();
        if (!image_editor::create(app, {workbenchScreenshot, workbenchNewImage, finishWorkbench})) return 18;
        if (!createSettingsPanes(app) || !screenshot_history::create(app)) return 9;
        {
            auto &editor = image_editor::state;
            HWND systemPane = editor.settingsPanels[image_editor::SystemSettings];
            HWND shortcutPane = editor.settingsPanels[image_editor::ShortcutSettings];
            ShowWindow(editor.window, SW_SHOWNOACTIVATE);
            const LONG canvasWidth = editor.canvas.right;
            auto clickTool = [&](image_editor::Tool tool) {
                const RECT bounds = editor.buttons[tool];
                const LPARAM point = MAKELPARAM((bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2);
                SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, point);
                SendMessageW(editor.window, WM_LBUTTONUP, 0, point);
            };
            clickTool(image_editor::SystemSettingsButton);
            valid = valid && editor.settingsPosition.left > editor.settingsCard.left;
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs);
            valid = valid && IsChild(editor.window, systemPane) && IsWindowVisible(systemPane) &&
                    !IsWindowVisible(shortcutPane) && editor.canvas.right == canvasWidth &&
                    EqualRect(&editor.settingsPosition, &editor.settingsCard) &&
                    editor.settingsPosition.right == canvasWidth - image_editor::footerInset &&
                    editor.settingsPosition.right - editor.settingsPosition.left ==
                        editor.settingsContentWidth[image_editor::SystemSettings] &&
                    GetDlgItem(systemPane, 308) && GetDlgItem(systemPane, 311) && !GetDlgItem(systemPane, 307) &&
                    GetDlgItem(systemPane, 325) && GetDlgItem(systemPane, 326) &&
                    save_location::defaultFolder().find(L"\\VeilShot") != std::wstring::npos;
            clickTool(image_editor::ShortcutSettingsButton);
            valid = valid && editor.activeSettings == image_editor::ShortcutSettings &&
                    IsWindowVisible(systemPane) && !IsWindowEnabled(systemPane);
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs / 2);
            valid = valid && editor.settingsPosition.left > editor.settingsCard.left && IsWindowVisible(systemPane);
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs);
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs);
            valid = valid && !IsWindowVisible(systemPane) && IsWindowVisible(shortcutPane) &&
                    editor.settingsPosition.right - editor.settingsPosition.left ==
                        editor.settingsContentWidth[image_editor::ShortcutSettings] &&
                    GetDlgItem(shortcutPane, 110) && GetDlgItem(shortcutPane, 119);
            selectShortcut(shortcutPane, 2, defaults[0]);
            SendMessageW(shortcutPane, WM_COMMAND, 115, 0);
            wchar_t status[100]{};
            if (!toast::items.empty()) GetWindowTextW(toast::items.back().window, status, ARRAYSIZE(status));
            valid = valid && wcsstr(status, L"different shortcut") != nullptr;
            SetFocus(GetDlgItem(shortcutPane, 110));
            SetFocus(GetDlgItem(shortcutPane, 114));
            SendDlgItemMessageW(shortcutPane, 114, BM_CLICK, 0, 0);
            valid = valid && SendDlgItemMessageW(shortcutPane, 110, CB_GETCURSEL, 0, 0) != CB_ERR;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(24, editor.toolbarBottom + 20));
            valid = valid && IsWindowVisible(shortcutPane) && editor.activeSettings == -1;
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs);
            valid = valid && !IsWindowVisible(shortcutPane) && editor.visibleSettings == -1 &&
                    editor.canvas.right == canvasWidth;
            wchar_t temp[MAX_PATH]{}, folder[MAX_PATH]{};
            if (!GetTempPathW(ARRAYSIZE(temp), temp) || !GetTempFileNameW(temp, L"SHS", 0, folder) ||
                !DeleteFileW(folder)) return 9;
            screenshot_history::startWriter(screenshot_history::panel, folder);
            HGLOBAL fixture = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(BITMAPINFOHEADER) + 16);
            auto header = fixture ? static_cast<BITMAPINFOHEADER *>(GlobalLock(fixture)) : nullptr;
            if (header) {
                *header = {sizeof(BITMAPINFOHEADER), 2, 2, 1, 32, BI_RGB, 16};
                std::fill_n(reinterpret_cast<DWORD *>(header + 1), 4, DWORD(0xffec4d99));
                GlobalUnlock(fixture);
                for (int i = 0; i < 8; ++i) screenshot_history::record(fixture);
            }
            if (fixture) GlobalFree(fixture);
            screenshot_history::stopWriter();
            clickTool(image_editor::HistoryButton);
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs);
            HWND historyPane = screenshot_history::panel;
            RECT historyClient{};
            GetClientRect(historyPane, &historyClient);
            const auto historyView = screenshot_history::viewport(historyClient);
            const auto firstHistoryCard = screenshot_history::cardBounds(historyView, 0);
            const auto secondHistoryCard = screenshot_history::cardBounds(historyView, 1);
            valid = valid && IsWindowVisible(historyPane) && screenshot_history::entries.size() == 8 &&
                    editor.settingsPosition.right == canvasWidth - image_editor::footerInset &&
                    editor.settingsPosition.bottom == editor.buttons[image_editor::HistoryButton].top -
                        image_editor::groupVerticalPadding - image_editor::footerInset &&
                    historyClient.right == 400 &&
                    firstHistoryCard.top == secondHistoryCard.top && secondHistoryCard.left > firstHistoryCard.right;
            const auto single = screenshot_history::layoutButton(historyClient, 1);
            SendMessageW(historyPane, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(single.left + 4, single.top + 4));
            valid = valid && screenshot_history::columns == 1 &&
                    screenshot_history::cardBounds(historyView, 1).top > firstHistoryCard.bottom;
            UpdateWindow(historyPane);
            valid = valid && !screenshot_history::entries.empty() && screenshot_history::entries.front().thumbnail;
            if (!screenshot_history::entries.empty()) {
                const auto deletedPath = screenshot_history::entries.front().path;
                screenshot_history::action(0, capture_cards::Close);
                valid = valid && screenshot_history::entries.size() == 7 &&
                        GetFileAttributesW(deletedPath.c_str()) == INVALID_FILE_ATTRIBUTES;
            }
            screenshot_history::scrollTo(historyPane, historyView, screenshot_history::scrollLimit(historyView) / 2);
            RECT scrollRepaint{};
            valid = valid && GetUpdateRect(historyPane, &scrollRepaint, FALSE) &&
                    scrollRepaint.right == historyClient.right && scrollRepaint.bottom == historyClient.bottom;
            const RECT thumb = screenshot_history::thumbBounds(historyView);
            HDC historyDisplay = GetDC(historyPane);
            HDC historyDC = historyDisplay ? CreateCompatibleDC(historyDisplay) : nullptr;
            HBITMAP historySurface = historyDC ?
                CreateCompatibleBitmap(historyDisplay, historyClient.right, historyClient.bottom) : nullptr;
            if (historyDisplay) ReleaseDC(historyPane, historyDisplay);
            auto oldSurface = historySurface ? SelectObject(historyDC, historySurface) : nullptr;
            if (oldSurface) {
                screenshot_history::paint(historyDC, historyClient);
                const int x = (thumb.left + thumb.right) / 2;
                valid = valid && thumb.top > historyView.top && thumb.bottom < historyView.bottom &&
                        GetPixel(historyDC, x, thumb.top - 1) == theme::background &&
                        GetPixel(historyDC, x, thumb.bottom) == theme::background;
                SelectObject(historyDC, oldSurface);
            } else {
                valid = false;
            }
            if (historySurface) DeleteObject(historySurface);
            if (historyDC) DeleteDC(historyDC);
            screenshot_history::scrollTo(historyPane, historyView, INT_MAX);
            ValidateRect(historyPane, nullptr);
            screenshot_history::scrollTo(historyPane, historyView, INT_MAX);
            valid = valid && screenshot_history::scrollY > 0 && !GetUpdateRect(historyPane, nullptr, FALSE);
            image_editor::showSettings(-1);
            image_editor::positionSettings(editor.settingsSlideStart + image_editor::settingsSlideMs);
            for (const auto &entry : screenshot_history::entries) DeleteFileW(entry.path.c_str());
            screenshot_history::entries.clear();
            screenshot_history::directory.clear();
            RemoveDirectoryW(folder);
            // Exercise the Run value format under a private volatile key, never the actual startup key.
            auto tempPath=std::wstring(L"Software\\VeilShot-autostart-test-")+std::to_wstring(GetCurrentProcessId());
            HKEY testKey{};DWORD disposition=0;
            if(RegCreateKeyExW(HKEY_CURRENT_USER,tempPath.c_str(),0,nullptr,REG_OPTION_VOLATILE,
                               KEY_READ|KEY_WRITE,nullptr,&testKey,&disposition)!=ERROR_SUCCESS ||
               disposition!=REG_CREATED_NEW_KEY)return 10;
            DWORD legacy = MAKELONG(defaults[2], defaults[1]);
            WORD migrated[shortcutCount] = {defaults[0], defaults[1], defaults[2], defaults[3]};
            valid = valid && RegSetValueExW(testKey, L"Shortcuts", 0, REG_DWORD,
                                            reinterpret_cast<const BYTE *>(&legacy), sizeof(legacy)) == ERROR_SUCCESS;
            readShortcuts(tempPath.c_str(), migrated);
            valid = valid && migrated[0] == defaults[2] && migrated[1] == defaults[1] &&
                    migrated[2] == MAKEWORD('T', MOD_CONTROL | MOD_ALT) && migrated[3] == defaults[3];
            const ULONGLONG oldPacked = ULONGLONG(defaults[3]) | (ULONGLONG(defaults[1]) << 16) |
                                        (ULONGLONG(defaults[2]) << 32);
            valid = valid && RegSetValueExW(testKey, L"ShortcutsV2", 0, REG_QWORD,
                                            reinterpret_cast<const BYTE *>(&oldPacked), sizeof(oldPacked)) == ERROR_SUCCESS;
            readShortcuts(tempPath.c_str(), migrated);
            valid = valid && migrated[0] == defaults[3] && migrated[1] == defaults[1] &&
                    migrated[2] == defaults[2] && migrated[3] == MAKEWORD('G', MOD_CONTROL | MOD_ALT);
            toggleStartup(systemPane,tempPath.c_str());
            wchar_t launch[MAX_PATH+32]{},file[MAX_PATH]{};
            DWORD launchSize=sizeof(launch);
            GetModuleFileNameW(nullptr,file,MAX_PATH);
            valid=valid && RegGetValueW(testKey,nullptr,L"VeilShot",RRF_RT_REG_SZ,nullptr,launch,&launchSize)==ERROR_SUCCESS &&
                  std::wstring(launch)==std::wstring(1,L'"')+file+L'"'+L" --background";
            toggleStartup(systemPane,tempPath.c_str());valid=valid && !readStartup(tempPath.c_str());
            RegCloseKey(testKey);RegDeleteKeyW(HKEY_CURRENT_USER,tempPath.c_str());
        }
        {
            using namespace Gdiplus;
            auto editorFixture = std::make_unique<Bitmap>(80, 60, PixelFormat32bppARGB);
            {
                Graphics canvas(editorFixture.get());
                canvas.Clear(Color(255, 255, 255));
                SolidBrush black(Color(0, 0, 0));
                canvas.FillRectangle(&black, 0, 0, 7, 14);
            }
            image_editor::replace(std::move(editorFixture));
            auto &editor = image_editor::state;
            const RECT &circleButton = editor.buttons[image_editor::Circle];
            valid = valid && image_editor::enabled(image_editor::Save) && !IsRectEmpty(&editor.view) &&
                    image_editor::hitTool({circleButton.left + 1, circleButton.top + 1}) == image_editor::Circle;
            RECT client{};
            GetClientRect(editor.window, &client);
            MINMAXINFO limits{};
            SendMessageW(editor.window, WM_GETMINMAXINFO, 0, reinterpret_cast<LPARAM>(&limits));
            valid = valid && client.right == 1200 && limits.ptMinTrackSize.x == 1200;
            const RECT &saveButton = editor.buttons[image_editor::Save], &doneButton = editor.buttons[image_editor::Done],
                       &minButton = editor.buttons[image_editor::MinimizeWindow], &closeButton = editor.buttons[image_editor::CloseWindow];
            const RECT &colorButton = editor.buttons[image_editor::ColorPicker], &undoButton = editor.buttons[image_editor::Undo];
            valid = valid && editor.logo && !(GetWindowLongPtrW(editor.window, GWL_STYLE) & WS_CAPTION) &&
                    !(GetWindowLongPtrW(editor.window, GWL_STYLE) & WS_THICKFRAME) &&
                    (colorButton.top < undoButton.top || colorButton.right < undoButton.left) &&
                    (saveButton.top > editor.buttons[image_editor::Clear].top ||
                     saveButton.left > editor.buttons[image_editor::Clear].right) &&
                    (doneButton.top > minButton.top || doneButton.right < minButton.left) &&
                    closeButton.right == client.right - 10;
            const auto expectedButtonWidth = [](int tool) {
                if (tool >= image_editor::CropFree && tool <= image_editor::CropReset) return 0;
                if (tool == image_editor::Save)
                    return ui_button::textButtonWidth(image_editor::saveButtonText, FontStyleRegular);
                if (tool == image_editor::Done)
                    return ui_button::textButtonWidth(image_editor::doneButtonText, FontStyleRegular);
                return image_editor::preferredButtonWidth;
            };
            for (int i = 0; i < image_editor::ToolCount; ++i)
                valid = valid && editor.buttons[i].right - editor.buttons[i].left == expectedButtonWidth(i);
            Bitmap labelFixture(50, 30, PixelFormat32bppARGB);
            {
                Graphics graphics(&labelFixture);
                graphics.Clear(Color(0, 0, 0));
                graphics.SetSmoothingMode(SmoothingModeAntiAlias);
                ui_button::buttonLabel(graphics, L"Save", {0, 0, 50, 30}, Color(255, 255, 255));
            }
            int topInk = 30, bottomInk = -1;
            bool smoothedEdge = false;
            for (int y = 0; y < 30; ++y)
                for (int x = 0; x < 50; ++x) {
                    Color pixel;
                    if (labelFixture.GetPixel(x, y, &pixel) != Ok) continue;
                    if (pixel.GetR() > 0 && pixel.GetR() < 255) smoothedEdge = true;
                    if (pixel.GetR() > 64) {
                        topInk = std::min(topInk, y);
                        bottomInk = std::max(bottomInk, y);
                    }
                }
            valid = valid && smoothedEdge && bottomInk >= topInk && std::abs(topInk + bottomInk - 29) <= 2;
            POINT title{20, 22}, minimize{minButton.left + 4, 22}, corner{0, 0};
            ClientToScreen(editor.window, &title);
            ClientToScreen(editor.window, &minimize);
            ClientToScreen(editor.window, &corner);
            valid = valid && image_editor::windowHitTest(editor.window, title) == HTCAPTION &&
                    image_editor::windowHitTest(editor.window, minimize) == HTCLIENT &&
                    image_editor::windowHitTest(editor.window, corner) == HTTOPLEFT;
            image_editor::activate(image_editor::MaximizeWindow);
            MONITORINFO editorMonitor{sizeof(editorMonitor)};
            RECT maximized{}, maximizedWindow{};
            GetClientRect(editor.window, &maximized);
            GetWindowRect(editor.window, &maximizedWindow);
            valid = valid && IsZoomed(editor.window) && GetMonitorInfoW(
                MonitorFromWindow(editor.window, MONITOR_DEFAULTTONEAREST), &editorMonitor) &&
                EqualRect(&maximizedWindow, &editorMonitor.rcWork) &&
                maximized.right == editorMonitor.rcWork.right - editorMonitor.rcWork.left &&
                maximized.bottom == editorMonitor.rcWork.bottom - editorMonitor.rcWork.top &&
                editor.canvas.bottom == maximized.bottom && !IsWindowVisible(editor.shadow);
            image_editor::activate(image_editor::MaximizeWindow);
            image_editor::activate(image_editor::MinimizeWindow);
            valid = valid && IsIconic(editor.window) && !IsWindowVisible(editor.shadow);
            image_editor::show();
            valid = valid && !IsZoomed(editor.window) && !IsIconic(editor.window);
            HRGN roundedRegion = CreateRectRgn(0, 0, 0, 0);
            if (!roundedRegion) return 18;
            valid = valid && GetWindowRgn(editor.window, roundedRegion) == COMPLEXREGION &&
                    !PtInRegion(roundedRegion, 0, 0) && PtInRegion(roundedRegion, 20, 0) &&
                    IsWindowVisible(editor.shadow) && GetWindow(editor.window, GW_HWNDNEXT) == editor.shadow;
            SendMessageW(editor.window, WM_NCACTIVATE, FALSE, 0);
            valid = valid && !(GetWindowLongPtrW(editor.window, GWL_STYLE) & WS_THICKFRAME) &&
                    GetWindowRgn(editor.window, roundedRegion) == COMPLEXREGION;
            DeleteObject(roundedRegion);
            RECT originalBounds{}, resizedBounds{};
            GetWindowRect(editor.window, &originalBounds);
            POINT grip{originalBounds.right - 2, originalBounds.bottom - 2};
            SendMessageW(editor.window, WM_NCLBUTTONDOWN, HTBOTTOMRIGHT, MAKELPARAM(grip.x, grip.y));
            image_editor::resizeWindow(editor.window, {grip.x + 12, grip.y + 14});
            GetWindowRect(editor.window, &resizedBounds);
            SendMessageW(editor.window, WM_LBUTTONUP, 0, 0);
            valid = valid && resizedBounds.right == originalBounds.right + 12 &&
                    resizedBounds.bottom == originalBounds.bottom + 14 && editor.resizeEdge == 0;
            SetWindowPos(editor.window, nullptr, originalBounds.left, originalBounds.top,
                         originalBounds.right - originalBounds.left, originalBounds.bottom - originalBounds.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            constexpr int compactLayoutWidth = 740;
            SetWindowPos(editor.window, nullptr, 0, 0, compactLayoutWidth, 480,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            valid = valid && editor.toolbarBottom > image_editor::toolbarHeight;
            for (int i = 0; i < image_editor::ToolCount; ++i) {
                const auto &button = editor.buttons[i];
                valid = valid && button.right - button.left == expectedButtonWidth(i) &&
                        button.left >= 0 && button.right <= compactLayoutWidth;
                for (int j = 0; j < i; ++j) {
                    RECT overlap{};
                    valid = valid && !IntersectRect(&overlap, &button, &editor.buttons[j]);
                }
            }
            SetWindowPos(editor.window, nullptr, 0, 0, originalBounds.right - originalBounds.left,
                         originalBounds.bottom - originalBounds.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            image_editor::activate(image_editor::Solid);
            auto canvasPoint = [&](int x, int y) { return MAKELPARAM(editor.view.left + x, editor.view.top + y); };
            POINT wheelPoint{editor.view.left + 40, editor.view.top + 30};
            ClientToScreen(editor.window, &wheelPoint);
            SendMessageW(editor.window, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA),
                         MAKELPARAM(wheelPoint.x, wheelPoint.y));
            valid = valid && editor.view.right - editor.view.left == 96 &&
                    editor.view.bottom - editor.view.top == 72;
            const auto zoomClick = MAKELPARAM(editor.zoomButton.left + 10, editor.zoomButton.top + 10);
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, zoomClick);
            SendMessageW(editor.window, WM_LBUTTONUP, 0, zoomClick);
            valid = valid && editor.viewScale == 1.0 && editor.view.right - editor.view.left == 80;
            Bitmap canvasEdge(12, 12, PixelFormat32bppARGB);
            {
                Graphics canvasGraphics(&canvasEdge);
                canvasGraphics.Clear(Color(30, 30, 30));
                image_editor::paintCanvasImage(canvasGraphics, {-(editor.view.left + 12), 5 - editor.view.bottom});
            }
            Color belowImage;
            canvasEdge.GetPixel(6, 8, &belowImage);
            valid = valid && belowImage.GetValue() == Color(30, 30, 30).GetValue();
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, canvasPoint(22, 17));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(54, 43));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, canvasPoint(54, 43));
            auto readCompositePixel = [](int x, int y, Color &pixel) {
                auto composed = image_editor::flattenAnnotations();
                return composed && composed->GetPixel(x, y, &pixel) == Ok;
            };
            Color center;
            valid = valid && readCompositePixel(36, 30, center);
            const auto originalInk = image_editor::swatchColor(0);
            valid = valid && editor.dirty && center.GetValue() == originalInk.GetValue() &&
                    image_editor::annotationColor().GetValue() == originalInk.GetValue() &&
                    ARRAYSIZE(image_editor::palette) == 20;
            image_editor::activate(image_editor::Mosaic);
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, canvasPoint(6, 6));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, canvasPoint(6, 6));
            Color coveredPixel, otherPixel;
            editor.image->GetPixel(3, 3, &coveredPixel);
            editor.image->GetPixel(10, 10, &otherPixel);
            valid = valid && coveredPixel.GetR() > 115 && coveredPixel.GetR() < 145 &&
                    coveredPixel.GetValue() == otherPixel.GetValue();
            const auto mosaicRevision = editor.revision;
            image_editor::showPicker(image_editor::Picker::Palette);
            valid = valid && editor.picker == image_editor::Picker::Palette && IsWindowVisible(editor.pickerWindow) &&
                    GetWindowLongPtrW(editor.pickerWindow, GWL_EXSTYLE) & WS_EX_LAYERED;
            constexpr int paletteEdge = floating_card::shadowInset + image_editor::palettePadding;
            constexpr int swatchPitch = image_editor::swatchSize;
            for (int i = 0; i < int(ARRAYSIZE(image_editor::palette)); ++i) {
                POINT p{paletteEdge + (i % image_editor::paletteColumns) * swatchPitch + swatchPitch / 2,
                        paletteEdge + (i / image_editor::paletteColumns) * swatchPitch + swatchPitch / 2};
                valid = valid && image_editor::swatchAt(p) == i;
            }
            valid = valid && image_editor::swatchAt({0, 0}) == -1 &&
                    floating_card::shadowAlpha(100, 156, image_editor::paletteSize) >
                    floating_card::shadowAlpha(100, 171, image_editor::paletteSize);
            SendMessageW(editor.pickerWindow, WM_LBUTTONDOWN, MK_LBUTTON,
                         MAKELPARAM(paletteEdge + 4 * swatchPitch + swatchPitch / 2,
                                    paletteEdge + swatchPitch + swatchPitch / 2));
            valid = valid && editor.picker == image_editor::Picker::None && !IsWindowVisible(editor.pickerWindow);
            valid = valid && editor.revision == mosaicRevision &&
                    image_editor::annotationColor().GetValue() == image_editor::swatchColor(9).GetValue();
            image_editor::applyText({3, 38}, L"Text");
            auto flattenedText = image_editor::flattenAnnotations();
            bool chosenInkVisible = false;
            for (int y = 38; y < 60; ++y)
                for (int x = 3; x < 47; ++x) {
                    Color pixel;
                    if (flattenedText && flattenedText->GetPixel(x, y, &pixel) == Ok)
                        chosenInkVisible |= pixel.GetValue() == image_editor::swatchColor(9).GetValue();
                }
            valid = valid && chosenInkVisible;
            valid = valid && editor.revision > mosaicRevision && image_editor::enabled(image_editor::Undo);
            image_editor::activate(image_editor::Undo);
            valid = valid && editor.revision == mosaicRevision && image_editor::enabled(image_editor::Redo);
            image_editor::activate(image_editor::Undo);
            editor.image->GetPixel(3, 3, &coveredPixel);
            editor.image->GetPixel(10, 10, &otherPixel);
            valid = valid && coveredPixel.GetR() == 0 && otherPixel.GetR() == 255;
            image_editor::activate(image_editor::Undo);
            editor.image->GetPixel(36, 30, &center);
            valid = valid && center.GetR() == 255 && !editor.dirty && !image_editor::enabled(image_editor::Undo);
            image_editor::activate(image_editor::Redo);
            image_editor::activate(image_editor::Redo);
            valid = valid && readCompositePixel(36, 30, center);
            editor.image->GetPixel(3, 3, &coveredPixel);
            valid = valid && center.GetValue() == originalInk.GetValue() &&
                    coveredPixel.GetR() > 115 && coveredPixel.GetR() < 145;
            image_editor::applyText({3, 38}, L"New");
            valid = valid && !image_editor::enabled(image_editor::Redo);
            const RECT &brushButton = editor.buttons[image_editor::Freehand];
            valid = valid && brushButton.right < editor.buttons[image_editor::Outline].left;
            image_editor::activate(image_editor::Freehand);
            auto beforeBrush = editor.revision;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, canvasPoint(59, 9));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(73, 9));
            UpdateWindow(editor.window);
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(73, 28));
            UpdateWindow(editor.window);
            auto renderedBrush = editor.gestureRaster.get();
            valid = valid && renderedBrush && editor.gestureRasterSamples == editor.brushPath.size();
            SendMessageW(editor.window, WM_LBUTTONUP, 0, canvasPoint(73, 28));
            valid = valid && editor.image.get() == renderedBrush && !editor.gestureRaster;
            Color brushHorizontal, brushVertical;
            editor.image->GetPixel(66, 9, &brushHorizontal);
            editor.image->GetPixel(73, 19, &brushVertical);
            auto chosenColor = image_editor::annotationColor().GetValue();
            valid = valid && brushHorizontal.GetValue() == chosenColor && brushVertical.GetValue() == chosenColor;
            auto ink = image_editor::annotationColor();
            int solidPixels = 0;
            for (int y = 5; y <= 13; ++y) {
                Color pixel;
                editor.image->GetPixel(66, y, &pixel);
                solidPixels += pixel.GetValue() == chosenColor;
                valid = valid && pixel.GetR() >= ink.GetR() && pixel.GetG() >= ink.GetG() && pixel.GetB() >= ink.GetB();
            }
            Color cap, capCorner;
            editor.image->GetPixel(58, 9, &cap);
            editor.image->GetPixel(56, 6, &capCorner);
            valid = valid && solidPixels >= 4 && solidPixels <= 5 &&
                    cap.GetValue() == chosenColor && capCorner.GetR() == 255;
            image_editor::activate(image_editor::Undo);
            editor.image->GetPixel(66, 9, &brushHorizontal);
            editor.image->GetPixel(73, 19, &brushVertical);
            valid = valid && editor.revision == beforeBrush && brushHorizontal.GetR() == 255 &&
                    brushVertical.GetR() == 255;
            image_editor::activate(image_editor::Redo);
            editor.image->GetPixel(73, 19, &brushVertical);
            valid = valid && brushVertical.GetValue() == chosenColor;
            HGLOBAL edited = image_editor::exportImage();
            auto editedHeader = edited ? static_cast<const BITMAPINFOHEADER *>(GlobalLock(edited)) : nullptr;
            if (!editedHeader) return 18;
            auto editedBytes = reinterpret_cast<const BYTE *>(editedHeader + 1);
            valid = valid && editedHeader->biWidth == 80 && editedHeader->biHeight == 60 &&
                    editedBytes[4 * ((59 - 30) * 80 + 36)] == originalInk.GetB() &&
                    editedBytes[4 * ((59 - 30) * 80 + 36) + 2] == originalInk.GetR();
            GlobalUnlock(edited);
            GlobalFree(edited);
            for (auto tool : {image_editor::Outline, image_editor::Solid, image_editor::Circle,
                              image_editor::Line, image_editor::Arrow, image_editor::Mosaic}) {
                image_editor::activate(tool);
                const auto before = editor.revision;
                SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, canvasPoint(8, 8));
                SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(46, 26));
                UpdateWindow(editor.window);
                SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(32, 24));
                UpdateWindow(editor.window);
                auto rendered = editor.gestureRaster.get();
                SendMessageW(editor.window, WM_LBUTTONUP, 0, canvasPoint(32, 24));
                if (image_editor::shapeTool(tool)) {
                    valid = valid && !rendered && editor.shapes.size() == 2 && editor.shapes.back().tool == tool;
                    if (editor.shapes.size() == 2) {
                        const auto initial = editor.shapes.back().bounds;
                        SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, canvasPoint(16, 16));
                        SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(29, 26));
                        UpdateWindow(editor.window);
                        valid = valid && editor.movingShape == 1 && editor.shapes.back().bounds.X == initial.X;
                        SendMessageW(editor.window, WM_LBUTTONUP, 0, canvasPoint(29, 26));
                        valid = valid && editor.shapes.back().bounds.X == initial.X + 13 &&
                                editor.shapes.back().bounds.Y == initial.Y + 10 && editor.shapes.size() == 2;
                        image_editor::activate(image_editor::Undo);
                        valid = valid && editor.shapes.back().bounds.Equals(initial);
                        image_editor::activate(image_editor::Redo);
                        valid = valid && editor.shapes.back().bounds.X == initial.X + 13;
                        image_editor::activate(image_editor::Undo);
                    }
                } else {
                    valid = valid && rendered && editor.image.get() == rendered;
                }
                valid = valid && editor.revision != before;
                image_editor::activate(image_editor::Undo);
                valid = valid && editor.revision == before;
            }
            const auto beforeText = editor.revision;
            image_editor::activate(image_editor::Text);
            valid = valid && editor.textInput && IsWindowVisible(editor.textInput);
            auto draftWidth = [&] { return editor.textBox.right - editor.textBox.left; };
            auto draftHeight = [&] { return editor.textBox.bottom - editor.textBox.top; };
            valid = valid && draftWidth() == 100 && draftHeight() == 40;
            SendMessageW(editor.textInput, EM_REPLACESEL, TRUE,
                         reinterpret_cast<LPARAM>(L"Long line of editable text\r\nSecond line\r\nThird line"));
            valid = valid && draftWidth() > 100 && draftHeight() > 40;
            SetWindowTextW(editor.textInput, L"");
            valid = valid && draftWidth() == 100 && draftHeight() == 40;
            SetWindowTextW(editor.textInput, L"SAMPLE");
            const RECT draftBeforeDelete = editor.textBox;
            ValidateRect(editor.textInput, nullptr);
            SendMessageW(editor.textInput, EM_SETSEL, 6, 6);
            SendMessageW(editor.textInput, WM_CHAR, VK_BACK, 1);
            wchar_t afterDelete[16]{};
            GetWindowTextW(editor.textInput, afterDelete, ARRAYSIZE(afterDelete));
            valid = valid && wcscmp(afterDelete, L"SAMPL") == 0 &&
                    EqualRect(&draftBeforeDelete, &editor.textBox) &&
                    GetUpdateRect(editor.textInput, nullptr, FALSE);
            SetWindowTextW(editor.textInput, L"SAMPLE");
            POINT inside{8, 8};
            MapWindowPoints(editor.textInput, editor.window, &inside, 1);
            SendMessageW(editor.textInput, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 8));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(inside.x + 10, inside.y + 6));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(inside.x + 10, inside.y + 6));
            valid = valid && editor.textAnchor.x == 36 && editor.textAnchor.y == 26 &&
                    editor.revision == beforeText;
            RECT draftFormat{};
            SendMessageW(editor.textInput, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&draftFormat));
            MapWindowPoints(editor.textInput, editor.window, reinterpret_cast<POINT *>(&draftFormat), 2);
            image_editor::finishTextInput(true);
            const auto insertedText = editor.revision;
            valid = valid && !editor.textInput && insertedText != beforeText;
            if (!editor.annotations.empty()) {
                const auto &text = editor.annotations.back();
                const float committedLeft = editor.view.left + text.position.x + text.bounds.X;
                const float committedTop = editor.view.top + text.position.y + text.bounds.Y;
                valid = valid && committedLeft >= draftFormat.left - 1 && committedLeft <= draftFormat.left + 4 &&
                        committedTop >= draftFormat.top && committedTop <= draftFormat.top + 10;
                POINT hit{text.position.x + int(text.bounds.X) + 4, text.position.y + int(text.bounds.Y) + 4};
                SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, canvasPoint(hit.x, hit.y));
                SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, canvasPoint(hit.x - 8, hit.y - 4));
                SendMessageW(editor.window, WM_LBUTTONUP, 0, canvasPoint(hit.x - 8, hit.y - 4));
                valid = valid && text.position.x == 28 && text.position.y == 22 && editor.revision != insertedText;
                image_editor::activate(image_editor::Undo);
                valid = valid && text.position.x == 36 && text.position.y == 26 && editor.revision == insertedText;
                image_editor::activate(image_editor::Redo);
                valid = valid && text.position.x == 28 && text.position.y == 22;
                image_editor::activate(image_editor::Undo);
                auto click = canvasPoint(hit.x, hit.y);
                SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, click);
                SendMessageW(editor.window, WM_LBUTTONUP, 0, click);
                wchar_t reopened[16]{};
                GetWindowTextW(editor.textInput, reopened, ARRAYSIZE(reopened));
                valid = valid && editor.textInput && wcscmp(reopened, L"SAMPLE") == 0 &&
                        editor.textFontHeight == -image_editor::annotationFontSize;
                POINT draftPoint{8, 8};
                MapWindowPoints(editor.textInput, editor.window, &draftPoint, 1);
                UpdateWindow(editor.textInput);
                SendMessageW(editor.textInput, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 8));
                SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(draftPoint.x + 12, draftPoint.y));
                UpdateWindow(editor.window);
                valid = valid && editor.textAnchor.x == 48 && editor.textDragPreview &&
                        !IsWindowVisible(editor.textInput);
                SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(draftPoint.x, draftPoint.y));
                SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(draftPoint.x, draftPoint.y));
                valid = valid && !editor.textDragPreview && IsWindowVisible(editor.textInput) &&
                        GetFocus() == editor.textInput;
                SetWindowTextW(editor.textInput, L"Revised");
                image_editor::finishTextInput(true);
                valid = valid && *text.content == L"Revised" && text.position.x == 36;
                image_editor::activate(image_editor::Undo);
                valid = valid && *text.content == L"SAMPLE" && editor.revision == insertedText;
            }
            image_editor::activate(image_editor::Undo);
            image_editor::activate(image_editor::Text);
            SetWindowTextW(editor.textInput, L"Discard");
            SendMessageW(editor.textInput, WM_KEYDOWN, VK_ESCAPE, 0);
            valid = valid && !editor.textInput && editor.revision == beforeText;
            const auto annotationCount = editor.annotations.size();
            Color editedPixel;
            valid = valid && readCompositePixel(36, 30, editedPixel);
            const RECT clear = editor.buttons[image_editor::Clear];
            const auto clearClick = MAKELPARAM(clear.left + 10, clear.top + 10);
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, clearClick);
            SendMessageW(editor.window, WM_LBUTTONUP, 0, clearClick);
            Color clearedPixel;
            editor.image->GetPixel(36, 30, &clearedPixel);
            valid = valid && annotationCount > 0 && editor.annotations.empty() &&
                    clearedPixel.GetR() == 255 && clearedPixel.GetValue() != editedPixel.GetValue() &&
                    !image_editor::enabled(image_editor::Clear);
            image_editor::activate(image_editor::Undo);
            Color restoredPixel;
            valid = valid && readCompositePixel(36, 30, restoredPixel);
            valid = valid && editor.revision == beforeText && editor.annotations.size() == annotationCount &&
                    restoredPixel.GetValue() == editedPixel.GetValue();
            image_editor::activate(image_editor::Redo);
            valid = valid && editor.annotations.empty() && !image_editor::enabled(image_editor::Clear);
            image_editor::activate(image_editor::Undo);
            image_editor::activate(image_editor::Translate);
            valid = valid && editor.picker == image_editor::Picker::Translation && IsWindowVisible(editor.pickerWindow);
            constexpr int choiceY = paletteEdge + image_editor::translationRowHeight + 8;
            valid = valid && image_editor::translationItemAt({paletteEdge + 4, choiceY}) == 1 &&
                    image_editor::translationItemAt({0, 0}) < 0;
            SendMessageW(editor.pickerWindow, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(paletteEdge + 4, choiceY));
            valid = valid && editor.picker == image_editor::Picker::None && editor.panelVisible &&
                    editor.outputIsTranslation && editor.translationDirection == 1 &&
                    IsWindowVisible(editor.outputCopy) && !IsWindowEnabled(editor.outputCopy);
            const RECT body = translation_panel::bodyBounds(editor.panel);
            RECT outputBounds{};
            GetWindowRect(editor.output, &outputBounds);
            MapWindowPoints(nullptr, editor.window, reinterpret_cast<POINT*>(&outputBounds), 2);
            LOGFONTW outputFont{};
            GetObjectW(editor.outputFont, sizeof(outputFont), &outputFont);
            SetWindowTextW(editor.output, L"Short translation");
            valid = valid && EqualRect(&body, &outputBounds) && outputFont.lfHeight == -16 &&
                    editor.outputScroll.thumb().maxLine == 0;
            std::wstring overflowText;
            for (int i = 0; i < 100; ++i) overflowText += L"A line of sample translation.\r\n";
            SetWindowTextW(editor.output, overflowText.c_str());
            const auto scroll = editor.outputScroll.thumb();
            valid = valid && scroll.maxLine > 0;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON,
                         MAKELPARAM(scroll.thumb.left + 2, scroll.thumb.top + 1));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(scroll.thumb.left + 2, scroll.track.bottom));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, 0);
            valid = valid && editor.outputScroll.thumb().thumb.bottom == scroll.track.bottom;
            image_editor::activate(image_editor::Done);
            valid = valid && capture_cards::cards.size() == 1 && !editor.dirty &&
                    capture_cards::cards.front()->source.cx == 80;
            image_editor::replace(std::make_unique<Bitmap>(800, 600, PixelFormat32bppARGB));
            image_editor::setZoom(4.0);
            Bitmap canvasSample(64, 64, PixelFormat32bppARGB);
            Graphics canvasSampleGraphics(&canvasSample);
            image_editor::paintCanvasImage(canvasSampleGraphics);
            const RECT viewport = editor.canvas;
            valid = valid && editor.preview &&
                    editor.preview->GetWidth() == UINT(viewport.right - viewport.left) &&
                    editor.preview->GetHeight() == UINT(viewport.bottom - viewport.top);
            image_editor::show();
            const RECT beforePan = editor.view;
            const POINT panPoint{(viewport.left + viewport.right) / 2, (viewport.top + viewport.bottom) / 2};
            image_editor::activate(image_editor::Freehand);
            SendMessageW(editor.window, WM_SYSKEYDOWN, VK_MENU, 1);
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(panPoint.x + 24, panPoint.y - 60));
            valid = valid && editor.panning && !editor.dragging &&
                    editor.view.left == beforePan.left + 24 && editor.view.top == beforePan.top - 60;
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(panPoint.x + 24, panPoint.y - 5000));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(panPoint.x + 24, panPoint.y - 5000));
            SendMessageW(editor.window, WM_SYSKEYUP, VK_MENU, 0);
            valid = valid && !editor.panning && !editor.dirty &&
                    editor.view.bottom == viewport.bottom && editor.viewScale == 4.0;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y));
            valid = valid && editor.dragging;
            SendMessageW(editor.window, WM_SYSKEYDOWN, VK_RMENU, 1);
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y + 32));
            valid = valid && editor.panning && !editor.dragging && editor.view.bottom == viewport.bottom + 32;
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(panPoint.x, panPoint.y + 32));
            SendMessageW(editor.window, WM_SYSKEYUP, VK_RMENU, 0);
            valid = valid && !editor.panning && !editor.panAltDown && !editor.dirty;
            const RECT panButton = editor.buttons[image_editor::Pan];
            const auto panButtonPoint = MAKELPARAM(panButton.left + 10, panButton.top + 10);
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, panButtonPoint);
            SendMessageW(editor.window, WM_LBUTTONUP, 0, panButtonPoint);
            const LONG topBeforeToolPan = editor.view.top;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y + 40));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(panPoint.x, panPoint.y + 40));
            valid = valid && editor.tool == image_editor::Pan && !editor.panning &&
                    editor.view.top == topBeforeToolPan + 40 && !editor.dirty;
            image_editor::activate(image_editor::Freehand);
            RAWKEYBOARD rawAlt{};
            rawAlt.VKey = VK_MENU;
            rawAlt.Flags = RI_KEY_E0;
            image_editor::handleRawPanModifier(rawAlt);
            const LONG beforeRawPan = editor.view.top;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(panPoint.x, panPoint.y + 25));
            valid = valid && editor.panning && !editor.dragging && editor.view.top == beforeRawPan + 25;
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(panPoint.x, panPoint.y + 25));
            rawAlt.Flags = RI_KEY_E0 | RI_KEY_BREAK;
            image_editor::handleRawPanModifier(rawAlt);
            valid = valid && editor.tool == image_editor::Freehand && !editor.rawAltKeys && !editor.dirty;

            auto cropFixture = std::make_unique<Bitmap>(80, 60, PixelFormat32bppARGB);
            cropFixture->SetPixel(0, 59, Color(255, 17, 182, 180));
            image_editor::replace(std::move(cropFixture));
            auto clickEditorTool = [&](image_editor::Tool tool) {
                const RECT button = editor.buttons[tool];
                const LPARAM position = MAKELPARAM((button.left + button.right) / 2, (button.top + button.bottom) / 2);
                SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, position);
                SendMessageW(editor.window, WM_LBUTTONUP, 0, position);
            };
            clickEditorTool(image_editor::Crop);
            valid = valid && editor.crop.active && editor.crop.bounds.right == 80 &&
                    editor.crop.bounds.bottom == 60 && IsRectEmpty(&editor.buttons[image_editor::Freehand]);
            const RECT frame = image_editor::cropClientBounds();
            const LONG midY = (frame.top + frame.bottom) / 2;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(frame.right, midY));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(frame.right - 24, midY));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(frame.right - 24, midY));
            valid = valid && editor.crop.bounds.right == 56 && editor.crop.bounds.bottom == 60 &&
                    editor.crop.active && !editor.crop.edges && !editor.dirty && image_editor::imageWidth() == 80;
            clickEditorTool(image_editor::CropReset);
            valid = valid && editor.crop.bounds.right == 80 && editor.crop.bounds.bottom == 60;
            clickEditorTool(image_editor::CropSquare);
            valid = valid && editor.crop.bounds.right - editor.crop.bounds.left == 60 &&
                    editor.crop.bounds.bottom - editor.crop.bounds.top == 60;
            SendMessageW(editor.window, WM_KEYDOWN, VK_ESCAPE, 0);
            valid = valid && !editor.crop.active && !editor.dirty && editor.undo.empty();

            clickEditorTool(image_editor::Crop);
            clickEditorTool(image_editor::CropRectangle);
            clickEditorTool(image_editor::CropRotate);
            const RECT portrait = editor.crop.bounds;
            valid = valid && editor.crop.turns == 1 && image_editor::viewImageSize().cx == 60 &&
                    (portrait.right - portrait.left) * 4 == (portrait.bottom - portrait.top) * 3;
            SendMessageW(editor.window, WM_KEYDOWN, VK_RETURN, 0);
            Color turned;
            editor.image->GetPixel(0, 0, &turned);
            valid = valid && !editor.crop.active && editor.dirty && editor.undo.size() == 1 &&
                    image_editor::imageWidth() == 60 && image_editor::imageHeight() == 80 &&
                    turned.GetValue() == Color(255, 17, 182, 180).GetValue();
            image_editor::activate(image_editor::Undo);
            valid = valid && image_editor::imageWidth() == 80 && image_editor::imageHeight() == 60 && !editor.dirty;
            image_editor::activate(image_editor::Redo);
            valid = valid && image_editor::imageWidth() == 60 && image_editor::imageHeight() == 80 && editor.dirty;
            clickEditorTool(image_editor::Crop);
            const RECT rotatedFrame = image_editor::cropClientBounds();
            const LONG rotatedMidY = (rotatedFrame.top + rotatedFrame.bottom) / 2;
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(rotatedFrame.right, rotatedMidY));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, MAKELPARAM(rotatedFrame.right - 20, rotatedMidY));
            UpdateWindow(editor.window);
            clickEditorTool(image_editor::CropApply);
            valid = valid && image_editor::imageWidth() == 40 && image_editor::imageHeight() == 80;

            auto highlightFixture = std::make_unique<Bitmap>(180, 100, PixelFormat32bppARGB);
            const Color paper(255, 253, 252, 252), blackInk(255, 0, 0, 0);
            {
                Graphics background(highlightFixture.get());
                background.Clear(paper);
                SolidBrush lettering(blackInk);
                background.FillRectangle(&lettering, 58, 39, 5, 14);
            }
            image_editor::replace(std::move(highlightFixture));
            image_editor::selectColor(0);
            clickEditorTool(image_editor::Highlighter);
            editor.highlightCursor = image_editor::createHighlightCursor();
            ICONINFO penCursor{};
            const bool cursorReady = editor.highlightCursor && GetIconInfo(editor.highlightCursor, &penCursor);
            valid = valid && cursorReady && !penCursor.fIcon && penCursor.xHotspot == 16 && penCursor.yHotspot == 16;
            if (penCursor.hbmMask) DeleteObject(penCursor.hbmMask);
            if (penCursor.hbmColor) DeleteObject(penCursor.hbmColor);
            const auto pointAt = [&](int x, int y) {
                return MAKELPARAM(editor.view.left + x, editor.view.top + y);
            };
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, pointAt(20, 45));
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, pointAt(140, 80));
            UpdateWindow(editor.window);
            SendMessageW(editor.window, WM_MOUSEMOVE, MK_LBUTTON, pointAt(100, 65));
            UpdateWindow(editor.window);
            valid = valid && editor.dragging && !editor.textInput && !editor.dirty && editor.gestureRaster &&
                    editor.current.y == editor.anchor.y;
            Color previewTint, retracted;
            if (editor.gestureRaster) {
                editor.gestureRaster->GetPixel(35, 45, &previewTint);
                editor.gestureRaster->GetPixel(135, 45, &retracted);
            }
            valid = valid && retracted.GetValue() == paper.GetValue();
            SendMessageW(editor.window, WM_LBUTTONUP, 0, pointAt(100, 70));
            Color highlighted, darkText, untouched, beforeStart, atStart, afterEnd;
            editor.image->GetPixel(35, 45, &highlighted);
            editor.image->GetPixel(60, 45, &darkText);
            editor.image->GetPixel(35, 70, &untouched);
            editor.image->GetPixel(19, 45, &beforeStart);
            editor.image->GetPixel(20, 45, &atStart);
            editor.image->GetPixel(100, 45, &afterEnd);
            valid = valid && editor.dirty && editor.undo.size() == 1 &&
                    highlighted.GetValue() == previewTint.GetValue() &&
                    highlighted.GetR() > highlighted.GetB() && highlighted.GetB() < paper.GetB() &&
                    darkText.GetValue() == blackInk.GetValue() && untouched.GetValue() == paper.GetValue() &&
                    beforeStart.GetValue() == paper.GetValue() && atStart.GetB() < paper.GetB() &&
                    afterEnd.GetValue() == paper.GetValue();
            image_editor::activate(image_editor::Undo);
            editor.image->GetPixel(35, 45, &untouched);
            valid = valid && !editor.dirty && untouched.GetValue() == paper.GetValue();
            image_editor::activate(image_editor::Redo);
            editor.image->GetPixel(35, 45, &untouched);
            valid = valid && editor.dirty && untouched.GetValue() == highlighted.GetValue();
            image_editor::selectColor(9);
            SendMessageW(editor.window, WM_LBUTTONDOWN, MK_LBUTTON, pointAt(20, 72));
            SendMessageW(editor.window, WM_LBUTTONUP, 0, pointAt(100, 72));
            Color blueHighlight;
            editor.image->GetPixel(35, 72, &blueHighlight);
            editor.image->GetPixel(35, 45, &untouched);
            valid = valid && blueHighlight.GetB() > blueHighlight.GetR() &&
                    untouched.GetValue() == highlighted.GetValue();
        }
        {
            const auto prefix = std::wstring(L"Software\\VeilShot-migration-test-") + std::to_wstring(GetCurrentProcessId());
            const auto legacyPath = prefix + L"-old", installedPath = prefix + L"-installed";
            constexpr wchar_t oldFolder[] = L"D:\\OldScreenshots", chosenFolder[] = L"D:\\ChosenScreenshots";
            const DWORD hide = 1;
            const bool seeded = RegSetKeyValueW(HKEY_CURRENT_USER, legacyPath.c_str(), save_location::valueName,
                                                REG_SZ, oldFolder, sizeof(oldFolder)) == ERROR_SUCCESS &&
                RegSetKeyValueW(HKEY_CURRENT_USER, legacyPath.c_str(), L"HideHomeOnCapture", REG_DWORD,
                                &hide, sizeof(hide)) == ERROR_SUCCESS &&
                RegSetKeyValueW(HKEY_CURRENT_USER, installedPath.c_str(), save_location::valueName,
                                REG_SZ, chosenFolder, sizeof(chosenFolder)) == ERROR_SUCCESS;
            migrateSettings(legacyPath.c_str(), installedPath.c_str());
            wchar_t installedFolder[MAX_PATH]{};
            DWORD storedSize = sizeof(installedFolder), migratedHide{};
            valid = valid && seeded &&
                    RegGetValueW(HKEY_CURRENT_USER, installedPath.c_str(), save_location::valueName, RRF_RT_REG_SZ,
                                 nullptr, installedFolder, &storedSize) == ERROR_SUCCESS &&
                    wcscmp(installedFolder, chosenFolder) == 0;
            storedSize = sizeof(migratedHide);
            valid = valid && RegGetValueW(HKEY_CURRENT_USER, installedPath.c_str(), L"HideHomeOnCapture",
                                          RRF_RT_REG_DWORD, nullptr, &migratedHide, &storedSize) == ERROR_SUCCESS &&
                    migratedHide == hide;
            RegDeleteKeyW(HKEY_CURRENT_USER, legacyPath.c_str());
            RegDeleteKeyW(HKEY_CURRENT_USER, installedPath.c_str());
        }
        {
            using app_language::Language;
            auto &editor = image_editor::state;
            const auto testPath = std::wstring(L"Software\\VeilShot-language-test-") + std::to_wstring(GetCurrentProcessId());
            const HWND systemPane = editor.settingsPanels[image_editor::SystemSettings];
            const HWND shortcutPane = editor.settingsPanels[image_editor::ShortcutSettings];
            const HWND languageCombo = GetDlgItem(systemPane, 328);
            const std::wstring savedFolder = save_location::folder;
            save_location::folder = L"D:\\截图资料\\项目资料\\VeilShot\\" + std::wstring(100, L'W');
            wchar_t caption[64]{};
            valid = valid && SendDlgItemMessageW(systemPane, 328, CB_GETCOUNT, 0, 0) == 2 &&
                    SendDlgItemMessageW(systemPane, 328, CB_GETCURSEL, 0, 0) == 0;
            SendMessageW(languageCombo, CB_SHOWDROPDOWN, TRUE, 0);
            COMBOBOXINFO drop{sizeof(drop)};
            RECT listBounds{};
            constexpr LONG_PTR listEdges = WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE | WS_EX_DLGMODALFRAME;
            valid = valid && GetComboBoxInfo(languageCombo, &drop) && drop.hwndList &&
                    GetClientRect(drop.hwndList, &listBounds) &&
                    listBounds.bottom >= 2 * SendMessageW(languageCombo, CB_GETITEMHEIGHT, 0, 0) &&
                    !(GetWindowLongPtrW(drop.hwndList, GWL_STYLE) & (WS_BORDER | WS_VSCROLL)) &&
                    !(GetWindowLongPtrW(drop.hwndList, GWL_EXSTYLE) & listEdges);
            SendMessageW(languageCombo, CB_SHOWDROPDOWN, FALSE, 0);
            applyInterfaceLanguage(systemPane, Language::Chinese, testPath.c_str());
            auto pathFieldFitsOneRow = [&] {
                wchar_t fullPath[MAX_PATH]{};
                GetDlgItemTextW(systemPane, 325, fullPath, ARRAYSIZE(fullPath));
                RECT field{}, change{};
                GetWindowRect(GetDlgItem(systemPane, 325), &field);
                GetWindowRect(GetDlgItem(systemPane, 326), &change);
                return fullPath == save_location::folder &&
                       field.top == change.top && field.bottom == change.bottom;
            };
            valid = valid && pathFieldFitsOneRow();
            GetDlgItemTextW(systemPane, 327, caption, ARRAYSIZE(caption));
            valid = valid && wcscmp(caption, L"语言") == 0 &&
                    SendDlgItemMessageW(systemPane, 328, CB_GETCURSEL, 0, 0) == 1;
            GetDlgItemTextW(shortcutPane, 304, caption, ARRAYSIZE(caption));
            valid = valid && wcscmp(caption, L"区域截图") == 0;
            GetWindowTextW(editor.window, caption, ARRAYSIZE(caption));
            valid = valid && wcscmp(caption, L"VeilShot · 工作台") == 0;
            app_language::current.store(Language::English, std::memory_order_relaxed);
            app_language::load(testPath.c_str());
            valid = valid && app_language::isChinese() && wcscmp(app_language::tr(L"Capture History"), L"截图历史") == 0;
            applyInterfaceLanguage(systemPane, Language::English, testPath.c_str());
            valid = valid && pathFieldFitsOneRow();
            GetDlgItemTextW(shortcutPane, 304, caption, ARRAYSIZE(caption));
            valid = valid && wcscmp(caption, L"Region capture") == 0 && !app_language::isChinese();
            app_language::load(testPath.c_str());
            valid = valid && !app_language::isChinese();
            RegDeleteKeyW(HKEY_CURRENT_USER, testPath.c_str());
            app_language::load(testPath.c_str());
            valid = valid && app_language::isChinese();
            app_language::current.store(Language::English, std::memory_order_relaxed);
            save_location::folder = savedFolder;
            refreshSettingsLanguage(systemPane, false);
        }
        image_editor::shutdown();
        capture_cards::shutdown();
        RECT work{-1920, 0, 0, 1040};
        for (RECT area : {RECT{-1900, 10, -1500, 210}, RECT{-300, 700, -10, 1025},
                          RECT{-1910, 20, -10, 1000}}) {
            RECT bar{area.right-160,area.bottom-48,area.right,area.bottom-8};
            auto panel=translation_panel::place(work,area,bar,false,360,936);
            RECT intersection{};
            valid = valid && panel.left>=work.left && panel.top>=work.top &&
                    panel.right<=work.right && panel.bottom<=work.bottom &&
                    !IntersectRect(&intersection,&panel,&bar);
        }
        auto fullPanel=translation_panel::place(work,work,{},true,360,936);
        valid=valid && fullPanel.left==work.left+8 && fullPanel.bottom<=work.bottom;        HWND testOwner=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,app,nullptr);
        if(!testOwner || !translation_panel::create(app,testOwner)) return 8;
        std::wstring longText;
        for(int i=0;i<100;++i) longText+=L"A line of sample translation.\n";
        translation_panel::setText(longText);
        SetWindowPos(translation_panel::window,nullptr,0,0,360,300,SWP_NOACTIVATE|SWP_NOZORDER);
        SendMessageW(translation_panel::content,WM_VSCROLL,SB_PAGEDOWN,0);
        valid=valid && SendMessageW(translation_panel::content,EM_GETFIRSTVISIBLELINE,0,0)>0;
        auto panel=translation_panel::window;
        auto thumb=translation_panel::scrollbar.thumb();
        valid=valid && thumb.maxLine>0 && thumb.thumb.top>thumb.track.top;
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(thumb.thumb.left+2,thumb.thumb.top+1));
        SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(thumb.thumb.left+2,thumb.track.bottom));
        SendMessageW(panel,WM_LBUTTONUP,0,0);
        auto bottom=translation_panel::scrollbar.thumb();
        valid=valid && bottom.thumb.bottom==bottom.track.bottom;
        SendMessageW(panel,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
        translation_panel::setText(L"Short translation");
        valid=valid && translation_panel::scrollbar.thumb().maxLine==0;
        translation_panel::setText(L"Translation\n你好");
        wchar_t displayText[32]{};
        GetWindowTextW(translation_panel::content, displayText, ARRAYSIZE(displayText));
        valid = valid && wcscmp(displayText, L"你好") == 0 && IsWindowEnabled(translation_panel::copyButton);
        workerText = L"previous session";
        closeFrame();
        valid = valid && workerText.empty() && translation_panel::text.empty() &&
                !GetWindowTextLengthW(translation_panel::content) &&
                !SendMessageW(translation_panel::content, EM_CANUNDO, 0, 0);
        ownerProc(testOwner, translationDone, 0, 0);
        owner = testOwner;
        overlay = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0,
                                  owner, nullptr, app, nullptr);
        if (!overlay) return 17;
        hotkeyIds[3] = 445;
        ownerProc(owner, WM_HOTKEY, 445, 0);
        valid = valid && stage == Stage::ScrollSelecting && IsWindowVisible(overlay);
        ownerProc(owner, WM_HOTKEY, 445, 0);
        run(Region);
        valid = valid && stage == Stage::ScrollSelecting;
        frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
        frameProc(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(170, 80));
        frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(170, 80));
        valid = valid && stage == Stage::ScrollReady && IsWindowVisible(scrollControls) && !scrolling.frame &&
                scrollMaskPrepared && !IsWindowVisible(scrollMask);
        frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 40));
        frameProc(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(70, 60));
        frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(70, 60));
        const RECT movedScrollSelection{40, 30, 200, 100};
        valid = valid && stage == Stage::ScrollReady && EqualRect(&selection, &movedScrollSelection) &&
                !dragging && !scrolling.frame;
        frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(200, 65));
        frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(224, 65));
        const RECT positionedControls = scrollControlsFor(scrollSelectionOnScreen(), true);
        valid = valid && selection.right == 224 && EqualRect(&scrollControlBounds, &positionedControls);
        ownerProc(owner, WM_HOTKEY, 445, 0);
        run(Full);
        valid = valid && stage == Stage::ScrollReady && IsWindowVisible(scrollControls);
        frameProc(overlay, WM_KEYDOWN, VK_ESCAPE, 0);
        stage = Stage::Scrolling;
        ownerProc(owner, WM_HOTKEY, 445, 0);
        run(ExtractRegion);
        valid = valid && stage == Stage::Scrolling && !scrolling.frame;
        scrolling.area = {40, 30, 224, 100};
        scrolling.w = 184;
        scrolling.h = 70;
        scrolling.total = 112;
        scrolling.image.assign(size_t(scrolling.w) * scrolling.total, 0xffd4d4d4);
        finishScrollingCapture(scroll_capture::Result::Same, [](HGLOBAL image, HWND) {
            const auto *header = static_cast<const BITMAPINFOHEADER *>(GlobalLock(image));
            if (!header) return false;
            const bool correct = header->biWidth == 184 && header->biHeight == 112;
            GlobalUnlock(image);
            return correct;
        });
        valid = valid && stage == Stage::Idle && capture_cards::cards.size() == 1;
        if (!capture_cards::cards.empty()) {
            const auto &longCard = *capture_cards::cards.back();
            valid = valid && longCard.source.cx == 184 && longCard.source.cy == 112 &&
                    longCard.incomingToDock && longCard.entryOrigin.left == 40;
        }
        capture_cards::shutdown();
        closeFrame();
        if (scrollControls) {
            DestroyWindow(scrollControls);
            scrollControls = nullptr;
        }
        if (scrollMask) {
            DestroyWindow(scrollMask);
            scrollMask = nullptr;
        }
        hotkeyIds[3] = 0;
        run(Region);
        selection = {0, 0, width, height};
        frameProc(overlay, WM_SETCURSOR, 0, HTCLIENT);
        valid = valid && stage == Stage::Selecting && GetCursor() == LoadCursorW(nullptr, IDC_CROSS);
        frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(60, 70));
        frameProc(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(260, 200));
        frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(260, 200));
        valid = valid && stage == Stage::Editing && region_editor::active() && capture_cards::cards.empty();
        if (region_editor::active()) {
            auto &region = *region_editor::session;
            valid = valid && IsRectEmpty(&region.buttons[image_editor::Screenshot]) &&
                    IsRectEmpty(&region.buttons[image_editor::Import]) && IsRectEmpty(&region.buttons[image_editor::Crop]) &&
                    !IsRectEmpty(&region.buttons[image_editor::Highlighter]) &&
                    !IsRectEmpty(&region.buttons[image_editor::CloseWindow]) && !IsRectEmpty(&region.buttons[image_editor::Done]);
            Gdiplus::Bitmap shadowFixture(80, 80, PixelFormat32bppARGB);
            {
                Gdiplus::Graphics graphics(&shadowFixture);
                graphics.Clear(Gdiplus::Color(255, 253, 252, 252));
                Gdiplus::Color navy;
                navy.SetFromCOLORREF(theme::primary);
                region_editor::paintFrameShadow(graphics, {22, 22, 36, 36}, navy);
            }
            Gdiplus::Color edgeShadow, capturePixel, desktopPixel;
            shadowFixture.GetPixel(19, 40, &edgeShadow);
            shadowFixture.GetPixel(27, 40, &capturePixel);
            shadowFixture.GetPixel(3, 40, &desktopPixel);
            valid = valid && edgeShadow.GetR() < desktopPixel.GetR() &&
                    capturePixel.GetValue() == desktopPixel.GetValue();
            ValidateRect(overlay, nullptr);
            frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(120, 120));
            frameProc(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(140, 130));
            HRGN repaint = CreateRectRgn(0, 0, 0, 0);
            valid = valid && repaint && GetUpdateRgn(overlay, repaint, FALSE) > NULLREGION &&
                    PtInRegion(repaint, 55, 120);
            if (repaint) DeleteObject(repaint);
            frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(140, 130));
            valid = valid && selection.left == 80 && selection.top == 80 && selection.right == 280 &&
                    selection.bottom == 210 && EqualRect(&selection, &region.canvas);
            frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(280, 145));
            frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(300, 145));
            valid = valid && selection.right == 300 && selection.bottom == 210;
            runRegionTool(image_editor::Solid);
            frameProc(overlay, WM_SYSKEYDOWN, VK_MENU, 1);
            {
                image_editor::EditorScope scope(region);
                valid = valid && region.panAltDown && region_editor::shownTool() == image_editor::Pan &&
                        region.tool == image_editor::Solid;
            }
            frameProc(overlay, WM_SYSKEYUP, VK_MENU, 0);
            valid = valid && !region.panAltDown;
            frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(100, 100));
            frameProc(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(160, 130));
            frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(160, 130));
            const auto ink = image_editor::swatchColor(region.colorIndex);
            valid = valid && region.shapes.size() == 1 && image_editor::state.shapes.empty();
            const auto finishedImage = region_editor::exportSelection(true);
            if (finishedImage) {
                const auto header = static_cast<const BITMAPINFOHEADER *>(GlobalLock(finishedImage));
                valid = valid && header && header->biWidth == 220 && header->biHeight == 130;
                if (header && header->biWidth == 220 && header->biHeight == 130) {
                    const auto *exportedPixel = reinterpret_cast<const BYTE *>(header + 1) + ((129 - 35) * 220 + 50) * 4;
                    valid = valid && exportedPixel[0] == ink.GetB() &&
                            exportedPixel[1] == ink.GetG() && exportedPixel[2] == ink.GetR();
                }
                if (header) GlobalUnlock(finishedImage);
                GlobalFree(finishedImage);
            } else valid = false;
            finishRegionCapture([](HGLOBAL, HWND) { return false; });
            valid = valid && stage == Stage::Editing && region_editor::active() && capture_cards::cards.empty();
            finishRegionCapture([](HGLOBAL image, HWND) { return GlobalSize(image) > sizeof(BITMAPINFOHEADER); });
            valid = valid && stage == Stage::Idle && !region_editor::active() && capture_cards::cards.size() == 1;
            if (!capture_cards::cards.empty()) {
                const auto &newCard = *capture_cards::cards.back();
                valid = valid && newCard.source.cx == 220 && newCard.source.cy == 130 &&
                        newCard.incomingToDock && !IsRectEmpty(&newCard.entryOrigin);
            }
            capture_cards::shutdown();
        }
        hotkeyIds[2] = 444;
        ownerProc(owner, WM_HOTKEY, 444, 0);
        frameProc(overlay, WM_SETCURSOR, 0, HTCLIENT);
        valid = valid && stage == Stage::Selecting && extractingSelection && GetCursor() == extractCursor;
        frameProc(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
        frameProc(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(170, 80));
        frameProc(overlay, WM_LBUTTONUP, 0, MAKELPARAM(170, 80));
        valid = valid && stage == Stage::Recognizing && extractingSelection &&
                IsWindowVisible(overlay) && !IsRectEmpty(&loadingBounds) &&
                !IsWindowVisible(translation_panel::window) && translationWorker.joinable();
        frameProc(overlay, WM_KEYDOWN, VK_ESCAPE, 0);
        valid = valid && stage == Stage::Idle && !IsWindowVisible(overlay) && IsRectEmpty(&loadingBounds);
        if (translationWorker.joinable()) translationWorker.join();
        workerReady = false;
        valid = valid && workerClipboard;
        cancelEvent.close();
        KillTimer(owner, translationTimer);
        stage = Stage::Recognizing;
        loadingBounds = {10, 10, 134, 48};
        ShowWindow(overlay, SW_SHOWNOACTIVATE);
        workerClipboard = workerReady = true;
        workerCompleted = false;
        workerRevision = revision;
        translationWorker = std::thread([] {});
        ownerProc(owner, translationDone, 0, 0);
        valid = valid && stage == Stage::Idle && !IsWindowVisible(overlay) && IsRectEmpty(&loadingBounds);
        hotkeyIds[2] = 0;
        DestroyWindow(overlay);
        overlay = owner = nullptr;
        DestroyWindow(testOwner);
        toast::shutdown();
        HWND toastAnchor = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", nullptr, WS_POPUP,
                                          96, 80, 550, 340, nullptr, nullptr, app, nullptr);
        ShowWindow(toastAnchor, SW_SHOWNOACTIVATE);
        toast::applicationWindow = toastAnchor;
        toast::show(nullptr, L"First notification");
        toast::show(nullptr, L"Second notification", toast::Kind::Success);
        if (toast::items.size() == 2) {
            const auto &older = toast::items.front(), &newer = toast::items.back();
            const auto lastStart = newer.start;
            toast::advance(lastStart + toast::checkDuration / 2);
            valid = valid && newer.checkFrame > 0 && newer.checkFrame < toast::checkFrames;
            toast::advance(lastStart + toast::enterMs);
            MONITORINFO toastMonitor{sizeof(toastMonitor)};
            valid = valid && toastAnchor && GetWindow(newer.window, GW_OWNER) == nullptr &&
                    GetMonitorInfoW(MonitorFromWindow(toastAnchor, MONITOR_DEFAULTTONEAREST), &toastMonitor) &&
                    EqualRect(&newer.work, &toastMonitor.rcWork) &&
                    older.targetY - newer.targetY - newer.size.cy == 12 &&
                    newer.checkFrame == toast::checkFrames &&
                    newer.shown.y == toastMonitor.rcWork.top + toast::margin - toast::shadowStyle.inset &&
                    newer.shown.y < older.shown.y &&
                    (GetWindowLongPtrW(newer.window, GWL_EXSTYLE) & WS_EX_NOACTIVATE);
            ShowWindow(toastAnchor, SW_HIDE);
            toast::advance(lastStart + toast::enterMs + 1);
            valid = valid && toast::items.size() == 2;
            toast::advance(lastStart + toast::enterMs + toast::holdMs + toast::leaveMs);
        } else {
            valid = false;
        }
        valid = valid && toast::items.empty() && !toast::timer;
        toast::shutdown();
        toast::applicationWindow = nullptr;
        if (toastAnchor) DestroyWindow(toastAnchor);
        Gdiplus::GdiplusShutdown(graphicsToken);
        return valid ? 0 : 4;
    }
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\VeilShot.Desktop.Home");
    if(instance && GetLastError()==ERROR_ALREADY_EXISTS){
        HWND existing=FindWindowW(L"VeilShotOwner",L"VeilShot");
        if(existing){
            DWORD pid{};GetWindowThreadProcessId(existing,&pid);AllowSetForegroundWindow(pid);
            if(wcscmp(args,L"--background")!=0)PostMessageW(existing,showWorkbenchMessage,0,0);
        }
        CloseHandle(instance);return 0;
    }
    migrateSettings();
    app_language::load(settingsPath);
    using SetDpiContext = BOOL(WINAPI *)(HANDLE);
    auto user32 = GetModuleHandleW(L"user32.dll");
    auto dpi = user32 ? reinterpret_cast<SetDpiContext>(
        GetProcAddress(user32, "SetProcessDpiAwarenessContext")) : nullptr;
    if (!dpi || !dpi(reinterpret_cast<HANDLE>(INT_PTR(-4))))
        SetProcessDPIAware();
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return 1;
    WNDCLASSW wc{};
    wc.hInstance = app;
    wc.hIcon = LoadIconW(app, MAKEINTRESOURCEW(100));
    wc.lpszClassName = L"VeilShotOwner";
    wc.lpfnWndProc = ownerProc;
    RegisterClassW(&wc);
    owner = CreateWindowW(wc.lpszClassName, L"VeilShot", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, app,
                          nullptr);
    wc.lpszClassName = L"VeilShotCapture";
    wc.lpfnWndProc = frameProc;
    wc.hCursor = LoadCursor(nullptr, IDC_CROSS);
    RegisterClassW(&wc);
    overlay = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"VeilShot", WS_POPUP, 0, 0, 0, 0,
                              owner, nullptr, app, nullptr);
    wc.lpszClassName = L"VeilShotReader";
    wc.lpfnWndProc = readerProc;
    wc.style = CS_DBLCLKS;
    RegisterClassW(&wc);
    reader = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"VeilShot", WS_POPUP, 0, 0, 0, 0,
                             owner, nullptr, app, nullptr);
    if (!owner || !overlay || !reader || !translation_panel::create(app,overlay) ||
        !capture_cards::registerWindow(app) ||
        !image_editor::create(app, {workbenchScreenshot, workbenchNewImage, finishWorkbench}))
        return 2;
    capture_cards::editDocument = editCaptureCard;
    tray.cbSize = sizeof(tray);
    tray.hWnd = owner;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    tray.uCallbackMessage = trayEvent;
    tray.hIcon = static_cast<HICON>(LoadImageW(app, MAKEINTRESOURCEW(100), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    if (!tray.hIcon) tray.hIcon = wc.hIcon;
    wcscpy_s(tray.szTip, app_language::tr(L"VeilShot · Screen Capture"));
    const auto startupFailure = [](const wchar_t *message) {
        toast::show(owner, message, toast::Kind::Error);
        MSG messageLoop{};
        while (!toast::items.empty() && GetMessageW(&messageLoop, nullptr, 0, 0) > 0)
            DispatchMessageW(&messageLoop);
        toast::shutdown();
    };
    if (!Shell_NotifyIconW(NIM_ADD, &tray)) {
        startupFailure(app_language::tr(L"Could not create the tray icon."));
        return 5;
    }
    tray.uVersion = NOTIFYICON_VERSION_4;
    trayVersion4 = Shell_NotifyIconW(NIM_SETVERSION, &tray) != FALSE;
    loadShortcuts();
    save_location::load();
    if (!createSettingsPanes(app) || !screenshot_history::create(app)) {
        startupFailure(app_language::tr(L"Could not create the Workbench panels."));
        return 3;
    }
    screenshot_history::start();
    const HRESULT ole = OleInitialize(nullptr);
    if (wcscmp(args, L"--background") != 0) showWorkbench();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (image_editor::state.window &&
            (msg.hwnd == image_editor::state.window || IsChild(image_editor::state.window, msg.hwnd)) &&
            image_editor::handlePanModifier(msg.message, msg.wParam)) continue;
        if (image_editor::handleHistoryShortcut(msg)) continue;
        if (image_editor::state.activeSettings >= 0 && image_editor::state.activeSettings != image_editor::ScreenshotHistory) {
            HWND pane = image_editor::state.settingsPanels[image_editor::state.activeSettings];
            if ((msg.hwnd == pane || IsChild(pane, msg.hwnd)) && IsDialogMessageW(pane, &msg)) continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    closeFrame();
    if (scrollControls) DestroyWindow(scrollControls);
    if (scrollMask) DestroyWindow(scrollMask);
    if (scrollPreview) DestroyWindow(scrollPreview);
    screenshot_history::stopWriter();
    screenshot_history::entries.clear();
    image_editor::shutdown();
    capture_cards::shutdown();
    if (SUCCEEDED(ole)) OleUninitialize();
    if (translationWorker.joinable()) translationWorker.join();
    KillTimer(owner, translationTimer);
    cancelEvent.close();
    Shell_NotifyIconW(NIM_DELETE, &tray);
    DestroyWindow(overlay);
    DestroyWindow(owner);
    toast::shutdown();
    Gdiplus::GdiplusShutdown(token);
    if(instance)CloseHandle(instance);
    return 0;
}
