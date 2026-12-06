#pragma once

constexpr wchar_t startupKey[] = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
bool startupEnabled;

constexpr UINT_PTR switchTimer = 1;
constexpr ULONGLONG switchDuration = 160;
struct SwitchTransition {
    float from{}, target{};
    ULONGLONG began{};

    float value(ULONGLONG now) const {
        if (!began) return target;
        const float t = std::min(1.0f, float(now - began) / switchDuration);
        return from + (target - from) * t * t * (3 - 2 * t);
    }
};
constexpr int switchIds[] = {308, 311};
SwitchTransition switchTransitions[ARRAYSIZE(switchIds)];

constexpr int pathInset = 10;
constexpr int pathArrowSpace = 23;
constexpr float pathFontSize = 13;

Gdiplus::StringFormat *settingsLineFormat(Gdiplus::StringFormat &format) {
    using namespace Gdiplus;
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetTrimming(StringTrimmingNone);
    return &format;
}

int settingsTextWidth(Gdiplus::Graphics &graphics, const Gdiplus::Font &font, std::wstring_view text) {
    using namespace Gdiplus;
    if (text.empty()) return 0;
    RectF measured;
    StringFormat format;
    graphics.MeasureString(text.data(), int(text.size()), &font, PointF(), settingsLineFormat(format), &measured);
    return int(std::ceil(measured.Width));
}

void paintSettingsText(HDC dc, HWND control, const wchar_t *text, RECT box, COLORREF color) {
    using namespace Gdiplus;
    HFONT nativeFont = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
    Graphics graphics(dc);
    graphics.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    Font font(dc, nativeFont ? nativeFont : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)));
    Color ink;
    ink.SetFromCOLORREF(color);
    SolidBrush brush(ink);
    StringFormat format;
    graphics.DrawString(text, -1, &font, ui_button::bounds(box), settingsLineFormat(format), &brush);
}

void setSwitchLabel(HWND wnd, int id, bool checked) {
    std::wstring text = id == 308 ? app_language::tr(L"Launch at sign-in") : app_language::tr(L"Hide during capture");
    text += checked ? app_language::tr(L", On") : app_language::tr(L", Off");
    HWND control = GetDlgItem(wnd, id);
    auto &transition = switchTransitions[id == 308 ? 0 : 1];
    const float target = checked ? 1.0f : 0.0f;
    if (!IsWindowVisible(control)) {
        transition = {target, target, 0};
    } else if (transition.target != target) {
        const auto now = GetTickCount64();
        transition = {transition.value(now), target, now};
        if (!SetTimer(wnd, switchTimer, USER_TIMER_MINIMUM, nullptr)) transition.began = 0;
    }
    SendMessageW(control, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(control, text.c_str());
    SendMessageW(control, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(control, nullptr, FALSE);
}

void paintSettingsSwitch(const DRAWITEMSTRUCT &item) {
    using namespace Gdiplus;
    ui_button::paintBufferedControl(item, theme::background, [&](Graphics &graphics, RECT bounds) {
        Color navy, white;
        navy.SetFromCOLORREF(theme::primary);
        white.SetFromCOLORREF(theme::background);
        auto track = ui_button::bounds(bounds);
        track.Y += (track.Height - 22) / 2;
        track.Height = 22;
        const float progress = switchTransitions[item.CtlID == 308 ? 0 : 1].value(GetTickCount64());
        const Color trackColor(BYTE(std::lround(50 + 205 * progress)), navy.GetR(), navy.GetG(), navy.GetB());
        const auto blendChannel = [progress](BYTE from, BYTE to) {
            return BYTE(std::lround(from + (to - from) * progress));
        };
        const Color interactionInk(blendChannel(navy.GetR(), white.GetR()), blendChannel(navy.GetG(), white.GetG()),
                                   blendChannel(navy.GetB(), white.GetB()));
        auto interaction = ui_button::nativeState(item);
        interaction.hovered |= (item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
        ui_button::paint(graphics, track, {trackColor, interactionInk}, interaction, [&](Color) {
            SolidBrush thumb(white);
            const float x = track.X + 3 + (track.Width - 22) * progress;
            graphics.FillEllipse(&thumb, x, track.Y + 3, 16.0f, 16.0f);
        });
    });
}

LRESULT CALLBACK shortcutComboProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(wnd, shortcutComboProc, id);
    if (msg == WM_ERASEBKGND || msg == WM_NCPAINT) return 1;
    if ((msg == WM_SETFOCUS || msg == WM_KILLFOCUS) && IsWindowVisible(wnd)) {
        // The combo can paint directly while handling focus, before its next WM_PAINT.
        SendMessageW(wnd, WM_SETREDRAW, FALSE, 0);
        const LRESULT result = DefSubclassProc(wnd, msg, wp, lp);
        SendMessageW(wnd, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(wnd, nullptr, FALSE);
        return result;
    }
    if (msg == CB_SETCURSEL) {
        const LRESULT selected = DefSubclassProc(wnd, msg, wp, lp);
        InvalidateRect(wnd, nullptr, FALSE);
        return selected;
    }
    if (msg != WM_PAINT && msg != WM_PRINTCLIENT) return DefSubclassProc(wnd, msg, wp, lp);
    PAINTSTRUCT ps{};
    HDC target=msg==WM_PAINT?BeginPaint(wnd,&ps):reinterpret_cast<HDC>(wp);
    RECT r{};GetClientRect(wnd,&r);
    HDC buffer = CreateCompatibleDC(target);
    HBITMAP surfaceBitmap = buffer ? CreateCompatibleBitmap(target, r.right, r.bottom) : nullptr;
    auto previous = surfaceBitmap ? SelectObject(buffer, surfaceBitmap) : nullptr;
    HDC dc = previous ? buffer : target;
    const int saved = SaveDC(dc);
    SetDCBrushColor(dc,theme::background);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    {
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Color canvas;
        canvas.SetFromCOLORREF(theme::canvasBackground);
        Gdiplus::SolidBrush surface(canvas);
        floating_card::fillRounded(graphics, surface, 0, 0, float(r.right), float(r.bottom), 6);
    }
    wchar_t label[96]{};GetWindowTextW(wnd,label,ARRAYSIZE(label));
    RECT box=r;box.left+=10;box.right-=23;
    paintSettingsText(dc, wnd, label, box, theme::primary);
    {
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        Gdiplus::Color ink;
        ink.SetFromCOLORREF(theme::primary);
        ui_button::drawChevronDown(graphics, ink, r.right - 15.f, r.bottom / 2.f);
    }
    if (saved) RestoreDC(dc,saved);
    if (previous) {
        BitBlt(target, 0, 0, r.right, r.bottom, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, previous);
    }
    if (surfaceBitmap) DeleteObject(surfaceBitmap);
    if (buffer) DeleteDC(buffer);
    if(msg==WM_PAINT)EndPaint(wnd,&ps);
    return 0;
}

bool readStartup(const wchar_t *keyPath=startupKey) {
    DWORD bytes=0;
    return RegGetValueW(HKEY_CURRENT_USER,keyPath,L"VeilShot",RRF_RT_REG_SZ,nullptr,nullptr,&bytes)==ERROR_SUCCESS && bytes>sizeof(wchar_t);
}

void styleLanguageList(HWND combo) {
    COMBOBOXINFO info{sizeof(info)};
    if (!GetComboBoxInfo(combo, &info) || !info.hwndList) return;
    const LONG_PTR style = GetWindowLongPtrW(info.hwndList, GWL_STYLE);
    const LONG_PTR extended = GetWindowLongPtrW(info.hwndList, GWL_EXSTYLE);
    const LONG_PTR listStyle = style & ~(WS_BORDER | WS_VSCROLL);
    const LONG_PTR listExtended = extended & ~(WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE | WS_EX_DLGMODALFRAME);
    if (style == listStyle && extended == listExtended) return;
    SetWindowLongPtrW(info.hwndList, GWL_STYLE, listStyle);
    SetWindowLongPtrW(info.hwndList, GWL_EXSTYLE, listExtended);
    SetWindowPos(info.hwndList, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void toggleStartup(HWND wnd,const wchar_t *keyPath=startupKey) {
    LONG status;
    if(readStartup(keyPath)) {
        HKEY key{};
        status=RegOpenKeyExW(HKEY_CURRENT_USER,keyPath,0,KEY_SET_VALUE,&key);
        if(status==ERROR_SUCCESS){status=RegDeleteValueW(key,L"VeilShot");RegCloseKey(key);}
    } else {
        wchar_t executable[MAX_PATH]{};
        DWORD length=GetModuleFileNameW(nullptr,executable,ARRAYSIZE(executable));
        std::wstring command=std::wstring(1,L'"')+std::wstring(executable,length)+L'"'+L" --background";
        if(!length || command.size()>=260) status=ERROR_FILENAME_EXCED_RANGE;
        else status=RegSetKeyValueW(HKEY_CURRENT_USER,keyPath,L"VeilShot",REG_SZ,command.c_str(),
                                    DWORD((command.size()+1)*sizeof(wchar_t)));
    }
    startupEnabled=readStartup(keyPath);
    setSwitchLabel(wnd, 308, startupEnabled);
    toast::show(wnd, status == ERROR_SUCCESS ? app_language::tr(L"Startup setting updated.") : app_language::tr(L"Could not update startup. Check the application path and permissions."),
                status == ERROR_SUCCESS ? toast::Kind::Success : toast::Kind::Error);
}

SIZE layoutSettingsControls(HWND wnd, bool shortcutsPane) {
    constexpr int padding = image_editor::settingsCardPadding;
    constexpr int gap = 10, switchWidth = 42;
    constexpr int shortcutRowGap = 8, textAllowance = 14;
    RECT line{0, 0, 0, 10};
    MapDialogRect(wnd, &line);
    const int lineHeight = std::max(16L, line.bottom);
    const int row = lineHeight + 10;
    constexpr int labels[] = {304, 305, 312, 313};
    const int title = shortcutsPane ? 303 : 323;
    HDC dc = GetDC(wnd);
    auto measureGraphics = std::make_unique<Gdiplus::Graphics>(dc);
    measureGraphics->SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    auto measure = [&](HWND control, const wchar_t *text) {
        if (!dc) return int(std::wcslen(text) * lineHeight);
        auto font = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
        Gdiplus::Font renderFont(dc, font ? font : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)));
        return settingsTextWidth(*measureGraphics, renderFont, text);
    };
    auto measureLabel = [&](int id) {
        wchar_t text[96]{};
        HWND control = GetDlgItem(wnd, id);
        GetWindowTextW(control, text, ARRAYSIZE(text));
        return measure(control, text);
    };
    auto measureCombo = [&](int id) {
        HWND control = GetDlgItem(wnd, id);
        const auto count = SendMessageW(control, CB_GETCOUNT, 0, 0);
        int widest = 0;
        for (int i = 0; i < count; ++i) {
            wchar_t text[96]{};
            if (SendMessageW(control, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(text)) != CB_ERR)
                widest = std::max(widest, measure(control, text));
        }
        return widest + 33;
    };
    int labelWidth = 0, modifierWidth = 0, keyWidth = 0;
    int resetWidth = 0, saveWidth = 0, languageWidth = 0, browseWidth = 0;
    if (shortcutsPane) {
        for (int id : labels) labelWidth = std::max(labelWidth, measureLabel(id));
        labelWidth += textAllowance;
        modifierWidth = measureCombo(110) + 8;
        keyWidth = measureCombo(111) + 8;
        resetWidth = ui_button::textButtonWidth(app_language::tr(L"Reset defaults"), Gdiplus::FontStyleRegular);
        saveWidth = ui_button::textButtonWidth(app_language::tr(L"Save"), Gdiplus::FontStyleRegular);
    } else {
        labelWidth = std::max({measureLabel(306), measureLabel(310), measureLabel(327)}) + 14;
        languageWidth = std::max(126, measureCombo(328));
        browseWidth = std::max(64, ui_button::textButtonWidth(app_language::tr(L"Change"), Gdiplus::FontStyleRegular));
    }
    const int contentWidth = shortcutsPane ?
        std::max(labelWidth + modifierWidth + keyWidth + 2 * gap, resetWidth + saveWidth + gap) :
        std::max({measureLabel(327) + languageWidth + gap + textAllowance, labelWidth + gap + switchWidth,
                  measureLabel(324) + textAllowance, 278});
    const int right = padding + std::max(contentWidth, measureLabel(title) + textAllowance);
    int y = padding;
    auto set = [&](int id, int left, int top, int w, int h) {
        SetWindowPos(GetDlgItem(wnd, id), nullptr, left, top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    };
    set(title, padding, y, right - padding, lineHeight + 2);
    y += lineHeight + 14;
    if (shortcutsPane) {
        const int modifierLeft = padding + labelWidth + gap;
        const int keyLeft = right - keyWidth;
        for (int i = 0; i < shortcutCount; ++i) {
            set(shortcutControls[i], modifierLeft, y, keyLeft - gap - modifierLeft, row * 5);
            set(shortcutControls[i] + 1, keyLeft, y, keyWidth, row * 5);
            RECT control{};
            GetWindowRect(GetDlgItem(wnd, shortcutControls[i]), &control);
            const int heightWithText = std::max(lineHeight + 2, int(control.bottom - control.top));
            set(labels[i], padding, y, labelWidth, heightWithText);
            y += heightWithText + shortcutRowGap;
        }
        set(114, right - saveWidth - gap - resetWidth, y, resetWidth, row);
        set(115, right - saveWidth, y, saveWidth, row);
    } else {
        const int switchLeft = right - switchWidth;
        set(327, padding, y, right - padding - languageWidth - gap, row);
        HWND language = GetDlgItem(wnd, 328);
        const int itemHeight = std::max(row, int(SendMessageW(language, CB_GETITEMHEIGHT, 0, 0)));
        const int fieldHeight = std::max(row, int(SendMessageW(language, CB_GETITEMHEIGHT, WPARAM(-1), 0)));
        set(328, right - languageWidth, y, languageWidth, fieldHeight + 2 * itemHeight + 12);
        y += row + 8;
        set(306, padding, y, labelWidth, row);
        set(308, switchLeft, y, switchWidth, row);
        y += row + 8;
        set(310, padding, y, labelWidth, row);
        set(311, switchLeft, y, switchWidth, row);
        y += row + 14;
        set(324, padding, y, right - padding, lineHeight + 2);
        y += lineHeight + 7;
        const int fieldWidth = right - padding - browseWidth - gap;
        set(325, padding, y, fieldWidth, row);
        set(326, right - browseWidth, y, browseWidth, row);
    }
    measureGraphics.reset();
    if (dc) ReleaseDC(wnd, dc);
    return {right + padding, y + row + padding};
}

void refreshSettingsLanguage(HWND wnd, bool shortcutsPane) {
    if (!wnd) return;
    struct Caption { int control; const wchar_t *english; };
    constexpr Caption shortcutCaptions[] = {
        {303, L"Keyboard Shortcuts"}, {304, L"Region capture"}, {305, L"Full-screen capture"},
        {312, L"Extract text"}, {313, L"Scrolling capture"}, {114, L"Reset defaults"}, {115, L"Save"}
    };
    constexpr Caption systemCaptions[] = {
        {323, L"System Settings"}, {306, L"Launch at sign-in"}, {310, L"Hide during capture"},
        {324, L"Default screenshot folder"}, {326, L"Change"}, {327, L"Language"}
    };
    const auto *captions = shortcutsPane ? shortcutCaptions : systemCaptions;
    const size_t count = shortcutsPane ? ARRAYSIZE(shortcutCaptions) : ARRAYSIZE(systemCaptions);
    for (size_t i = 0; i < count; ++i)
        SetDlgItemTextW(wnd, captions[i].control, app_language::tr(captions[i].english));
    if (!shortcutsPane) {
        setSwitchLabel(wnd, 308, startupEnabled);
        setSwitchLabel(wnd, 311, hideWorkbenchOnCapture);
        SetDlgItemTextW(wnd, 325, save_location::folder.c_str());
        SendDlgItemMessageW(wnd, 328, CB_SETCURSEL, WPARAM(app_language::selected()), 0);
    }
    const auto section = shortcutsPane ? image_editor::ShortcutSettings : image_editor::SystemSettings;
    SetScrollPos(wnd, SB_VERT, 0, FALSE);
    const SIZE content = layoutSettingsControls(wnd, shortcutsPane);
    image_editor::state.settingsContentWidth[section] = content.cx;
    image_editor::state.settingsContentHeight[section] = content.cy;
    InvalidateRect(wnd, nullptr, FALSE);
}

void applyInterfaceLanguage(HWND wnd, app_language::Language language, const wchar_t *path = settingsPath) {
    if (language == app_language::selected()) return;
    if (!app_language::save(path, language)) {
        SendDlgItemMessageW(wnd, 328, CB_SETCURSEL, WPARAM(app_language::selected()), 0);
        toast::show(wnd, app_language::tr(L"Could not save the language setting."), toast::Kind::Error);
        return;
    }
    refreshSettingsLanguage(wnd, false);
    refreshSettingsLanguage(image_editor::state.settingsPanels[image_editor::ShortcutSettings], true);
    image_editor::refreshLanguage();
    translation_panel::refreshLanguage();
    for (const auto &entry : capture_cards::docks) capture_cards::arrange(entry.first);
    wcscpy_s(tray.szTip, app_language::tr(L"VeilShot · Screen Capture"));
    if (tray.hWnd) Shell_NotifyIconW(NIM_MODIFY, &tray);
    toast::show(wnd, app_language::tr(L"Language updated."), toast::Kind::Success);
}

constexpr UINT interfaceLanguageChanged = WM_APP + 83;

int CALLBACK browseSaveFolder(HWND dialog, UINT message, LPARAM, LPARAM data) {
    if (message == BFFM_INITIALIZED && data)
        SendMessageW(dialog, BFFM_SETSELECTIONW, TRUE, data);
    return 0;
}

void chooseSaveFolder(HWND wnd) {
    BROWSEINFOW browse{};
    browse.hwndOwner = image_editor::state.window;
    browse.lpszTitle = app_language::tr(L"Choose the default screenshot folder");
    browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    browse.lpfn = browseSaveFolder;
    browse.lParam = reinterpret_cast<LPARAM>(save_location::folder.c_str());
    auto pickedFolder = SHBrowseForFolderW(&browse);
    if (!pickedFolder) return;
    wchar_t path[MAX_PATH]{};
    const bool resolved = SHGetPathFromIDListW(pickedFolder, path) != FALSE;
    CoTaskMemFree(pickedFolder);
    const auto archive = std::wstring(path) + L"\\History";
    if (resolved && save_location::canWriteFolder(archive) && save_location::set(path)) {
        screenshot_history::setArchiveFolder(archive);
        if (!screenshot_history::writer.joinable()) screenshot_history::startWriter(screenshot_history::panel, archive);
        SetDlgItemTextW(wnd, 325, save_location::folder.c_str());
        refreshSettingsLanguage(wnd, false);
        image_editor::layout();
        toast::show(wnd, app_language::tr(L"Default screenshot folder updated."), toast::Kind::Success);
    } else {
        toast::show(wnd, app_language::tr(L"This folder cannot be used. Choose a writable folder."), toast::Kind::Error);
    }
}

INT_PTR CALLBACK settingsPaneProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case interfaceLanguageChanged:
        applyInterfaceLanguage(wnd, static_cast<app_language::Language>(wp));
        return TRUE;
    case WM_TIMER:
        if (wp == switchTimer) {
            const auto now = GetTickCount64();
            bool moving = false;
            for (size_t i = 0; i < ARRAYSIZE(switchIds); ++i) {
                auto &transition = switchTransitions[i];
                if (!transition.began) continue;
                if (now - transition.began >= switchDuration) transition.began = 0;
                moving |= transition.began != 0;
                InvalidateRect(GetDlgItem(wnd, switchIds[i]), nullptr, FALSE);
            }
            if (!moving) KillTimer(wnd, switchTimer);
            return TRUE;
        }
        break;
    case WM_INITDIALOG: {
        const bool shortcutsPane = GetDlgItem(wnd, 110) != nullptr;
        if (shortcutsPane) {
            initShortcuts(wnd);
            for (int mod : shortcutControls)
                for (int id : {mod, mod + 1}) SetWindowSubclass(GetDlgItem(wnd, id), shortcutComboProc, 1, 0);
        } else {
            startupEnabled = readStartup();
            HWND language = GetDlgItem(wnd, 328);
            SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English"));
            SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"简体中文"));
            SetWindowSubclass(language, shortcutComboProc, 1, 0);
            styleLanguageList(language);
        }
        for (int id : {114, 115, 308, 311, 325, 326}) ui_button::trackNativeButton(GetDlgItem(wnd, id));
        LOGFONTW logFont{};
        HFONT font = reinterpret_cast<HFONT>(SendMessageW(wnd, WM_GETFONT, 0, 0));
        if (font && GetObjectW(font, sizeof(logFont), &logFont)) {
            logFont.lfWeight = FW_BOLD;
            HFONT titleFont = CreateFontIndirectW(&logFont);
            SetWindowLongPtrW(wnd, DWLP_USER, reinterpret_cast<LONG_PTR>(titleFont));
            if (titleFont) SendDlgItemMessageW(wnd, shortcutsPane ? 303 : 323, WM_SETFONT,
                                               reinterpret_cast<WPARAM>(titleFont), FALSE);
        }
        refreshSettingsLanguage(wnd, shortcutsPane);
        return TRUE;
    }
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = reinterpret_cast<HDC>(wp);
        SetDCBrushColor(dc, theme::background);
        SetBkColor(dc, theme::background);
        SetTextColor(dc, theme::primary);
        return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
    }
    case WM_SIZE:
    case WM_VSCROLL:
    case WM_MOUSEWHEEL: {
        SCROLLINFO scroll{sizeof(scroll), SIF_ALL};
        GetScrollInfo(wnd, SB_VERT, &scroll);
        const int previous = scroll.nPos;
        if (msg == WM_SIZE) {
            const int section = GetDlgItem(wnd, 110) ? image_editor::ShortcutSettings : image_editor::SystemSettings;
            scroll.nMax = std::max(0, image_editor::state.settingsContentHeight[section] - 1);
            scroll.nPage = HIWORD(lp);
        } else if (msg == WM_MOUSEWHEEL) {
            scroll.nPos -= GET_WHEEL_DELTA_WPARAM(wp) * 30 / WHEEL_DELTA;
        } else {
            switch (LOWORD(wp)) {
            case SB_LINEUP: scroll.nPos -= 18; break;
            case SB_LINEDOWN: scroll.nPos += 18; break;
            case SB_PAGEUP: scroll.nPos -= int(scroll.nPage); break;
            case SB_PAGEDOWN: scroll.nPos += int(scroll.nPage); break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION: scroll.nPos = scroll.nTrackPos; break;
            case SB_TOP: scroll.nPos = 0; break;
            case SB_BOTTOM: scroll.nPos = scroll.nMax; break;
            }
        }
        scroll.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        const int current = SetScrollInfo(wnd, SB_VERT, &scroll, TRUE);
        if (current != previous)
            ScrollWindowEx(wnd, 0, previous - current, nullptr, nullptr, nullptr, nullptr,
                           SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
        return TRUE;
    }
    case WM_MEASUREITEM: {
        auto &item = *reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
        if (item.CtlType != ODT_COMBOBOX) return FALSE;
        RECT row{0, 0, 0, 14};
        MapDialogRect(wnd, &row);
        item.itemHeight = row.bottom;
        return TRUE;
    }
    case WM_DRAWITEM: {
        const auto &item = *reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
        const bool combo = item.CtlType == ODT_COMBOBOX;
        // Native focus and selection changes can request an immediate paint of
        // the closed field. Use the same buffered painter as WM_PAINT.
        if (combo && (item.itemState & ODS_COMBOBOXEDIT)) {
            SendMessageW(item.hwndItem, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(item.hDC), PRF_CLIENT);
            return TRUE;
        }
        const bool active = combo ? (item.itemState & ODS_SELECTED) != 0 :
            item.CtlID == 115 || (item.CtlID == 308 && startupEnabled) ||
                                  (item.CtlID == 311 && hideWorkbenchOnCapture);
        if (!combo && (item.CtlID == 308 || item.CtlID == 311)) {
            paintSettingsSwitch(item);
            return TRUE;
        }
        if (item.CtlID == 325) {
            using namespace Gdiplus;
            ui_button::paintBufferedControl(item, theme::background, [&](Graphics &graphics, RECT bounds) {
                Color canvas, navy;
                canvas.SetFromCOLORREF(theme::canvasBackground);
                navy.SetFromCOLORREF(theme::primary);
                const auto box = ui_button::bounds(bounds);
                auto interaction = ui_button::nativeState(item);
                interaction.hovered |= (item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
                ui_button::paint(graphics, box, {canvas, navy, 6}, interaction, [&](Color ink) {
                    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                    Font font(L"Microsoft YaHei UI", pathFontSize, FontStyleRegular, UnitPixel);
                    StringFormat format;
                    settingsLineFormat(format);
                    format.SetTrimming(StringTrimmingEllipsisPath);
                    SolidBrush text(ink);
                    graphics.DrawString(save_location::folder.c_str(), -1, &font,
                                        {box.X + pathInset, box.Y, box.Width - pathInset - pathArrowSpace, box.Height},
                                        &format, &text);
                    ui_button::drawChevronDown(graphics, ink, box.GetRight() - 14, box.Y + box.Height / 2);
                });
            });
            return TRUE;
        }
        if (combo) {
            image_editor::fill(item.hDC, item.rcItem, active ? theme::primary : theme::background);
            if (item.itemID != UINT(-1)) {
                wchar_t text[96]{};
                SendMessageW(item.hwndItem, CB_GETLBTEXT, item.itemID, reinterpret_cast<LPARAM>(text));
                RECT bounds = item.rcItem;
                bounds.left += 8;
                paintSettingsText(item.hDC, item.hwndItem, text, bounds, active ? theme::background : theme::primary);
            }
        } else if (item.CtlType == ODT_STATIC) {
            image_editor::fill(item.hDC, item.rcItem, theme::background);
            wchar_t text[64]{};
            GetWindowTextW(item.hwndItem, text, ARRAYSIZE(text));
            if (item.CtlID == 303 || item.CtlID == 323) {
                Gdiplus::Graphics graphics(item.hDC);
                graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                Gdiplus::Color navy;
                navy.SetFromCOLORREF(theme::primary);
                image_editor::label(graphics, text, ui_button::bounds(item.rcItem), image_editor::panelTitleFontSize,
                                    navy, Gdiplus::StringAlignmentNear, Gdiplus::FontStyleBold);
            } else {
                paintSettingsText(item.hDC, item.hwndItem, text, item.rcItem, theme::primary);
            }
        } else {
            ui_button::paintBufferedControl(item, theme::background, [&](Gdiplus::Graphics &graphics, RECT bounds) {
                Gdiplus::Color surface, ink;
                surface.SetFromCOLORREF(active ? theme::primary : theme::canvasBackground);
                ink.SetFromCOLORREF(active ? theme::background : theme::primary);
                wchar_t text[64]{};
                GetWindowTextW(item.hwndItem, text, ARRAYSIZE(text));
                auto interaction = ui_button::nativeState(item);
                interaction.hovered |= (item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
                ui_button::paintText(graphics, bounds, {surface, ink}, interaction, text,
                                     Gdiplus::FontStyleRegular);
            });
        }
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case 114:
            for (int mod : shortcutControls) {
                for (int id : {mod, mod + 1}) {
                    HWND field = GetDlgItem(wnd, id);
                    SendMessageW(field, CB_SHOWDROPDOWN, FALSE, 0);
                    SendMessageW(field, WM_SETREDRAW, FALSE, 0);
                }
            }
            for (int i = 0; i < shortcutCount; ++i) selectShortcut(wnd, i, defaults[i]);
            for (int mod : shortcutControls) {
                for (int id : {mod, mod + 1}) {
                    HWND field = GetDlgItem(wnd, id);
                    SendMessageW(field, WM_SETREDRAW, TRUE, 0);
                    InvalidateRect(field, nullptr, FALSE);
                }
            }
            toast::show(wnd, app_language::tr(L"Click Save to apply the default shortcuts."));
            return TRUE;
        case 115: saveShortcuts(wnd); return TRUE;
        case 308: toggleStartup(wnd); return TRUE;
        case 325:
        case 326: chooseSaveFolder(wnd); return TRUE;
        case 328:
            if (HIWORD(wp) == CBN_DROPDOWN) styleLanguageList(GetDlgItem(wnd, 328));
            if (HIWORD(wp) == CBN_SELENDOK) {
                const auto languageIndex = SendDlgItemMessageW(wnd, 328, CB_GETCURSEL, 0, 0);
                if (languageIndex == 0 || languageIndex == 1)
                    PostMessageW(wnd, interfaceLanguageChanged, WPARAM(languageIndex), 0);
            }
            return TRUE;
        case 311: {
            const DWORD hidden = !hideWorkbenchOnCapture;
            if (RegSetKeyValueW(HKEY_CURRENT_USER, settingsPath, L"HideHomeOnCapture", REG_DWORD,
                                &hidden, sizeof(hidden)) == ERROR_SUCCESS) {
                hideWorkbenchOnCapture = hidden != 0;
                setSwitchLabel(wnd, 311, hideWorkbenchOnCapture);
                toast::show(wnd, app_language::tr(L"Capture setting updated."), toast::Kind::Success);
            } else {
                toast::show(wnd, app_language::tr(L"Could not save the capture setting."), toast::Kind::Error);
            }
            return TRUE;
        }
        case IDCANCEL: image_editor::showSettings(-1); return TRUE;
        }
        break;
    case WM_DESTROY:
        if (auto title = reinterpret_cast<HFONT>(GetWindowLongPtrW(wnd, DWLP_USER))) DeleteObject(title);
        return TRUE;
    }
    return FALSE;
}

bool createSettingsPanes(HINSTANCE app) {
    DWORD hidden{}, bytes = sizeof(hidden);
    hideWorkbenchOnCapture = RegGetValueW(HKEY_CURRENT_USER, settingsPath, L"HideHomeOnCapture",
                                           RRF_RT_REG_DWORD, nullptr, &hidden, &bytes) == ERROR_SUCCESS && hidden == 1;
    for (int section : {image_editor::SystemSettings, image_editor::ShortcutSettings}) {
        const int resource = section == image_editor::SystemSettings ? 202 : 201;
        auto &pane = image_editor::state.settingsPanels[section];
        pane = CreateDialogParamW(app, MAKEINTRESOURCEW(resource), image_editor::state.window, settingsPaneProc, 0);
        if (!pane) return false;
    }
    return true;
}
