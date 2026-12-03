#pragma once
#include <richedit.h>

namespace translation_panel {
constexpr UINT dismiss = WM_APP + 13;
constexpr UINT changeDirection = WM_APP + 12;
constexpr COLORREF background = theme::surface;
constexpr COLORREF bodyInk = theme::body;
constexpr COLORREF headingInk = theme::white;
constexpr LONG minimumHeight = 300;
HWND window, content, direction, closeButton;
HFONT font;
HBRUSH brush;
bool english = true;
bool extracting = false;
void setMode(bool extract) {
    if (extracting == extract) return;
    extracting = extract;
    SetWindowTextW(window, extract ? L"SCREEN · 提取文案" : L"SCREEN · 离线翻译");
    ShowWindow(direction, extract ? SW_HIDE : SW_SHOWNA);
    InvalidateRect(window, nullptr, FALSE);
}
std::wstring text;
int measuredWidth, measuredHeight;
constexpr int gutterWidth=16;
int lineHeight=1, grabOffset=-1, wheelRemainder=0;
WNDPROC nativeEdit;

RECT gutter(HWND wnd){
    RECT r{};GetClientRect(wnd,&r);
    return {r.right-8-gutterWidth,45,r.right-8,r.bottom-11};
}
struct ScrollThumb { RECT track, thumb; int maxLine; };
ScrollThumb scrollThumb(HWND wnd){
    RECT track=gutter(wnd),format{};
    SendMessageW(content,EM_GETRECT,0,reinterpret_cast<LPARAM>(&format));
    int lines=static_cast<int>(SendMessageW(content,EM_GETLINECOUNT,0,0));
    int visible=std::max(1,int(format.bottom-format.top)/lineHeight);
    int maxLine=std::max(0,lines-visible),height=int(track.bottom-track.top);
    if(!maxLine || height<=1)return {track,{},0};
    int length=std::clamp(MulDiv(height,visible,lines),std::min(22,height-1),height-1);
    int first=std::clamp(int(SendMessageW(content,EM_GETFIRSTVISIBLELINE,0,0)),0,maxLine);
    LONG top=track.top+MulDiv(first,height-length,maxLine);
    return {track,{track.left+5,top,track.left+11,top+length},maxLine};
}
void scrollTo(const ScrollThumb &s,int line){
    int first=int(SendMessageW(content,EM_GETFIRSTVISIBLELINE,0,0));
    SendMessageW(content,EM_LINESCROLL,0,std::clamp(line,0,s.maxLine)-first);
}
LRESULT CALLBACK editProc(HWND edit,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_MOUSEWHEEL){
        UINT lines=3;SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
        wheelRemainder+=GET_WHEEL_DELTA_WPARAM(wp);
        int steps=wheelRemainder/WHEEL_DELTA;wheelRemainder%=WHEEL_DELTA;
        if(lines==WHEEL_PAGESCROLL){
            for(int i=0;i<abs(steps);++i)SendMessageW(edit,WM_VSCROLL,steps>0?SB_PAGEUP:SB_PAGEDOWN,0);
        }else if(steps)SendMessageW(edit,EM_LINESCROLL,0,-steps*int(lines));
        return 0;
    }
    auto result=CallWindowProcW(nativeEdit,edit,msg,wp,lp);
    switch(msg){
    case WM_KEYDOWN:case WM_CHAR:case WM_VSCROLL:case EM_LINESCROLL:case EM_SCROLLCARET:
    case WM_MOUSEMOVE:case WM_TIMER:case WM_SETTEXT:case WM_SIZE:{
        HWND parent=GetParent(edit);RECT r=gutter(parent);InvalidateRect(parent,&r,FALSE);break;
    }}
    return result;
}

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
        RECT body{0,0,std::max<LONG>(1,w-24-gutterWidth),0};
        HDC dc=GetDC(window);auto old=SelectObject(dc,font);
        DrawTextW(dc,text.c_str(),-1,&body,DT_CALCRECT|DT_WORDBREAK|DT_EDITCONTROL|DT_NOPREFIX);
        SelectObject(dc,old);ReleaseDC(window,dc);
        measuredHeight=std::max<LONG>(minimumHeight,body.bottom+70);measuredWidth=w;
    }
    LONG h=std::min<LONG>(measuredHeight,(work.bottom-work.top)*9/10);
    RECT r=place(work,selected,tools,full,w,h),old{};
    GetWindowRect(window,&old);
    if(!EqualRect(&old,&r)||!IsWindowVisible(window))
        SetWindowPos(window,HWND_TOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
}

void setText(const std::wstring &value){
    wheelRemainder=0;
    text.clear();
    // Rich Edit counts a paragraph break as one character in selection ranges.
    for(size_t i=0;i<value.size();++i){
        wchar_t c=value[i];
        if(c==L'\r' && i+1<value.size() && value[i+1]==L'\n')++i;
        text+=c==L'\n'?L'\r':c;
    }
    SendMessageW(content,WM_SETREDRAW,FALSE,0);
    SetWindowTextW(content,text.c_str());measuredWidth=0;
    CHARFORMAT2W style{};
    style.cbSize=sizeof(style);
    style.dwMask=CFM_BOLD|CFM_COLOR;
    style.crTextColor=bodyInk;
    SendMessageW(content,EM_SETSEL,0,-1);
    SendMessageW(content,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
    style.dwEffects=CFE_BOLD;
    style.crTextColor=headingInk;
    auto heading=[&](size_t start,size_t length){
        SendMessageW(content,EM_SETSEL,start,start+length);
        SendMessageW(content,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
    };
    if(!extracting && text.compare(0,3,L"译文\r")==0)heading(0,2);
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
    std::wstring().swap(text);
    measuredWidth = measuredHeight = 0;
}

LRESULT CALLBACK proc(HWND wnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
        brush=CreateSolidBrush(background);
        font=CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
        direction=CreateWindowW(L"BUTTON",L"切换翻译方向",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,wnd,(HMENU)1,nullptr,nullptr);
        closeButton=CreateWindowW(L"BUTTON",L"关闭面板",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,wnd,(HMENU)2,nullptr,nullptr);
        content=CreateWindowW(MSFTEDIT_CLASS,L"",WS_CHILD|WS_VISIBLE|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY,
                              0,0,0,0,wnd,nullptr,nullptr,nullptr);
        SendMessageW(content,WM_SETFONT,(WPARAM)font,FALSE);
        SendMessageW(content,EM_SETBKGNDCOLOR,0,background);
        SendMessageW(content,EM_SETTARGETDEVICE,0,0);
        HDC dc=GetDC(content);auto old=SelectObject(dc,font);TEXTMETRICW metrics{};
        GetTextMetricsW(dc,&metrics);SelectObject(dc,old);ReleaseDC(content,dc);
        lineHeight=std::max(1,int(metrics.tmHeight));
        nativeEdit=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(content,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(editProc)));
        return content && direction && closeButton ? 0 : -1;
    }
    case WM_SIZE:{
        int w=LOWORD(lp),h=HIWORD(lp);
        MoveWindow(direction,w-140,4,92,32,TRUE);MoveWindow(closeButton,w-44,1,38,38,TRUE);
        MoveWindow(content,12,45,std::max(1,w-24-gutterWidth),std::max(1,h-56),TRUE);
        auto region=CreateRoundRectRgn(0,0,w+1,h+1,12,12);
        if(!SetWindowRgn(wnd,region,TRUE))DeleteObject(region);
        return 0;
    }
    case WM_PAINT:{
        PAINTSTRUCT ps;auto dc=BeginPaint(wnd,&ps);FillRect(dc,&ps.rcPaint,brush);SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(245,245,245));RECT title{12,0,135,40};
        DrawTextW(dc,extracting?L"提取文案":L"离线翻译",-1,&title,DT_SINGLELINE|DT_VCENTER);
        auto s=scrollThumb(wnd);
        if(s.maxLine){
            // White at 20% opacity over the panel's solid background.
            constexpr int tone=(255+4*GetRValue(background))/5;
            SetDCBrushColor(dc,RGB(tone,tone,tone));SelectObject(dc,GetStockObject(DC_BRUSH));
            SelectObject(dc,GetStockObject(NULL_PEN));
            RoundRect(dc,s.thumb.left,s.thumb.top,s.thumb.right,s.thumb.bottom,6,6);
        }
        EndPaint(wnd,&ps);return 0;
    }
    case WM_LBUTTONDOWN:{
        auto s=scrollThumb(wnd);POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(s.maxLine && PtInRect(&s.track,p)){
            if(p.y>=s.thumb.top && p.y<s.thumb.bottom){grabOffset=p.y-s.thumb.top;SetCapture(wnd);}
            else SendMessageW(content,WM_VSCROLL,p.y<s.thumb.top?SB_PAGEUP:SB_PAGEDOWN,0);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if(grabOffset>=0){
            auto s=scrollThumb(wnd);
            int travel=(s.track.bottom-s.track.top)-(s.thumb.bottom-s.thumb.top);
            if(s.maxLine && travel>0)
                scrollTo(s,MulDiv(std::clamp(GET_Y_LPARAM(lp)-grabOffset-int(s.track.top),0,travel),s.maxLine,travel));
        }
        return 0;
    case WM_LBUTTONUP: if(GetCapture()==wnd)ReleaseCapture();return 0;
    case WM_CAPTURECHANGED: grabOffset=-1;return 0;
    case WM_DRAWITEM:{
        auto item=reinterpret_cast<DRAWITEMSTRUCT*>(lp);auto dc=item->hDC;
        FillRect(dc,&item->rcItem,brush);SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,item->CtlID==1?theme::white:theme::body);
        if (item->CtlID == 1) {
            DrawTextW(dc,english?L"英 → 中 ⇄":L"中 → 英 ⇄",-1,&item->rcItem,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        } else {
            Gdiplus::Graphics graphics(dc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::Pen pen(Gdiplus::Color(255,245,245,245),1.8f);
            pen.SetLineCap(Gdiplus::LineCapRound,Gdiplus::LineCapRound,Gdiplus::DashCapRound);
            int x=(item->rcItem.left+item->rcItem.right)/2, y=(item->rcItem.top+item->rcItem.bottom)/2;
            graphics.DrawLine(&pen,x-7,y-7,x+7,y+7);
            graphics.DrawLine(&pen,x+7,y-7,x-7,y+7);
        }
        if(item->itemState&ODS_FOCUS)DrawFocusRect(dc,&item->rcItem);
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:{
        auto dc=reinterpret_cast<HDC>(wp);SetBkColor(dc,background);SetTextColor(dc,theme::body);
        return reinterpret_cast<LRESULT>(brush);
    }
    case WM_COMMAND:
        if(!extracting && LOWORD(wp)==1 && HIWORD(wp)==BN_CLICKED){english=!english;SendMessageW(GetWindow(wnd,GW_OWNER),changeDirection,0,0);}
        else if(LOWORD(wp)==2)SendMessageW(wnd,WM_CLOSE,0,0);
        return 0;
    case WM_MOUSEWHEEL: return SendMessageW(content,msg,wp,lp);
    case WM_CLOSE: SendMessageW(GetWindow(wnd,GW_OWNER),dismiss,0,0);return 0;
    case WM_DESTROY:DeleteObject(font);DeleteObject(brush);return 0;
    }
    return DefWindowProcW(wnd,msg,wp,lp);
}
bool create(HINSTANCE app,HWND parent){
    static HMODULE richEdit=LoadLibraryW(L"Msftedit.dll");
    if(!richEdit)return false;
    WNDCLASSW wc{};wc.hInstance=app;wc.lpfnWndProc=proc;wc.lpszClassName=L"SCREENTranslationPanel";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClassW(&wc);
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"SCREEN · 离线翻译",
                           WS_POPUP|WS_CLIPCHILDREN,0,0,0,0,parent,nullptr,app,nullptr);
    return window!=nullptr;
}
}
