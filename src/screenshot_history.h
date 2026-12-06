#pragma once

namespace screenshot_history {
constexpr UINT changed = WM_APP + 52;
constexpr int padding = 12, header = 50, cardGap = 12;
constexpr int cardShadowSpread = 8, scrollThumbWidth = 4, scrollbarGap = 4;
constexpr int gutter = cardShadowSpread + scrollbarGap + scrollThumbWidth;
constexpr int cardHeight = 160;
constexpr size_t noItem = size_t(-1);
inline std::wstring directory;
inline std::vector<std::wstring> archiveRoots;
struct ArchiveJob {
    HGLOBAL image{};
    std::wstring folder;
};
inline HWND panel{};
inline std::mutex queueMutex;
inline std::condition_variable pending;
inline std::deque<ArchiveJob> jobs;
inline std::thread writer;
inline bool stopping{};

inline void addArchiveRoot(const std::wstring &path) {
    if (!path.empty() && std::none_of(archiveRoots.begin(), archiveRoots.end(), [&](const auto &root) {
            return _wcsicmp(root.c_str(), path.c_str()) == 0;
        })) archiveRoots.push_back(path);
}

inline void setArchiveFolder(std::wstring path) {
    addArchiveRoot(directory);
    directory = std::move(path);
    addArchiveRoot(directory);
    std::wstring roots;
    for (const auto &root : archiveRoots) {
        roots += root;
        roots += L'\0';
    }
    RegSetKeyValueW(HKEY_CURRENT_USER, settingsPath, L"ScreenshotArchiveFolders", REG_MULTI_SZ,
                    roots.c_str(), DWORD((roots.size() + 1) * sizeof(wchar_t)));
}

inline void startWriter(HWND wnd, std::wstring path) {
    if (!CreateDirectoryW(path.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return;
    directory = std::move(path);
    try {
        writer = std::thread([wnd] {
            unsigned sequence = 0;
            for (;;) {
                ArchiveJob job;
                {
                    std::unique_lock<std::mutex> lock(queueMutex);
                    pending.wait(lock, [] { return stopping || !jobs.empty(); });
                    if (jobs.empty()) return;
                    job = std::move(jobs.front());
                    jobs.pop_front();
                }
                SYSTEMTIME time{};
                GetSystemTime(&time);
                wchar_t name[64]{};
                swprintf_s(name, L"\\%04u%02u%02u-%02u%02u%02u-%03u-%08lX-%08X.png",
                           time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
                           time.wMilliseconds, GetCurrentProcessId(), ++sequence);
                bool saved = false;
                try {
                    saved = savePng(job.image, (job.folder + name).c_str());
                } catch (...) {}
                GlobalFree(job.image);
                PostMessageW(wnd, changed, saved, 0);
            }
        });
    } catch (...) {}
}

inline void start() {
    wchar_t local[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local))) return;
    const auto folder = std::wstring(local) + L"\\VeilShot";
    CreateDirectoryW(folder.c_str(), nullptr);
    const auto fallback = folder + L"\\History";
    addArchiveRoot(fallback);
    addArchiveRoot(std::wstring(local) + L"\\SCREEN\\History");
    addArchiveRoot(std::wstring(local) + L"\\Programs\\SCREEN\\Screenshots\\History");
    const auto previousDefault = save_location::defaultFolder(L"Screenshots");
    if (!previousDefault.empty()) addArchiveRoot(previousDefault + L"\\History");
    const auto installDefault = save_location::defaultFolder();
    if (!installDefault.empty()) addArchiveRoot(installDefault + L"\\History");
    DWORD bytes{};
    if (RegGetValueW(HKEY_CURRENT_USER, settingsPath, L"ScreenshotArchiveFolders", RRF_RT_REG_MULTI_SZ,
                     nullptr, nullptr, &bytes) == ERROR_SUCCESS && bytes && bytes < 128 * 1024) {
        std::vector<wchar_t> roots(bytes / sizeof(wchar_t) + 2);
        if (RegGetValueW(HKEY_CURRENT_USER, settingsPath, L"ScreenshotArchiveFolders", RRF_RT_REG_MULTI_SZ,
                         nullptr, roots.data(), &bytes) == ERROR_SUCCESS) {
            for (const auto *root = roots.data(); *root; root += std::wcslen(root) + 1)
                addArchiveRoot(root);
        }
    }
    const auto archive = save_location::folder + L"\\History";
    const bool writable = save_location::initialDirectory() && save_location::canWriteFolder(archive);
    startWriter(panel, writable ? archive : fallback);
    if (!directory.empty()) setArchiveFolder(directory);
}

inline void record(HGLOBAL dib) {
    if (!writer.joinable()) return;
    const SIZE_T bytes = GlobalSize(dib);
    if (!bytes) return;
    HGLOBAL copy = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!copy) return;
    const auto source = GlobalLock(dib);
    const auto target = GlobalLock(copy);
    if (source && target) memcpy(target, source, bytes);
    if (source) GlobalUnlock(dib);
    if (target) GlobalUnlock(copy);
    if (!source || !target) {
        GlobalFree(copy);
        return;
    }
    try {
        std::lock_guard<std::mutex> lock(queueMutex);
        jobs.push_back({copy, directory});
    } catch (...) {
        GlobalFree(copy);
        return;
    }
    pending.notify_one();
}

inline void stopWriter() {
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        stopping = true;
    }
    pending.notify_one();
    if (writer.joinable()) writer.join();
}

struct Entry {
    std::wstring path, timestamp;
    FILETIME time{};
    std::unique_ptr<Gdiplus::Bitmap> thumbnail, blurred;
};
inline std::vector<Entry> entries;
inline int columns = 2, scrollY{}, wheelDelta{}, scrollGrab = -1, hotLayout{};
inline bool dirty = true;
struct Hit {
    size_t index = noItem;
    int action = -1;
};
inline Hit hot, pressed;
inline POINT pressPoint{};

inline RECT viewport(RECT client) {
    return {padding, header, client.right - padding, std::max<LONG>(header, client.bottom - padding)};
}

inline int rowHeight() {
    return cardHeight + cardGap;
}

inline int scrollLimit(RECT view) {
    const size_t rows = (entries.size() + columns - 1) / columns;
    return std::max(0, int(rows) * rowHeight() - int(view.bottom - view.top));
}

inline RECT cardBounds(RECT view, size_t index) {
    const LONG cardWidth = (view.right - view.left - gutter - (columns - 1) * cardGap) / columns;
    const LONG x = view.left + LONG(index % columns) * (cardWidth + cardGap);
    const LONG y = view.top + LONG(index / columns) * rowHeight() - scrollY;
    return {x, y, x + cardWidth, y + cardHeight};
}

inline RECT layoutButton(RECT client, int count) {
    constexpr int buttonWidth = image_editor::preferredButtonWidth, buttonHeight = image_editor::toolSize;
    constexpr int top = (header - buttonHeight) / 2;
    const LONG right = client.right - padding - image_editor::groupPadding -
                       (2 - count) * (buttonWidth + image_editor::footerSegmentGap);
    return {right - buttonWidth, top, right, top + buttonHeight};
}

inline RECT thumbBounds(RECT view) {
    const int limit = scrollLimit(view), extent = view.bottom - view.top;
    if (!limit || extent < 1) return {};
    const int thumbSize = std::min(extent, std::max(26, MulDiv(extent, extent, extent + limit)));
    const LONG y = view.top + MulDiv(scrollY, extent - thumbSize, limit);
    return {view.right - scrollThumbWidth, y, view.right, y + thumbSize};
}

inline void refresh(HWND wnd) {
    std::vector<Entry> next;
    auto folders = archiveRoots;
    if (!directory.empty() && std::none_of(folders.begin(), folders.end(), [&](const auto &candidate) {
            return _wcsicmp(candidate.c_str(), directory.c_str()) == 0;
        })) folders.push_back(directory);
    for (const auto &folder : folders) {
        WIN32_FIND_DATAW file{};
        // Only entries created by VeilShot are eligible for history deletion.
        HANDLE scan = FindFirstFileW((folder + L"\\????????-??????-???-????????-????????.png").c_str(), &file);
        if (scan == INVALID_HANDLE_VALUE) continue;
        do {
            if (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            FILETIME local{};
            SYSTEMTIME time{};
            FileTimeToLocalFileTime(&file.ftLastWriteTime, &local);
            FileTimeToSystemTime(&local, &time);
            wchar_t timestamp[40]{};
            swprintf_s(timestamp, L"%04u-%02u-%02u  %02u:%02u:%02u", time.wYear, time.wMonth, time.wDay,
                       time.wHour, time.wMinute, time.wSecond);
            next.push_back({folder + L"\\" + file.cFileName, timestamp, file.ftLastWriteTime, {}, {}});
        } while (FindNextFileW(scan, &file));
        FindClose(scan);
    }
    std::sort(next.begin(), next.end(), [](const Entry &a, const Entry &b) {
        const LONG order = CompareFileTime(&a.time, &b.time);
        return order ? order > 0 : a.path > b.path;
    });
    std::unordered_map<std::wstring, Entry *> cached;
    for (auto &entry : entries)
        if (entry.thumbnail) cached.emplace(entry.path, &entry);
    for (auto &entry : next)
        if (auto found = cached.find(entry.path); found != cached.end() &&
            CompareFileTime(&found->second->time, &entry.time) == 0) {
            entry.thumbnail = std::move(found->second->thumbnail);
            entry.blurred = std::move(found->second->blurred);
        }
    entries.swap(next);
    RECT client{};
    GetClientRect(wnd, &client);
    scrollY = std::min(scrollY, scrollLimit(viewport(client)));
    hot = pressed = {};
    dirty = false;
    InvalidateRect(wnd, nullptr, FALSE);
}

inline void preparePreview(Entry &entry, int w, int h, bool hover) {
    using namespace Gdiplus;
    if (!entry.thumbnail || entry.thumbnail->GetWidth() != UINT(w) || entry.thumbnail->GetHeight() != UINT(h)) {
        entry.blurred.reset();
        auto preview = std::make_unique<Bitmap>(w, h, PixelFormat32bppRGB);
        if (!preview || preview->GetLastStatus() != Ok) return;
        {
            Graphics graphics(preview.get());
            Color navy;
            navy.SetFromCOLORREF(theme::primary);
            graphics.Clear(navy);
            Bitmap file(entry.path.c_str());
            if (file.GetLastStatus() == Ok && file.GetWidth() && file.GetHeight()) {
                const auto fit = capture_cards::fittedPreview({LONG(file.GetWidth()), LONG(file.GetHeight())},
                                                              {0, 0, w, h});
                capture_cards::drawScaledImage(graphics, file, {(w - fit.cx) / 2, (h - fit.cy) / 2, fit.cx, fit.cy});
            }
        }
        entry.thumbnail = std::move(preview);
    }
    if (!hover || entry.blurred || !entry.thumbnail) return;
    auto blur = std::make_unique<Bitmap>(w, h, PixelFormat32bppRGB);
    if (!blur || blur->GetLastStatus() != Ok) return;
    std::vector<DWORD> input(size_t(w) * h), temp(input.size());
    const Rect area(0, 0, w, h);
    BitmapData bits{};
    if (entry.thumbnail->LockBits(&area, ImageLockModeRead, PixelFormat32bppRGB, &bits) != Ok) return;
    for (int y = 0; y < h; ++y)
        memcpy(input.data() + size_t(y) * w, static_cast<const BYTE *>(bits.Scan0) + ptrdiff_t(y) * bits.Stride,
               size_t(w) * sizeof(DWORD));
    entry.thumbnail->UnlockBits(&bits);
    capture_cards::gaussianPass(input.data(), temp.data(), w, h, true);
    capture_cards::gaussianPass(temp.data(), input.data(), w, h, false);
    if (blur->LockBits(&area, ImageLockModeWrite, PixelFormat32bppRGB, &bits) != Ok) return;
    for (int y = 0; y < h; ++y)
        memcpy(static_cast<BYTE *>(bits.Scan0) + ptrdiff_t(y) * bits.Stride, input.data() + size_t(y) * w,
               size_t(w) * sizeof(DWORD));
    blur->UnlockBits(&bits);
    entry.blurred = std::move(blur);
}

inline void paintTimestamp(Gdiplus::Graphics &graphics, Gdiplus::RectF box,
                           const std::wstring &timestamp, Gdiplus::Color navy) {
    using namespace Gdiplus;
    Color white;
    white.SetFromCOLORREF(theme::background);
    auto paintLabel = [&](Graphics &target, RectF label) {
        target.SetSmoothingMode(SmoothingModeHighQuality);
        target.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        SolidBrush pill(Color(210, navy.GetR(), navy.GetG(), navy.GetB()));
        ui_button::fillCapsule(target, pill, label.X, label.Y, label.Width, label.Height);
        image_editor::label(target, timestamp.c_str(), label, 11, white, StringAlignmentCenter);
    };

    constexpr int sampling = 3;
    const int w = int(box.Width) * sampling, h = int(box.Height) * sampling;
    Bitmap surface(w, h, PixelFormat32bppPARGB);
    const auto saved = graphics.Save();
    if (surface.GetLastStatus() == Ok) {
        {
            Graphics detail(&surface);
            detail.Clear(Color(0, 0, 0, 0));
            detail.SetPixelOffsetMode(PixelOffsetModeHalf);
            detail.ScaleTransform(sampling, sampling);
            paintLabel(detail, {0, 0, box.Width, box.Height});
        }
        graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        ImageAttributes edge;
        edge.SetWrapMode(WrapModeTileFlipXY);
        graphics.DrawImage(&surface, box, 0, 0, float(w), float(h), UnitPixel, &edge);
    } else {
        paintLabel(graphics, box);
    }
    graphics.Restore(saved);
}

inline void paintCard(Gdiplus::Graphics &graphics, RECT rect, size_t index, Gdiplus::Color navy) {
    using namespace Gdiplus;
    const int w = rect.right - rect.left, h = rect.bottom - rect.top;
    if (w < 80) return;
    const bool hovered = hot.index == index;
    auto &entry = entries[index];
    preparePreview(entry, w, h, hovered);
    if (!entry.thumbnail) return;
    constexpr float radius = capture_cards::cardRadius;
    const auto box = ui_button::bounds(rect);
    for (int spread = cardShadowSpread; spread > 0; spread -= 2) {
        SolidBrush shade(Color(BYTE(7 - spread / 2), navy.GetR(), navy.GetG(), navy.GetB()));
        floating_card::fillRounded(graphics, shade, box.X - spread, box.Y - spread + 2,
                                   box.Width + 2 * spread, box.Height + 2 * spread, radius + spread);
    }
    TextureBrush picture(hovered && entry.blurred ? entry.blurred.get() : entry.thumbnail.get(), WrapModeClamp);
    picture.TranslateTransform(box.X, box.Y);
    floating_card::fillRounded(graphics, picture, box.X, box.Y, box.Width, box.Height, radius);
    if (hovered) {
        const auto saved = graphics.Save();
        constexpr float d = radius * 2;
        GraphicsPath outline;
        outline.AddArc(box.X, box.Y, d, d, 180, 90);
        outline.AddArc(box.GetRight() - d, box.Y, d, d, 270, 90);
        outline.AddArc(box.GetRight() - d, box.GetBottom() - d, d, d, 0, 90);
        outline.AddArc(box.X, box.GetBottom() - d, d, d, 90, 90);
        outline.CloseFigure();
        graphics.SetClip(&outline, CombineModeIntersect);
        capture_cards::Card controls;
        controls.hotButton = hot.action;
        controls.pressedButton = pressed.index == index ? pressed.action : -1;
        capture_cards::paintButtons(controls, graphics, {0, 0, w, h}, {}, 1.0f, {rect.left, rect.top},
                                    capture_cards::RemovalIcon::Delete);
        graphics.Restore(saved);
    } else {
        constexpr float timestampWidth = 144, timestampHeight = 22;
        const RectF timeBox(box.X + 8, box.Y + 8, std::min(timestampWidth, box.Width - 16), timestampHeight);
        paintTimestamp(graphics, timeBox, entry.timestamp, navy);
    }
}

inline void paint(HDC dc, RECT client) {
    using namespace Gdiplus;
    image_editor::fill(dc, client, theme::background);
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeHighQuality);
    graphics.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    Color navy, white;
    navy.SetFromCOLORREF(theme::primary);
    white.SetFromCOLORREF(theme::background);
    image_editor::label(graphics, app_language::tr(L"Capture History"), {padding, 9, 130, 30}, image_editor::panelTitleFontSize, navy,
                        StringAlignmentNear, FontStyleBold);
    const RECT single = layoutButton(client, 1), doubleColumn = layoutButton(client, 2);
    RECT group{single.left, single.top, doubleColumn.right, single.bottom};
    InflateRect(&group, image_editor::groupPadding, image_editor::groupVerticalPadding);
    const auto rail = ui_button::bounds(group);
    Color canvas;
    canvas.SetFromCOLORREF(theme::canvasBackground);
    SolidBrush railSurface(canvas);
    ui_button::fillCapsule(graphics, railSurface, rail.X, rail.Y, rail.Width, rail.Height);
    Pen divider(Color(35, navy.GetR(), navy.GetG(), navy.GetB()));
    const float dividerX = (single.right + doubleColumn.left) / 2.f;
    graphics.DrawLine(&divider, dividerX, float(single.top + 8), dividerX, float(single.bottom - 8));
    for (int count : {1, 2}) {
        const auto bounds = ui_button::bounds(layoutButton(client, count));
        const bool active = columns == count;
        ui_button::paint(graphics, bounds, {active ? navy : Color(0, 0, 0, 0), active ? white : navy},
                         {count == hotLayout}, [&](Color ink) {
            constexpr float halfWidth = 9 * ui_button::iconScale, halfHeight = 7 * ui_button::iconScale;
            ui_button::IconPen pen(ink, ui_button::iconStrokeWidth * ui_button::iconScale);
            const float x = bounds.X + bounds.Width / 2, y = bounds.Y + bounds.Height / 2;
            ui_button::drawRoundedIconRect(graphics, pen,
                                           {x - halfWidth, y - halfHeight, 2 * halfWidth, 2 * halfHeight}, 2);
            graphics.DrawLine(&pen, x - halfWidth, y, x + halfWidth, y);
            if (count == 2) graphics.DrawLine(&pen, x, y - halfHeight, x, y + halfHeight);
        });
    }
    const RECT view = viewport(client);
    if (entries.empty()) {
        image_editor::label(graphics, app_language::tr(L"No screenshots yet"), ui_button::bounds(view), 14, navy, StringAlignmentCenter);
        return;
    }
    const auto saved = graphics.Save();
    RECT cardArea = view;
    cardArea.right -= scrollThumbWidth + scrollbarGap;
    graphics.SetClip(ui_button::bounds(cardArea), CombineModeIntersect);
    const size_t first = size_t(scrollY / rowHeight()) * columns;
    const size_t end = std::min(entries.size(), first + size_t((view.bottom - view.top) / rowHeight() + 2) * columns);
    for (size_t i = first; i < end; ++i) paintCard(graphics, cardBounds(view, i), i, navy);
    graphics.Restore(saved);
    const RectF scrollbarArea(float(cardArea.right), float(view.top),
                              float(view.right - cardArea.right), float(view.bottom - view.top));
    SolidBrush gutterSurface(white);
    graphics.FillRectangle(&gutterSurface, scrollbarArea);
    const RECT thumb = thumbBounds(view);
    if (!IsRectEmpty(&thumb)) {
        const auto scrollbarState = graphics.Save();
        graphics.SetClip(Rect(int(thumb.left), int(thumb.top), int(thumb.right - thumb.left),
                              int(thumb.bottom - thumb.top)), CombineModeIntersect);
        const auto box = ui_button::bounds(thumb);
        SolidBrush fill(Color(51, navy.GetR(), navy.GetG(), navy.GetB()));
        ui_button::fillCapsule(graphics, fill, box.X, box.Y, box.Width, box.Height);
        graphics.Restore(scrollbarState);
    }
}

inline Hit hit(RECT view, POINT cursor) {
    if (!PtInRect(&view, cursor)) return {};
    const size_t first = size_t((cursor.y - view.top + scrollY) / rowHeight()) * columns;
    for (size_t index = first; index < std::min(entries.size(), first + columns); ++index) {
        const RECT box = cardBounds(view, index);
        if (!PtInRect(&box, cursor)) continue;
        const capture_cards::Card controls;
        return {index, capture_cards::hitButton(controls, {0, 0, box.right - box.left, box.bottom - box.top},
                                               {cursor.x - box.left, cursor.y - box.top})};
    }
    return {};
}

inline void scrollTo(HWND wnd, RECT view, int next) {
    next = std::clamp(next, 0, scrollLimit(view));
    if (next == scrollY) return;
    hot = {};
    scrollY = next;
    const size_t first = size_t(scrollY / rowHeight()) * columns;
    const size_t end = first + size_t((view.bottom - view.top) / rowHeight() + 5) * columns;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (i + 2 * columns >= first && i < end) continue;
        entries[i].thumbnail.reset();
        entries[i].blurred.reset();
    }
    // Retire the entire previous thumb, including antialiased edge pixels.
    InvalidateRect(wnd, nullptr, FALSE);
}

inline void openInWorkbench(const std::wstring &path) {
    if (!image_editor::allowReplace()) return;
    Gdiplus::Bitmap file(path.c_str());
    auto picture = image_editor::rasterize(file);
    if (!picture) {
        toast::show(panel, app_language::tr(L"Could not open this screenshot."), toast::Kind::Error);
        return;
    }
    workbenchNewImage();
    image_editor::replace(std::move(picture));
    image_editor::showSettings(-1);
}

inline void action(size_t index, int button) {
    if (index >= entries.size()) return;
    const auto path = entries[index].path;
    HWND workbench = image_editor::state.window;
    switch (button) {
    case capture_cards::Edit: openInWorkbench(path); return;
    case capture_cards::Close:
        if (DeleteFileW(path.c_str())) {
            refresh(panel);
            toast::show(workbench, app_language::tr(L"Screenshot removed from history."), toast::Kind::Success);
        } else toast::show(workbench, app_language::tr(L"Could not delete this screenshot."), toast::Kind::Error);
        return;
    case capture_cards::Save: {
        wchar_t target[MAX_PATH] = L"VeilShot.png";
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = workbench;
        dialog.lpstrFilter = (app_language::isChinese() ? L"PNG 图像\0*.png\0" : L"PNG image\0*.png\0");
        dialog.lpstrFile = target;
        dialog.lpstrInitialDir = save_location::initialDirectory();
        dialog.nMaxFile = ARRAYSIZE(target);
        dialog.lpstrDefExt = L"png";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetSaveFileNameW(&dialog)) {
            const bool saved = CopyFileW(path.c_str(), target, FALSE) != FALSE;
            toast::show(workbench, saved ? app_language::tr(L"Screenshot saved.") : app_language::tr(L"Could not save the screenshot."),
                        saved ? toast::Kind::Success : toast::Kind::Error);
        }
        return;
    }
    case capture_cards::Pin:
    case capture_cards::Copy: {
        Gdiplus::Bitmap file(path.c_str());
        HGLOBAL dib = file.GetLastStatus() == Gdiplus::Ok ? image_editor::bitmapToDib(file) : nullptr;
        if (dib && button == capture_cards::Pin) {
            const SIZE size{LONG(file.GetWidth()), LONG(file.GetHeight())};
            if (capture_cards::show(owner, dib, size, MonitorFromWindow(workbench, MONITOR_DEFAULTTONEAREST))) {
                capture_cards::pin(*capture_cards::cards.back());
                return;
            }
        } else if (dib) {
            capture_cards::Card source;
            source.window = workbench;
            source.image = dib;
            const bool copied = capture_cards::copy(source);
            toast::show(workbench, copied ? app_language::tr(L"Screenshot copied.") : L"Could not copy the screenshot.",
                        copied ? toast::Kind::Success : toast::Kind::Error);
            return;
        }
        toast::show(workbench, app_language::tr(L"Could not read this screenshot."), toast::Kind::Error);
        return;
    }
    }
}

inline void drag(size_t index) {
    if (index >= entries.size()) return;
    IDataObject *data{};
    if (FAILED(capture_cards::fileDropData(entries[index].path.c_str(), &data))) return;
    if (auto source = new (std::nothrow) capture_cards::ImageDropSource) {
        DWORD effect{};
        DoDragDrop(data, source, DROPEFFECT_COPY, &effect);
        source->Release();
    }
    data->Release();
}

inline LRESULT CALLBACK procedure(HWND wnd, UINT msg, WPARAM key, LPARAM value) {
    RECT client{};
    GetClientRect(wnd, &client);
    const RECT view = viewport(client);
    POINT cursor{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
    switch (msg) {
    case WM_SHOWWINDOW:
        if (key && dirty) refresh(wnd);
        return 0;
    case changed:
        if (!key) toast::show(wnd, app_language::tr(L"Could not save the screenshot to history."), toast::Kind::Error);
        else {
            dirty = true;
            if (IsWindowVisible(wnd)) refresh(wnd);
        }
        return 0;
    case WM_SIZE:
        scrollY = std::min(scrollY, scrollLimit(view));
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(wnd, &ps);
        HDC buffer = CreateCompatibleDC(dc);
        HBITMAP image = buffer ? CreateCompatibleBitmap(dc, client.right, client.bottom) : nullptr;
        auto previous = image ? SelectObject(buffer, image) : nullptr;
        paint(previous ? buffer : dc, client);
        if (previous) {
            const RECT r = ps.rcPaint;
            BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, buffer, r.left, r.top, SRCCOPY);
            SelectObject(buffer, previous);
        }
        if (image) DeleteObject(image);
        if (buffer) DeleteDC(buffer);
        EndPaint(wnd, &ps);
        return 0;
    }
    case WM_MOUSEWHEEL:
        wheelDelta += GET_WHEEL_DELTA_WPARAM(key);
        if (const int step = wheelDelta / WHEEL_DELTA) {
            wheelDelta %= WHEEL_DELTA;
            scrollTo(wnd, view, scrollY - step * 72);
        }
        return 0;
    case WM_KEYDOWN:
        if (key == VK_ESCAPE) image_editor::showSettings(-1);
        else if (key == VK_UP || key == VK_DOWN) scrollTo(wnd, view, scrollY + (key == VK_UP ? -48 : 48));
        else if (key == VK_PRIOR || key == VK_NEXT)
            scrollTo(wnd, view, scrollY + (key == VK_PRIOR ? -1 : 1) * (view.bottom - view.top));
        else if (key == VK_HOME || key == VK_END)
            scrollTo(wnd, view, key == VK_HOME ? 0 : scrollLimit(view));
        return 0;
    case WM_MOUSEMOVE: {
        if (scrollGrab >= 0) {
            const auto thumb = thumbBounds(view);
            const int travel = (view.bottom - view.top) - (thumb.bottom - thumb.top);
            if (travel > 0) scrollTo(wnd, view, MulDiv(cursor.y - view.top - scrollGrab, scrollLimit(view), travel));
            return 0;
        }
        if (pressed.index != noItem && pressed.action < 0 && (key & MK_LBUTTON) &&
            (std::abs(cursor.x - pressPoint.x) >= GetSystemMetrics(SM_CXDRAG) ||
             std::abs(cursor.y - pressPoint.y) >= GetSystemMetrics(SM_CYDRAG))) {
            const size_t index = pressed.index;
            ReleaseCapture();
            drag(index);
            return 0;
        }
        const auto next = hit(view, cursor);
        int nextLayout = 0;
        for (int count : {1, 2}) {
            const auto button = layoutButton(client, count);
            if (PtInRect(&button, cursor)) nextLayout = count;
        }
        if (next.index != hot.index || next.action != hot.action || nextLayout != hotLayout) {
            if (hot.index < entries.size() && hot.index != next.index) entries[hot.index].blurred.reset();
            hot = next;
            hotLayout = nextLayout;
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, wnd};
            TrackMouseEvent(&tracking);
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hot.index < entries.size()) entries[hot.index].blurred.reset();
        hot = {};
        hotLayout = 0;
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(wnd);
        for (int count : {1, 2}) {
            const RECT button = layoutButton(client, count);
            if (!PtInRect(&button, cursor) || count == columns) continue;
            const size_t first = size_t(scrollY / rowHeight()) * columns;
            columns = count;
            scrollY = std::min(int(first / columns) * rowHeight(), scrollLimit(view));
            hot = pressed = {};
            InvalidateRect(wnd, nullptr, FALSE);
            return 0;
        }
        const auto thumb = thumbBounds(view);
        if (PtInRect(&thumb, cursor)) {
            scrollGrab = cursor.y - thumb.top;
            SetCapture(wnd);
            return 0;
        }
        hot = pressed = hit(view, cursor);
        if (pressed.index != noItem) {
            pressPoint = cursor;
            SetCapture(wnd);
            InvalidateRect(wnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        pressed = {};
        scrollGrab = -1;
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        const auto clicked = pressed, released = hit(view, cursor);
        if (GetCapture() == wnd) ReleaseCapture();
        if (clicked.index == released.index && clicked.action == released.action &&
            capture_cards::enabledButton(clicked.action))
            action(clicked.index, clicked.action);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        const auto clicked = hit(view, cursor);
        if (clicked.index != noItem && clicked.action < 0) action(clicked.index, capture_cards::Edit);
        return 0;
    }
    }
    return DefWindowProcW(wnd, msg, key, value);
}

inline bool create(HINSTANCE app) {
    constexpr wchar_t windowClass[] = L"VeilShotScreenshotHistory";
    WNDCLASSW wc{};
    wc.hInstance = app;
    wc.style = CS_DBLCLKS;
    wc.lpszClassName = windowClass;
    wc.lpfnWndProc = procedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc)) return false;
    panel = CreateWindowW(windowClass, app_language::tr(L"Capture History"), WS_CHILD, 0, 0, 0, 0,
                          image_editor::state.window, nullptr, app, nullptr);
    image_editor::state.settingsPanels[image_editor::ScreenshotHistory] = panel;
    image_editor::state.settingsContentWidth[image_editor::ScreenshotHistory] = 400;
    image_editor::state.settingsContentHeight[image_editor::ScreenshotHistory] = INT_MAX;
    return panel != nullptr;
}
}
