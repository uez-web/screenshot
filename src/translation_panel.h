#pragma once
#include "ui_button.h"
#include <richedit.h>

namespace translation_panel {
constexpr UINT dismiss = WM_APP + 13;
constexpr UINT changeDirection = WM_APP + 12;
constexpr BYTE panelChannel(unsigned shift) {
    const unsigned canvas = (theme::canvasBackground >> shift) & 255;
    const unsigned navy = (theme::primary >> shift) & 255;
    return BYTE((96 * canvas + 4 * navy + 50) / 100);
}
constexpr COLORREF background = RGB(panelChannel(0), panelChannel(8), panelChannel(16));
constexpr int panelRadius = 10;
constexpr COLORREF bodyInk = theme::primary;
constexpr LONG minimumHeight = 300;
HWND window, content, direction, closeButton, copyButton;
HFONT font;
HBRUSH brush;
bool english = true;
bool extracting = false;
inline void refreshLanguage() {
    if (window) SetWindowTextW(window, extracting ? app_language::tr(L"VeilShot · Extract text") :
                                                  app_language::tr(L"VeilShot · Offline Translation"));
    if (direction) SetWindowTextW(direction, app_language::tr(L"Switch translation direction"));
    if (closeButton) SetWindowTextW(closeButton, app_language::tr(L"Close panel"));
    if (copyButton) SetWindowTextW(copyButton, app_language::tr(L"Copy text"));
}
void setMode(bool extract) {
    if (extracting == extract) return;
    extracting = extract;
    SetWindowTextW(window, extract ? app_language::tr(L"VeilShot · Extract text") : app_language::tr(L"VeilShot · Offline Translation"));
    ShowWindow(direction, extract ? SW_HIDE : SW_SHOWNA);
    InvalidateRect(window, nullptr, FALSE);
}
std::wstring text;
int measuredWidth, measuredHeight;
constexpr int panelPadding = 12;
constexpr int panelHeaderHeight = 45;
constexpr int bodyFontSize = 16;
constexpr int gutterWidth = 14;

inline bool copyText(HWND owner, const std::wstring &value) {
    // CF_UNICODETEXT uses CRLF between lines.
    std::wstring normalized;
    for (size_t i = 0; i < value.size(); ++i) {
        wchar_t ch = value[i];
        if (ch == L'\n' && (i == 0 || value[i - 1] != L'\r')) normalized += L'\r';
        normalized += ch;
        if (ch == L'\r' && (i + 1 == value.size() || value[i + 1] != L'\n')) normalized += L'\n';
    }
    size_t bytes = (normalized.size() + 1) * sizeof(wchar_t);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
    auto dest = data ? GlobalLock(data) : nullptr;
    if (!dest) {
        if (data) GlobalFree(data);
        return false;
    }
    memcpy(dest, normalized.c_str(), bytes);
    GlobalUnlock(data);
    bool copied = false;
    if (OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data);
        CloseClipboard();
    }
    if (!copied) GlobalFree(data);
    return copied;
}

constexpr int copyButtonId = 3;
constexpr int headerButtonSize = 32;

inline HWND createCopyButton(HWND parent, HINSTANCE app) {
    HWND button = CreateWindowW(L"BUTTON", app_language::tr(L"Copy text"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_DISABLED | BS_OWNERDRAW,
                                0, 0, 0, 0, parent, reinterpret_cast<HMENU>(INT_PTR(copyButtonId)), app, nullptr);
    ui_button::trackNativeButton(button);
    return button;
}

inline void copyBody(HWND body) {
    const int length = GetWindowTextLengthW(body);
    if (!length) return;
    std::wstring value(size_t(length) + 1, L'\0');
    value.resize(GetWindowTextW(body, value.data(), length + 1));
    if (value.empty()) return;
    HWND root = GetAncestor(body, GA_ROOT);
    const bool copied = copyText(root, value);
    toast::show(root, copied ? app_language::tr(L"Text copied.") : app_language::tr(L"Could not copy text. Try again."),
                copied ? toast::Kind::Success : toast::Kind::Error);
}

inline void drawCopyButton(const DRAWITEMSTRUCT &item) {
    using namespace Gdiplus;
    ui_button::paintBufferedControl(item, background, [&](Graphics &graphics, RECT area) {
        Color ink;
        ink.SetFromCOLORREF(bodyInk);
        const auto bounds = ui_button::bounds(area);
        auto interaction = ui_button::nativeState(item);
        interaction.hovered |= (item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
        ui_button::paint(graphics, bounds, {Color(0, 0, 0, 0), ink}, interaction, [&](Color color) {
            ui_button::IconPen pen(color);
            graphics.TranslateTransform(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2);
            graphics.ScaleTransform(ui_button::iconScale, ui_button::iconScale);
            constexpr float x = 0, y = 0;
            GraphicsPath back;
            back.AddLine(x - 8, y + 3, x - 8, y - 6);
            constexpr float cornerDiameter = 4;
            back.AddArc(x - 8, y - 8, cornerDiameter, cornerDiameter, 180, 90);
            back.AddLine(x - 6, y - 8, x + 3, y - 8);
            graphics.DrawPath(&pen, &back);
            ui_button::drawRoundedIconRect(graphics, pen, {x - 4, y - 4, 12, 12}, cornerDiameter / 2);
        });
    });
}

inline void removeTranslationHeading(std::wstring &result) {
    constexpr size_t length = ARRAYSIZE(translation::resultHeading) - 1;
    if (result.compare(0, length, translation::resultHeading) == 0) result.erase(0, length);
}

inline HFONT createBodyFont(){
    return CreateFontW(-bodyFontSize,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
}

inline HWND createBody(HWND parent,HINSTANCE app,HFONT bodyFont,
                       COLORREF textColor=bodyInk,COLORREF backgroundColor=background){
    static HMODULE richEdit=LoadLibraryW(L"Msftedit.dll");
    if(!richEdit || !bodyFont)return nullptr;
    HWND edit=CreateWindowW(MSFTEDIT_CLASS,L"",WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY,
                            0,0,0,0,parent,nullptr,app,nullptr);
    if(!edit)return nullptr;
    SendMessageW(edit,WM_SETFONT,reinterpret_cast<WPARAM>(bodyFont),FALSE);
    SendMessageW(edit,EM_SETBKGNDCOLOR,0,backgroundColor);
    SendMessageW(edit,EM_SETTARGETDEVICE,0,0);
    CHARFORMAT2W style{};
    style.cbSize=sizeof(style);
    style.dwMask=CFM_COLOR;
    style.crTextColor=textColor;
    SendMessageW(edit,EM_SETCHARFORMAT,SCF_DEFAULT,reinterpret_cast<LPARAM>(&style));
    return edit;
}

inline RECT bodyBounds(RECT panel){
    return {panel.left+panelPadding,panel.top+panelHeaderHeight,
            panel.right-panelPadding-gutterWidth,panel.bottom-panelPadding};
}

struct ScrollThumb { RECT track, thumb; int maxLine; };

struct TextScroll {
    HWND body{};
    int lineHeight{1}, grabOffset{-1}, wheelRemainder{};
    const RECT *wheelRegion{};

    RECT gutter() const {
        RECT r{};
        if(!body)return r;
        GetWindowRect(body,&r);
        MapWindowPoints(nullptr,GetParent(body),reinterpret_cast<POINT*>(&r),2);
        return {r.right,r.top,r.right+gutterWidth,r.bottom};
    }

    ScrollThumb thumb() const {
        RECT track=gutter(),format{};
        if(!body)return {track,{},0};
        SendMessageW(body,EM_GETRECT,0,reinterpret_cast<LPARAM>(&format));
        const int lines=int(SendMessageW(body,EM_GETLINECOUNT,0,0));
        const int visible=std::max(1,int(format.bottom-format.top)/lineHeight);
        const int maxLine=std::max(0,lines-visible),height=int(track.bottom-track.top);
        if(!maxLine || height<=1)return {track,{},0};
        const int length=std::clamp(MulDiv(height,visible,lines),std::min(22,height-1),height-1);
        const int first=std::clamp(int(SendMessageW(body,EM_GETFIRSTVISIBLELINE,0,0)),0,maxLine);
        const LONG top=track.top+MulDiv(first,height-length,maxLine);
        return {track,{track.left+5,top,track.left+11,top+length},maxLine};
    }

    void paint(Gdiplus::Graphics &graphics) const {
        const auto scroll=thumb();
        if(!scroll.maxLine)return;
        const auto saved=graphics.Save();
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Color color;
        color.SetFromCOLORREF(bodyInk);
        Gdiplus::SolidBrush ink(Gdiplus::Color(51, color.GetR(), color.GetG(), color.GetB()));
        Gdiplus::GraphicsPath pill;
        const auto r=scroll.thumb;
        const float diameter=float(r.right-r.left);
        const float capHeight=std::min(diameter,float(r.bottom-r.top));
        pill.AddArc(float(r.left),float(r.top),diameter,capHeight,180,180);
        pill.AddArc(float(r.left),float(r.bottom)-capHeight,diameter,capHeight,0,180);
        pill.CloseFigure();
        graphics.FillPath(&ink,&pill);
        graphics.Restore(saved);
    }

    bool press(HWND parent,POINT p){
        const auto scroll=thumb();
        if(!scroll.maxLine || !PtInRect(&scroll.track,p))return false;
        if(p.y>=scroll.thumb.top && p.y<scroll.thumb.bottom){
            grabOffset=p.y-scroll.thumb.top;
            SetCapture(parent);
        }else{
            SendMessageW(body,WM_VSCROLL,p.y<scroll.thumb.top?SB_PAGEUP:SB_PAGEDOWN,0);
        }
        return true;
    }

    bool drag(int y) const {
        if(grabOffset<0)return false;
        const auto scroll=thumb();
        const int travel=(scroll.track.bottom-scroll.track.top)-(scroll.thumb.bottom-scroll.thumb.top);
        if(scroll.maxLine && travel>0){
            const int first=int(SendMessageW(body,EM_GETFIRSTVISIBLELINE,0,0));
            const int line=MulDiv(std::clamp(y-grabOffset-int(scroll.track.top),0,travel),scroll.maxLine,travel);
            SendMessageW(body,EM_LINESCROLL,0,line-first);
        }
        return true;
    }

    bool attach(HWND edit,HFONT bodyFont,const RECT *region=nullptr){
        body=edit;
        wheelRegion=region;
        HDC dc=GetDC(body);
        TEXTMETRICW metrics{};
        if(dc){
            auto previous=SelectObject(dc,bodyFont);
            GetTextMetricsW(dc,&metrics);
            SelectObject(dc,previous);
            ReleaseDC(body,dc);
        }
        lineHeight=std::max(1,int(metrics.tmHeight));
        return SetWindowSubclass(body,editProc,1,reinterpret_cast<DWORD_PTR>(this))!=FALSE;
    }

    static LRESULT CALLBACK editProc(HWND edit,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
        auto &self=*reinterpret_cast<TextScroll*>(data);
        if(msg==WM_NCDESTROY){
            self.body=nullptr;
            self.grabOffset=-1;
            RemoveWindowSubclass(edit,editProc,id);
            return DefSubclassProc(edit,msg,wp,lp);
        }
        if(msg==WM_MOUSEWHEEL){
            if(self.wheelRegion){
                POINT cursor{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                ScreenToClient(GetParent(edit),&cursor);
                if(!PtInRect(self.wheelRegion,cursor))return SendMessageW(GetParent(edit),msg,wp,lp);
            }
            UINT lines=3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
            self.wheelRemainder+=GET_WHEEL_DELTA_WPARAM(wp);
            const int steps=self.wheelRemainder/WHEEL_DELTA;
            self.wheelRemainder%=WHEEL_DELTA;
            if(lines==WHEEL_PAGESCROLL){
                for(int i=0;i<abs(steps);++i)SendMessageW(edit,WM_VSCROLL,steps>0?SB_PAGEUP:SB_PAGEDOWN,0);
            }else if(steps)SendMessageW(edit,EM_LINESCROLL,0,-steps*int(lines));
            return 0;
        }
        if(msg==WM_SETTEXT)self.wheelRemainder=0;
        auto result=DefSubclassProc(edit,msg,wp,lp);
        switch(msg){
        case WM_KEYDOWN:case WM_CHAR:case WM_VSCROLL:case EM_LINESCROLL:case EM_SCROLLCARET:
        case WM_MOUSEMOVE:case WM_TIMER:case WM_SETTEXT:case WM_SIZE:{
            RECT r=self.gutter();
            InvalidateRect(GetParent(edit),&r,FALSE);
            break;
        }}
        return result;
    }
};

TextScroll scrollbar;

// All arguments are in screen coordinates, including negative virtual desktop coordinates.
RECT place(RECT work, RECT selected, RECT tools, bool full, LONG w, LONG h) {
    auto clampToWork = [&](LONG x, LONG y) {
        x = std::clamp(x, work.left, work.right - w);
        y = std::clamp(y, work.top, work.bottom - h);
        return RECT{x, y, x+w, y+h};
    };
    if (full) return clampToWork(work.left+8, work.top+(work.bottom-work.top-h)/2);
    RECT candidates[] = {
        clampToWork(selected.right+10, selected.top),
        clampToWork(selected.left-w-10, selected.top),
        clampToWork(selected.right-w, std::max(selected.bottom,tools.bottom)+10),
        clampToWork(selected.right-w, std::min(selected.top,tools.top)-h-10),
        clampToWork(work.left, work.top), clampToWork(work.right-w, work.bottom-h),
        clampToWork(work.left, work.bottom-h), clampToWork(work.right-w, work.top)
    };
    auto overlap = [](RECT a, RECT b) -> long long {
        RECT r{};
        return IntersectRect(&r,&a,&b) ? 1LL*(r.right-r.left)*(r.bottom-r.top) : 0;
    };
    RECT best=candidates[0]; long long score=LLONG_MAX;
    for (RECT r:candidates) {
        auto cost=overlap(r,selected) + (overlap(r,tools) ? 1LL<<50 : 0);
        if(cost<score){best=r;score=cost;}
        if(!score)break;
    }
    return best;
}

void position(RECT selected,RECT tools,bool full) {
    MONITORINFO m{sizeof(m)};
    HMONITOR monitor=full ? MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY) :
                            MonitorFromRect(&selected,MONITOR_DEFAULTTONEAREST);
    if(!GetMonitorInfoW(monitor,&m))return;
    RECT work=m.rcWork;
    LONG w=std::min<LONG>(360, work.right-work.left);
    if(measuredWidth!=w){
        RECT body{0,0,std::max<LONG>(1,w-2*panelPadding-gutterWidth),0};
        HDC dc=GetDC(window);auto old=SelectObject(dc,font);
        DrawTextW(dc,text.c_str(),-1,&body,DT_CALCRECT|DT_WORDBREAK|DT_EDITCONTROL|DT_NOPREFIX);
        SelectObject(dc,old);ReleaseDC(window,dc);
        measuredHeight=std::max<LONG>(minimumHeight,body.bottom+panelHeaderHeight+2*panelPadding);measuredWidth=w;
    }
    LONG h=std::min<LONG>(measuredHeight,(work.bottom-work.top)*9/10);
    RECT r=place(work,selected,tools,full,w,h),old{};
    GetWindowRect(window,&old);
    if(!EqualRect(&old,&r)||!IsWindowVisible(window))
        SetWindowPos(window,HWND_TOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
}

void setText(std::wstring value, bool canCopy = true){
    if (!extracting) removeTranslationHeading(value);
    text.clear();
    // Rich Edit counts a paragraph break as one character in selection ranges.
    for(size_t i=0;i<value.size();++i){
        wchar_t c=value[i];
        if(c==L'\r' && i+1<value.size() && value[i+1]==L'\n')++i;
        text+=c==L'\n'?L'\r':c;
    }
    SendMessageW(content,WM_SETREDRAW,FALSE,0);
    SetWindowTextW(content,text.c_str());measuredWidth=0;
    EnableWindow(copyButton, canCopy && !text.empty());
    SendMessageW(content,EM_SETSEL,0,0);SendMessageW(content,EM_SCROLLCARET,0,0);
    SendMessageW(content,WM_SETREDRAW,TRUE,0);
    InvalidateRect(content,nullptr,FALSE);
    InvalidateRect(direction,nullptr,FALSE);
}

void clear() {
    if (window) ShowWindow(window, SW_HIDE);
    if (content) {
        SetWindowTextW(content, L"");
        SendMessageW(content, EM_EMPTYUNDOBUFFER, 0, 0);
    }
    EnableWindow(copyButton, FALSE);
    std::wstring().swap(text);
    measuredWidth = measuredHeight = 0;
}

LRESULT CALLBACK proc(HWND wnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
        brush=CreateSolidBrush(background);
        font=createBodyFont();
        direction=CreateWindowW(L"BUTTON",app_language::tr(L"Switch translation direction"),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,wnd,(HMENU)1,nullptr,nullptr);
        closeButton=CreateWindowW(L"BUTTON",app_language::tr(L"Close panel"),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,wnd,(HMENU)2,nullptr,nullptr);
        copyButton = createCopyButton(wnd, GetModuleHandleW(nullptr));
        ui_button::trackNativeButton(direction);
        ui_button::trackNativeButton(closeButton);
        content=createBody(wnd,GetModuleHandleW(nullptr),font);
        if(!content || !direction || !closeButton || !copyButton || !scrollbar.attach(content,font))return -1;
        ShowWindow(content,SW_SHOWNA);
        return 0;
    }
    case WM_SIZE:{
        int w=LOWORD(lp),h=HIWORD(lp);
        MoveWindow(copyButton, panelPadding, 7, headerButtonSize, headerButtonSize, TRUE);
        MoveWindow(direction, w - 140, 7, 92, headerButtonSize, TRUE);
        MoveWindow(closeButton, w - panelPadding - headerButtonSize, 7, headerButtonSize, headerButtonSize, TRUE);
        const RECT body=bodyBounds({0,0,w,h});
        MoveWindow(content,body.left,body.top,std::max(1L,body.right-body.left),std::max(1L,body.bottom-body.top),TRUE);
        auto region=CreateRoundRectRgn(0,0,w+1,h+1,2*panelRadius,2*panelRadius);
        if(!SetWindowRgn(wnd,region,TRUE))DeleteObject(region);
        return 0;
    }
    case WM_PAINT:{
        PAINTSTRUCT ps;auto dc=BeginPaint(wnd,&ps);FillRect(dc,&ps.rcPaint,brush);
        {
            Gdiplus::Graphics graphics(dc);
            scrollbar.paint(graphics);
        }
        EndPaint(wnd,&ps);return 0;
    }
    case WM_LBUTTONDOWN: scrollbar.press(wnd,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});return 0;
    case WM_MOUSEMOVE: scrollbar.drag(GET_Y_LPARAM(lp));return 0;
    case WM_LBUTTONUP: if(GetCapture()==wnd)ReleaseCapture();return 0;
    case WM_CAPTURECHANGED: scrollbar.grabOffset=-1;return 0;
    case WM_DRAWITEM:{
        const auto &item = *reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
        if (item.hwndItem == copyButton) { drawCopyButton(item); return TRUE; }
        using namespace Gdiplus;
        ui_button::paintBufferedControl(item, background, [&](Graphics &graphics, RECT rect) {
            Color ink;
            ink.SetFromCOLORREF(bodyInk);
            const ui_button::Style style{Color(0, 0, 0, 0), ink};
            auto interaction = ui_button::nativeState(item);
            interaction.hovered |= (item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
            if (item.hwndItem == direction) {
                ui_button::paintText(graphics, rect, style, interaction, english ? app_language::tr(L"EN → ZH") : app_language::tr(L"ZH → EN"));
            } else {
                const auto box = ui_button::bounds(rect);
                ui_button::paint(graphics, box, style, interaction, [&](Color color) {
                    ui_button::drawCloseIcon(graphics, color, box.X + box.Width / 2,
                                             box.Y + box.Height / 2, ui_button::iconScale);
                });
            }
        });
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{
        auto dc=reinterpret_cast<HDC>(wp);SetBkColor(dc,background);SetTextColor(dc,bodyInk);
        return reinterpret_cast<LRESULT>(brush);
    }
    case WM_COMMAND:
        if(!extracting && LOWORD(wp)==1 && HIWORD(wp)==BN_CLICKED){english=!english;SendMessageW(GetWindow(wnd,GW_OWNER),changeDirection,0,0);}
        else if(LOWORD(wp)==2)SendMessageW(wnd,WM_CLOSE,0,0);
        else if(reinterpret_cast<HWND>(lp) == copyButton && HIWORD(wp) == BN_CLICKED && IsWindowEnabled(copyButton))
            copyBody(content);
        return 0;
    case WM_MOUSEWHEEL: return SendMessageW(content,msg,wp,lp);
    case WM_CLOSE: SendMessageW(GetWindow(wnd,GW_OWNER),dismiss,0,0);return 0;
    case WM_DESTROY:DeleteObject(font);DeleteObject(brush);return 0;
    }
    return DefWindowProcW(wnd,msg,wp,lp);
}
bool create(HINSTANCE app,HWND parent){
    WNDCLASSW wc{};wc.hInstance=app;wc.lpfnWndProc=proc;wc.lpszClassName=L"VeilShotTranslationPanel";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClassW(&wc);
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,app_language::tr(L"VeilShot · Offline Translation"),
                           WS_POPUP|WS_CLIPCHILDREN,0,0,0,0,parent,nullptr,app,nullptr);
    return window!=nullptr;
}
}
