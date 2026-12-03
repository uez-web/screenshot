#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_set>
#include <thread>
#include <mutex>
#include "translation.h"
#include "theme.h"
#include "translation_panel.h"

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
    Extract
};
enum class Stage { Idle, Selecting, Editing, Redacting, Reading };
constexpr UINT trayEvent = WM_APP + 1;
HWND owner, overlay, reader;
HWND home;
HFONT homeHeading;
constexpr UINT showHome = WM_APP + 18;
NOTIFYICONDATAW tray{};
HDC snapshot;
HDC backdrop;
HBITMAP backdropBitmap;
constexpr int frameThickness = 3;

constexpr UINT translationDone = WM_APP + 2;
unsigned revision;
translation::Handle cancelEvent;
std::thread translationWorker;
std::mutex resultMutex;
std::wstring workerText;
unsigned workerRevision;
bool workerReady;
constexpr UINT_PTR translationTimer = 73;

void cancelTranslation() {
    std::lock_guard<std::mutex> lock(resultMutex);
    if (cancelEvent.h) SetEvent(cancelEvent.h);
    std::wstring().swap(workerText);
}
bool translationPending, fullCapture;
RECT selection{};
RECT toolbar(RECT s);
void positionPanel() {
    RECT selected=selection, tools=toolbar(selection);
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN), y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    OffsetRect(&selected,x,y);OffsetRect(&tools,x,y);
    translation_panel::position(selected,tools,fullCapture);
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

bool dragging;
constexpr int mosaicTile = 14;
using MaskStroke = std::vector<RECT>;
std::vector<MaskStroke> masks, undoneMasks;
MaskStroke stroke;
std::unordered_set<size_t> strokeTiles;
POINT lastBrushPoint;
HCURSOR eraserCursor;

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
                             MAKEWORD('F', MOD_CONTROL | MOD_ALT)};
constexpr BYTE modifiers[] = {MOD_CONTROL,
                              MOD_ALT,
                              MOD_SHIFT,
                              MOD_CONTROL | MOD_ALT,
                              MOD_CONTROL | MOD_SHIFT,
                              MOD_ALT | MOD_SHIFT,
                              MOD_CONTROL | MOD_ALT | MOD_SHIFT};
constexpr const wchar_t *modifierNames[] = {
    L"Ctrl", L"Alt", L"Shift", L"Ctrl+Alt", L"Ctrl+Shift", L"Alt+Shift", L"Ctrl+Alt+Shift"};
constexpr wchar_t settingsPath[] = L"Software\\SCREEN";
WORD shortcuts[] = {defaults[0], defaults[1]};
int hotkeyIds[2]{};
bool settingsPage;
bool hideHomeOnCapture;
void openPage(bool settings);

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
void loadShortcuts() {
    DWORD packed = 0, size = sizeof(packed);
    if (RegGetValueW(HKEY_CURRENT_USER, settingsPath, L"Shortcuts", RRF_RT_REG_DWORD, nullptr,
                     &packed, &size) == ERROR_SUCCESS &&
        LOWORD(packed) != HIWORD(packed) && !shortcutLabel(LOWORD(packed)).empty() &&
        !shortcutLabel(HIWORD(packed)).empty()) {
        shortcuts[0] = LOWORD(packed);
        shortcuts[1] = HIWORD(packed);
    }
    for (int i = 0; i < 2; ++i)
        hotkeyIds[i] = bindShortcut(shortcuts[i], 1000 + i);
}
// Keep existing registrations until both new bindings and their persistent value are ready.
const wchar_t *applyShortcuts(const WORD (&requested)[2]) {
    if (requested[0] == requested[1])
        return L"局部截图和全屏截图需要使用不同的快捷键。";
    int next[2]{};
    bool fresh[2]{};
    const wchar_t *error = nullptr;
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j)
            if (requested[i] == shortcuts[j])
                next[i] = hotkeyIds[j];
        if (next[i])
            continue;
        int id = 1000;
        while (id == hotkeyIds[0] || id == hotkeyIds[1] || id == next[0])
            ++id;
        next[i] = bindShortcut(requested[i], id);
        if (!next[i]) {
            error = i ? L"全屏截图快捷键不可用，请换一个组合。"
                      : L"局部截图快捷键不可用，请换一个组合。";
            break;
        }
        fresh[i] = true;
    }
    DWORD packed = MAKELONG(requested[0], requested[1]);
    if (!error && RegSetKeyValueW(HKEY_CURRENT_USER, settingsPath, L"Shortcuts", REG_DWORD, &packed,
                                  sizeof(packed)) != ERROR_SUCCESS)
        error = L"无法保存快捷键设置，原设置仍然有效。";
    if (error) {
        for (int i = 0; i < 2; ++i)
            if (fresh[i])
                UnregisterHotKey(owner, next[i]);
        return error;
    }
    for (int old : hotkeyIds)
        if (old && old != next[0] && old != next[1])
            UnregisterHotKey(owner, old);
    for (int i = 0; i < 2; ++i) {
        hotkeyIds[i] = next[i];
        shortcuts[i] = requested[i];
    }
    return nullptr;
}
void selectShortcut(HWND dlg, int row, WORD shortcut) {
    int mod = 110 + row * 2;
    for (int i = 0; i < int(ARRAYSIZE(modifiers)); ++i)
        if (modifiers[i] == HIBYTE(shortcut))
            SendDlgItemMessageW(dlg, mod, CB_SETCURSEL, i, 0);
    HWND keys = GetDlgItem(dlg, mod + 1);
    int index = int(SendMessageW(keys, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                 reinterpret_cast<LPARAM>(keyLabel(LOBYTE(shortcut)).c_str())));
    SendMessageW(keys, CB_SETCURSEL, index, 0);
}
void initShortcuts(HWND dlg) {
        for (int i = 0; i < 2; ++i) {
            int mod = 110 + 2 * i;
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
        WORD requested[2]{};
        for (int i = 0; i < 2; ++i) {
            int mod = 110 + 2 * i;
            auto m = SendDlgItemMessageW(dlg, mod, CB_GETCURSEL, 0, 0);
            auto k = SendDlgItemMessageW(dlg, mod + 1, CB_GETCURSEL, 0, 0);
            if (m < 0 || m >= int(ARRAYSIZE(modifiers)) || k < 0)
                return;
            requested[i] = MAKEWORD(SendDlgItemMessageW(dlg, mod + 1, CB_GETITEMDATA, k, 0), modifiers[m]);
        }
        auto error=applyShortcuts(requested);
        SetDlgItemTextW(dlg,309,error?error:L"快捷键已保存。");
}
RECT rectangle(POINT a, POINT b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
}
POINT clampPoint(POINT p, RECT r) {
    return {std::clamp(p.x, r.left, r.right), std::clamp(p.y, r.top, r.bottom)};
}
void releaseFrame() {
    if (backdrop)
        DeleteDC(backdrop);
    if (backdropBitmap)
        DeleteObject(backdropBitmap);
    backdrop = nullptr;
    backdropBitmap = nullptr;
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
void blurRow(const BYTE *row, const BYTE *above, const BYTE *below, BYTE *dest, int widthPixels) {
    for (int x = 0; x < widthPixels; ++x) {
        const size_t i = size_t(x) * 4;
        const size_t left = x ? i - 4 : i;
        const size_t right = x + 1 < widthPixels ? i + 4 : i;
        for (int c = 0; c < 3; ++c) {
            unsigned neighbors = row[left + c] + row[right + c] + above[i + c] + below[i + c];
            unsigned sum = 48u * row[i + c] + 3u * neighbors;
            dest[i + c] = BYTE((sum + 32) / 64);
        }
        dest[i + 3] = 255;
    }
}
// A center-weighted one-pixel blur keeps fine strokes legible outside the selection.
void prepareBackdrop() {
    if (!snapshot || !pixels || !image_bounds::pixelBytes(width, height)) return;
    backdrop = CreateCompatibleDC(snapshot);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, image_bounds::pixelBytes(width, height)};
    void *out = nullptr;
    backdropBitmap = CreateDIBSection(snapshot, &info, DIB_RGB_COLORS, &out, nullptr, 0);
    if (out && backdrop && backdropBitmap && SelectObject(backdrop, backdropBitmap)) {
        const size_t stride = size_t(width) * 4;
        for (int y = 0; y < height; ++y) {
            const BYTE *row = pixels + size_t(y) * stride;
            const BYTE *above = y ? row - stride : row;
            const BYTE *below = y + 1 < height ? row + stride : row;
            BYTE *dest = static_cast<BYTE *>(out) + size_t(y) * stride;
            blurRow(row, above, below, dest, width);
        }
        return;
    }
    if (backdrop)
        DeleteDC(backdrop);
    if (backdropBitmap)
        DeleteObject(backdropBitmap);
    backdrop = nullptr;
    backdropBitmap = nullptr;
}
void closeFrame() {
    cancelTranslation();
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
    if (GetCapture() == overlay)
        ReleaseCapture();
    ShowWindow(overlay, SW_HIDE);
    ShowWindow(reader, SW_HIDE);
    releaseFrame();
    stage = Stage::Idle;
    masks.clear();
    undoneMasks.clear();
    stroke.clear();
    strokeTiles.clear();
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
    MessageBoxW(stage == Stage::Idle ? owner : overlay, msg, L"SCREEN", MB_ICONWARNING);
}
void begin(bool full, const RECT *area = nullptr) {
    if (hideHomeOnCapture) ShowWindow(home, SW_HIDE);
    closeFrame();
    fullCapture=full;
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!image_bounds::pixelBytes(width, height)) {
        fail(L"桌面尺寸超出支持范围。");
        return;
    }
    HDC desktop = GetDC(nullptr);
    if (!desktop) { fail(L"未能读取桌面。"); return; }
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, image_bounds::pixelBytes(width, height)};
    snapshot = CreateCompatibleDC(desktop);
    void *data = nullptr;
    bitmap = CreateDIBSection(desktop, &info, DIB_RGB_COLORS, &data, nullptr, 0);
    pixels = static_cast<BYTE *>(data);
    if (bitmap && snapshot)
        oldBitmap = SelectObject(snapshot, bitmap);
    BOOL ok = snapshot && pixels && oldBitmap &&
              BitBlt(snapshot, 0, 0, width, height, desktop, x, y, SRCCOPY | CAPTUREBLT);
    ReleaseDC(nullptr, desktop);
    if (!ok) {
        releaseFrame();
        fail(L"未能捕获桌面。");
        return;
    }
    GdiFlush();
    selection = full ? RECT{0, 0, width, height} : RECT{};
    if (area) {
        selection = *area;
        OffsetRect(&selection, -x, -y);
        RECT desktopBounds{0, 0, width, height};
        if (!IntersectRect(&selection, &selection, &desktopBounds)) {
            closeFrame();
            return;
        }
    }
    stage = (area || full) ? Stage::Editing : Stage::Selecting;
    if (!full)
        prepareBackdrop();
    SetWindowPos(overlay, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
    SetForegroundWindow(overlay);
    SetFocus(overlay);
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
        Gdiplus::Bitmap img(h->biWidth, h->biHeight, -stride, PixelFormat32bppRGB, top);
        ok = img.Save(temp, &png, nullptr) == Gdiplus::Ok;
    }
    GlobalUnlock(dib);
    if (ok)
        ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok)
        DeleteFileW(temp);
    return ok;
}
void exportFrame(bool file) {
    wchar_t path[MAX_PATH] = L"SCREEN.png";
    if (file) {
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = overlay;
        dialog.lpstrFilter = L"PNG 图像\0*.png\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = MAX_PATH;
        dialog.lpstrDefExt = L"png";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&dialog))
            return;
    }
    HGLOBAL dib = flatten();
    if (!dib) {
        fail(L"内存不足，无法导出选区。");
        return;
    }
    bool ok = false;
    if (file)
        ok = savePng(dib, path);
    else if (OpenClipboard(owner)) {
        ok = EmptyClipboard() && SetClipboardData(CF_DIB, dib);
        if (ok)
            dib = nullptr;
        CloseClipboard();
    }
    if (dib)
        GlobalFree(dib);
    if (ok)
        closeFrame();
    else
        fail(L"导出失败。选区仍然保留，可重试。");
}
Command panelAction() { return translation_panel::extracting ? Extract : Translate; }
void run(UINT id) {
    switch (id) {
    case Region:
    case Full:
        begin(id == Full);
        break;
    case Live: {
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
        begin(false, &r);
        break;
    }
    case Copy:
    case Save:
        if (stage == Stage::Editing || stage == Stage::Redacting)
            exportFrame(id == Save);
        break;
    case Mask:
        if (stage == Stage::Redacting)
            stage = Stage::Editing;
        else if (stage == Stage::Editing && prepareMosaic())
            stage = Stage::Redacting;
        else if (stage == Stage::Editing)
            fail(L"无法创建马赛克预览。");
        InvalidateRect(overlay, nullptr, FALSE);
        break;
    case Extract:
    case Translate: {
        if(stage!=Stage::Editing && stage!=Stage::Redacting) break;
        bool extract = id == Extract;
        translation_panel::setMode(extract);
        translation_panel::setText(extract ? L"正在提取选区文字…" : L"正在识别并翻译选区…");
        positionPanel();
        if(translationWorker.joinable()){cancelTranslation();translationPending=true;break;}
        translationPending=false;
        bool english=translation_panel::english;
        HGLOBAL image = flatten();
        if (!image) {
            translation_panel::setText(L"无法读取选区。");positionPanel();
            break;
        }
        cancelEvent.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!cancelEvent.h || !SetTimer(owner, translationTimer, 250, nullptr)) {
            GlobalFree(image);
            cancelEvent.close();
            translation_panel::setText(L"无法启动文字识别任务。");
            break;
        }
        try {
            translationWorker = std::thread([image, english, extract, version = revision, target = owner] {
                std::wstring result;
                try {
                    auto operation = extract ? translation::Operation::Extract : translation::Operation::Translate;
                    result = translation::processText(image, translation::directory(), english, operation, nullptr, cancelEvent.h);
                } catch (...) {
                    // Empty results display a task failure on the UI thread.
                }
                GlobalFree(image);
                {
                    std::lock_guard<std::mutex> lock(resultMutex);
                    if (WaitForSingleObject(cancelEvent.h, 0) == WAIT_TIMEOUT)
                        workerText.swap(result);
                    workerRevision = version;
                    workerReady = true;
                }
                PostMessageW(target, translationDone, 0, 0);
            });
        } catch (...) {
            KillTimer(owner, translationTimer);
            cancelEvent.close();
            GlobalFree(image);
            translation_panel::setText(L"无法启动文字识别任务。");
        }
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
        openPage(true);
        break;
    }
}
#include "main_pages.h"
INT_PTR CALLBACK homeProc(HWND wnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_INITDIALOG:{
        DWORD hidden = 0, bytes = sizeof(hidden);
        hideHomeOnCapture = RegGetValueW(HKEY_CURRENT_USER, settingsPath, L"HideHomeOnCapture",
            RRF_RT_REG_DWORD, nullptr, &hidden, &bytes) == ERROR_SUCCESS && hidden == 1;
        auto app=GetModuleHandleW(nullptr);
        auto logo=LoadIconW(app,MAKEINTRESOURCEW(100));
        if(auto dwm=LoadLibraryW(L"dwmapi.dll")){
            using SetWindowAttribute=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
            auto setAttribute=reinterpret_cast<SetWindowAttribute>(GetProcAddress(dwm,"DwmSetWindowAttribute"));
            BOOL dark=TRUE;
            if(setAttribute)setAttribute(wnd,20,&dark,sizeof(dark));
            FreeLibrary(dwm);
        }
        SendMessageW(wnd,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(logo));
        SendMessageW(wnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(logo));
        LOGFONTW lf{};
        GetObjectW(reinterpret_cast<HFONT>(SendMessageW(wnd,WM_GETFONT,0,0)),sizeof(lf),&lf);
        lf.lfWeight=FW_BOLD;homeHeading=CreateFontIndirectW(&lf);
        initShortcuts(wnd);
        for(int id:{110,111,112,113})
            systemComboProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(GetDlgItem(wnd,id),GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(shortcutComboProc)));
        for(int id:{301,303,306})SendDlgItemMessageW(wnd,id,WM_SETFONT,reinterpret_cast<WPARAM>(homeHeading),TRUE);
        switchPage(wnd,false);
        return TRUE;
    }
    case WM_CTLCOLORDLG:case WM_CTLCOLORSTATIC:{
        auto dc=reinterpret_cast<HDC>(wp);
        SetDCBrushColor(dc,pageBg);SetBkColor(dc,pageBg);
        int id=msg==WM_CTLCOLORSTATIC?GetDlgCtrlID(reinterpret_cast<HWND>(lp)):0;
        SetTextColor(dc,(id==302||id==307)?theme::muted:theme::white);
        return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
    }
    case WM_MEASUREITEM:{
        auto m=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
        if(m->CtlType!=ODT_COMBOBOX)return FALSE;
        RECT row{0,0,0,13};MapDialogRect(wnd,&row);m->itemHeight=row.bottom;
        return TRUE;
    }
    case WM_CTLCOLORLISTBOX:{
        auto dc=reinterpret_cast<HDC>(wp);
        SetDCBrushColor(dc,theme::surface);SetBkColor(dc,theme::surface);SetTextColor(dc,theme::body);
        return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
    }
    case WM_DRAWITEM:{
        auto item=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(item->CtlType!=ODT_COMBOBOX)return drawPageControl(item);
        auto dc=item->hDC;
        const bool highlighted=(item->itemState&ODS_SELECTED)!=0;
        SetDCBrushColor(dc,highlighted?theme::white:theme::surface);
        FillRect(dc,&item->rcItem,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        if(item->itemID!=UINT(-1)){
            wchar_t label[64]{};
            SendMessageW(item->hwndItem,CB_GETLBTEXT,item->itemID,reinterpret_cast<LPARAM>(label));
            SetTextColor(dc,highlighted?theme::black:theme::body);SetBkMode(dc,TRANSPARENT);
            RECT r=item->rcItem;r.left+=6;DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER);
        }
        return TRUE;
    }
    case WM_COMMAND:
        switch(LOWORD(wp)){
        case 212:case 213:switchPage(wnd,LOWORD(wp)==213);return TRUE;
        case 114:
            for(int i=0;i<2;++i)selectShortcut(wnd,i,defaults[i]);
            SetDlgItemTextW(wnd,309,L"点击保存快捷键以应用默认组合。");return TRUE;
        case 115:saveShortcuts(wnd);return TRUE;
        case 308:toggleStartup(wnd);return TRUE;
        case 311:{
            DWORD hidden = !hideHomeOnCapture;
            if (RegSetKeyValueW(HKEY_CURRENT_USER, settingsPath, L"HideHomeOnCapture", REG_DWORD,
                                &hidden, sizeof(hidden)) == ERROR_SUCCESS) {
                hideHomeOnCapture = hidden != 0;
                SetDlgItemTextW(wnd,311,hideHomeOnCapture?L"已开启":L"已关闭");
                SetDlgItemTextW(wnd,309,L"截图设置已更新。");
            } else SetDlgItemTextW(wnd,309,L"无法保存截图设置。");
            return TRUE;
        }
        case 217:{
            wchar_t exe[MAX_PATH]{},contact[1024]{};
            GetModuleFileNameW(nullptr,exe,MAX_PATH);
            std::wstring path(exe);
            path=path.substr(0,path.find_last_of(L'\\')+1)+L"screen.ini";
            GetPrivateProfileStringW(L"Contact",L"Details",L"联系方式待公布。",contact,1024,path.c_str());
            MessageBoxW(wnd,contact,L"SCREEN · 联系我们",MB_OK);
            return TRUE;
        }
        case IDCANCEL:ShowWindow(wnd,SW_HIDE);return TRUE;
        }
        return FALSE;
    case showHome:openPage(false);return TRUE;
    case WM_CLOSE:ShowWindow(wnd,SW_HIDE);return TRUE;
    case WM_DESTROY:DeleteObject(homeHeading);return TRUE;
    }
    return FALSE;
}
void trayMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m,0,showHome,L"打开 SCREEN 首页");
    for (int i = 0; i < 2; ++i) {
        std::wstring label = i ? L"全屏截图" : L"局部截图";
        label += hotkeyIds[i] ? L"\t" : L"（不可用）\t";
        AppendMenuW(m, 0, i ? Full : Region, (label + shortcutLabel(shortcuts[i])).c_str());
    }
    AppendMenuW(m, 0, Settings, L"设置…");
    AppendMenuW(m, 0, Quit, L"退出 SCREEN");
    POINT p;
    GetCursorPos(&p);
    HWND target = owner;
    SetForegroundWindow(target);
    UINT id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, target, nullptr);
    DestroyMenu(m);
    if(id==showHome)openPage(false);
    else if (id == Region || id == Full)
        PostMessageW(owner, WM_COMMAND, id, 0);
    else
        run(id);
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
        DrawTextW(dc, L"SCREEN  ·  拖动移动  /  双击截取", -1, &label,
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
void decoration(HDC dc, RECT r) {
    auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));

    RECT border = r;
    for (int i = 0; i < frameThickness && !IsRectEmpty(&border); ++i) {
        SetDCBrushColor(dc, i==0 ? theme::black : theme::white);
        FrameRect(dc, &border, brush);
        InflateRect(&border, -1, -1);
    }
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
    if (stage == Stage::Selecting || dragging)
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
        Gdiplus::Pen pen(color, action == Copy ? 2.3f : 1.7f);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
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
            graphics.DrawRectangle(&pen, 2, 2, 16, 16);
            Gdiplus::SolidBrush tile(color);
            for (int row = 0; row < 4; ++row)
                for (int col = row % 2; col < 4; col += 2)
                    graphics.FillRectangle(&tile, 2 + col * 4, 2 + row * 4, 4, 4);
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
            // A compact 文 / A mark, drawn with the same strokes as the other icons.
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
            graphics.DrawLine(&pen, 3, 3, 17, 17);
            graphics.DrawLine(&pen, 17, 3, 3, 17);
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
    RECT bar = toolbar(r), label = dimensions(r);
    InvalidateRect(wnd, &bar, FALSE);
    InvalidateRect(wnd, &label, FALSE);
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
        int i = gesture - 2;
        if (i % 3 == 0)
            r.left = std::clamp<LONG>(r.left + dx, 0, r.right - 1);
        if (i % 3 == 2)
            r.right = std::clamp<LONG>(r.right + dx, r.left + 1, width);
        if (i / 3 == 0)
            r.top = std::clamp<LONG>(r.top + dy, 0, r.bottom - 1);
        if (i / 3 == 2)
            r.bottom = std::clamp<LONG>(r.bottom + dy, r.top + 1, height);
    }
    return r;
}
LRESULT CALLBACK frameProc(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
    RECT desktop{0, 0, width, height};
    switch (msg) {
    case translation_panel::dismiss:
        cancelTranslation();
        translationPending = false;
        ++revision;
        translation_panel::clear();
        return 0;
    case translation_panel::changeDirection:
        ++revision;run(panelAction());return 0;
    case WM_SETCURSOR: {
        POINT mouse;
        GetCursorPos(&mouse);
        ScreenToClient(wnd, &mouse);
        int handle = stage == Stage::Selecting ? 0 : hitHandle(mouse);
        LPCWSTR cursor = IDC_CROSS;
        RECT bar = toolbar(selection);
        if (stage != Stage::Selecting && !dragging && PtInRect(&bar, mouse))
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
        HDC dc = BeginPaint(wnd, &ps);
        auto r = ps.rcPaint;
        if (snapshot) {
            int saved = SaveDC(dc);
            if (backdrop && saved)
                ExcludeClipRect(dc, selection.left, selection.top, selection.right,
                                selection.bottom);
            BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   backdrop ? backdrop : snapshot, r.left, r.top, SRCCOPY);
            if (saved)
                RestoreDC(dc, saved);
            RECT inside{};
            if (backdrop && IntersectRect(&inside, &r, &selection))
                BitBlt(dc, inside.left, inside.top, inside.right - inside.left,
                       inside.bottom - inside.top, snapshot, inside.left, inside.top, SRCCOPY);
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
        if (!IsRectEmpty(&selection))
            decoration(dc, selection);
        EndPaint(wnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        if (stage != Stage::Selecting) {
            RECT bar = toolbar(selection);
            if (PtInRect(&bar, p)) {
                UINT action = actionAt((p.x - bar.left) / cellWidth);
                if (actionEnabled(action))
                    run(action);
                return 0;
            }
        }
        gesture = stage == Stage::Selecting ? 0 : hitHandle(p);
        if (!gesture && stage == Stage::Editing && PtInRect(&selection, p))
            gesture = 1;
        if (gesture || stage == Stage::Selecting ||
            (stage == Stage::Redacting && PtInRect(&selection, p))) {
            cancelTranslation();
            ++revision;
            anchor = p;
            initialSelection = selection;
            dragging = true;
            if(IsWindowVisible(translation_panel::window)){
                translation_panel::setText(translation_panel::extracting ? L"松开鼠标后更新原文" : L"松开鼠标后更新翻译");positionPanel();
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
        if (dragging) {
            bool selecting = gesture || stage == Stage::Selecting;
            if (selecting) {
                RECT old = selection;
                selection = gesture ? adjustSelection(p) : rectangle(anchor, clampPoint(p, desktop));
                const RECT &active = selection;
                if(IsWindowVisible(translation_panel::window))positionPanel();
                invalidateDecorations(wnd, old);
                invalidateDecorations(wnd, active);
                RECT common{};
                IntersectRect(&common, &old, &active);
                InflateRect(&common, -frameThickness, -frameThickness);
                auto edges = [wnd, common](RECT r) {
                    if (IsRectEmpty(&common)) {
                        InvalidateRect(wnd, &r, FALSE);
                        return;
                    }
                    RECT strips[] = {{r.left, r.top, r.right, common.top},
                                     {r.left, common.bottom, r.right, r.bottom},
                                     {r.left, common.top, common.left, common.bottom},
                                     {common.right, common.top, r.right, common.bottom}};
                    for (auto &strip : strips)
                        InvalidateRect(wnd, &strip, FALSE);
                };
                edges(old);
                edges(active);
            } else {
                RECT dirty = brushSegment(lastBrushPoint,p);
                lastBrushPoint = p;
                if (!IsRectEmpty(&dirty)) InvalidateRect(wnd,&dirty,FALSE);
            }
            if (msg == WM_LBUTTONUP) {
                dragging = false;
                ReleaseCapture();
                if (stage == Stage::Selecting) {
                    if (IsRectEmpty(&selection))
                        closeFrame();
                    else {
                        stage = Stage::Editing;
                        invalidateDecorations(wnd, selection);
                    }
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
        else if (!dragging) {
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
    if (msg == translationDone || (msg == WM_TIMER && key == translationTimer)) {
        std::wstring result;
        unsigned version;
        {
            std::lock_guard<std::mutex> lock(resultMutex);
            if (!workerReady) return 0;
            result.swap(workerText);
            version = workerRevision;
            workerReady = false;
        }
        translationWorker.join();
        cancelEvent.close();
        KillTimer(wnd, translationTimer);
        if(IsWindowVisible(translation_panel::window) && !dragging){
            if(translationPending)run(panelAction());
            else if(version==revision){
                translation_panel::setText(result.empty() ? L"文字处理失败。" : result);positionPanel();
            }
        }
        return 0;
    }
    if(msg==trayEvent && value==WM_LBUTTONUP){openPage(false);return 0;}
    if (msg == trayEvent && value == WM_RBUTTONUP) {
        trayMenu();
        return 0;
    }
    if (msg == WM_HOTKEY) {
            for (int i = 0; i < 2; ++i)
                if (int(key) == hotkeyIds[i])
                    run(i ? Full : Region);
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
    if (!wcscmp(args, L"--self-test")) {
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
        valid = valid && eraserCursor && stepMaskHistory(Undo) && masks.empty() &&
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
        prepareBackdrop();
        // A thin dark stroke on white must retain strong local contrast.
        valid = valid && backdrop && GetPixel(backdrop, 30, 24) == RGB(239, 239, 239) &&
                GetPixel(backdrop, 36, 24) == RGB(24, 24, 24) &&
                GetPixel(backdrop, 24, 24) == RGB(227, 227, 227) &&
                GetPixel(snapshot, 24, 24) == RGB(255, 255, 255);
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
        releaseFrame();
        Gdiplus::GdiplusShutdown(graphicsToken);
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
        for(int i=0;i<100;++i) longText+=L"一段测试译文。\n";
        translation_panel::setText(longText);
        SetWindowPos(translation_panel::window,nullptr,0,0,360,300,SWP_NOACTIVATE|SWP_NOZORDER);
        SendMessageW(translation_panel::content,WM_VSCROLL,SB_PAGEDOWN,0);
        valid=valid && SendMessageW(translation_panel::content,EM_GETFIRSTVISIBLELINE,0,0)>0;
        auto panel=translation_panel::window;
        auto thumb=translation_panel::scrollThumb(panel);
        valid=valid && thumb.maxLine>0 && thumb.thumb.top>thumb.track.top;
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(thumb.thumb.left+2,thumb.thumb.top+1));
        SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(thumb.thumb.left+2,thumb.track.bottom));
        SendMessageW(panel,WM_LBUTTONUP,0,0);
        auto bottom=translation_panel::scrollThumb(panel);
        valid=valid && bottom.thumb.bottom==bottom.track.bottom;
        SendMessageW(panel,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
        translation_panel::setText(L"短译文");
        valid=valid && translation_panel::scrollThumb(panel).maxLine==0;
        translation_panel::setText(L"译文\n你好");
        auto sectionStyle=[](LONG first,bool heading){
            auto edit=translation_panel::content;
            SendMessageW(edit,EM_SETSEL,first,first+1);
            CHARFORMAT2W style{};
            style.cbSize=sizeof(style);
            SendMessageW(edit,EM_GETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
            return bool(style.dwEffects&CFE_BOLD)==heading &&
                   style.crTextColor==(heading?translation_panel::headingInk:translation_panel::bodyInk);
        };
        valid=valid && sectionStyle(0,true) && sectionStyle(3,false);
        workerText = L"previous session";
        closeFrame();
        valid = valid && workerText.empty() && translation_panel::text.empty() &&
                !GetWindowTextLengthW(translation_panel::content) &&
                !SendMessageW(translation_panel::content, EM_CANUNDO, 0, 0);
        ownerProc(testOwner, translationDone, 0, 0);
        DestroyWindow(testOwner);
        home=CreateDialogParamW(app,MAKEINTRESOURCEW(201),nullptr,homeProc,0);
        if(!home)return 9;
        auto shown=[&](int id){return (GetWindowLongPtrW(GetDlgItem(home,id),GWL_STYLE)&WS_VISIBLE)!=0;};
        valid=valid && shown(210) && !shown(110) && !shown(308);
        SendMessageW(home,WM_COMMAND,213,0);
        valid=valid && !shown(210) && shown(110) && shown(308);
        selectShortcut(home,1,defaults[0]);selectShortcut(home,0,defaults[0]);
        SendMessageW(home,WM_COMMAND,115,0);
        wchar_t status[100]{};
        GetDlgItemTextW(home,309,status,100);
        valid=valid && wcsstr(status,L"不同")!=nullptr;
        SendMessageW(home,WM_COMMAND,114,0);
        // Exercise the Run value format under a private volatile key, never the actual startup key.
        auto tempPath=std::wstring(L"Software\\SCREEN-autostart-test-")+std::to_wstring(GetCurrentProcessId());
        HKEY testKey{};DWORD disposition=0;
        if(RegCreateKeyExW(HKEY_CURRENT_USER,tempPath.c_str(),0,nullptr,REG_OPTION_VOLATILE,
                           KEY_READ|KEY_WRITE,nullptr,&testKey,&disposition)!=ERROR_SUCCESS ||
           disposition!=REG_CREATED_NEW_KEY)return 10;
        toggleStartup(home,tempPath.c_str());
        wchar_t launch[MAX_PATH+32]{},file[MAX_PATH]{};
        DWORD launchSize=sizeof(launch);
        GetModuleFileNameW(nullptr,file,MAX_PATH);
        valid=valid && RegGetValueW(testKey,nullptr,L"SCREEN",RRF_RT_REG_SZ,nullptr,launch,&launchSize)==ERROR_SUCCESS &&
              std::wstring(launch)==std::wstring(1,L'"')+file+L'"'+L" --background";
        toggleStartup(home,tempPath.c_str());valid=valid && !readStartup(tempPath.c_str());
        RegCloseKey(testKey);RegDeleteKeyW(HKEY_CURRENT_USER,tempPath.c_str());
        SendMessageW(home,WM_COMMAND,212,0);
        valid=valid && shown(216) && !shown(115);
        SendMessageW(home,WM_CLOSE,0,0);
        valid=valid && IsWindow(home) && !IsWindowVisible(home);
        DestroyWindow(home);
        return valid ? 0 : 4;
    }
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\SCREEN.Desktop.Home");
    if(instance && GetLastError()==ERROR_ALREADY_EXISTS){
        HWND existing=FindWindowW(L"#32770",L"SCREEN");
        if(existing){
            DWORD pid{};GetWindowThreadProcessId(existing,&pid);AllowSetForegroundWindow(pid);
            if(wcscmp(args,L"--background")!=0)PostMessageW(existing,showHome,0,0);
        }
        CloseHandle(instance);return 0;
    }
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
    wc.lpszClassName = L"ScreenOwner";
    wc.lpfnWndProc = ownerProc;
    RegisterClassW(&wc);
    owner = CreateWindowW(wc.lpszClassName, L"SCREEN", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, app,
                          nullptr);
    wc.lpszClassName = L"ScreenCapture";
    wc.lpfnWndProc = frameProc;
    wc.hCursor = LoadCursor(nullptr, IDC_CROSS);
    RegisterClassW(&wc);
    overlay = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"SCREEN", WS_POPUP, 0, 0, 0, 0,
                              owner, nullptr, app, nullptr);
    wc.lpszClassName = L"ScreenReader";
    wc.lpfnWndProc = readerProc;
    wc.style = CS_DBLCLKS;
    RegisterClassW(&wc);
    reader = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"SCREEN", WS_POPUP, 0, 0, 0, 0,
                             owner, nullptr, app, nullptr);
    if (!owner || !overlay || !reader || !translation_panel::create(app,overlay))
        return 2;
    tray.cbSize = sizeof(tray);
    tray.hWnd = owner;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = trayEvent;
    tray.hIcon = LoadIconW(app,MAKEINTRESOURCEW(100));
    wcscpy_s(tray.szTip, L"SCREEN · 截图");
    if (!Shell_NotifyIconW(NIM_ADD, &tray)) {
        fail(L"无法创建通知区域图标。");
        return 5;
    }
    loadShortcuts();
    home=CreateDialogParamW(app,MAKEINTRESOURCEW(201),nullptr,homeProc,0);
    if(!home){fail(L"无法创建 SCREEN 首页。");return 3;}
    if(wcscmp(args,L"--background")!=0)openPage(false);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if(IsWindowVisible(home) && IsDialogMessageW(home,&msg))continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    closeFrame();
    if (translationWorker.joinable()) translationWorker.join();
    KillTimer(owner, translationTimer);
    cancelEvent.close();
    Shell_NotifyIconW(NIM_DELETE, &tray);
    DestroyWindow(home);
    DestroyWindow(overlay);
    DestroyWindow(owner);
    Gdiplus::GdiplusShutdown(token);
    if(instance)CloseHandle(instance);
    return 0;
}
