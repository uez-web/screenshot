#pragma once
#include "ui_button.h"

constexpr COLORREF pageBg = theme::gray(22);
constexpr COLORREF pageAccent = theme::white;
constexpr wchar_t startupKey[] = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
bool startupEnabled;
WNDPROC systemComboProc;
LRESULT CALLBACK shortcutComboProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    if(msg!=WM_PAINT && msg!=WM_PRINTCLIENT)
        return CallWindowProcW(systemComboProc,wnd,msg,wp,lp);
    PAINTSTRUCT ps{};
    HDC dc=msg==WM_PAINT?BeginPaint(wnd,&ps):reinterpret_cast<HDC>(wp);
    int saved=SaveDC(dc);
    RECT r{};GetClientRect(wnd,&r);
    SetDCBrushColor(dc,theme::gray(37));
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetDCBrushColor(dc,GetFocus()==wnd?pageAccent:theme::gray(82));
    FrameRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    wchar_t label[96]{};GetWindowTextW(wnd,label,ARRAYSIZE(label));
    SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(wnd,WM_GETFONT,0,0)));
    SetTextColor(dc,theme::gray(244));SetBkMode(dc,TRANSPARENT);
    RECT box=r;box.left+=10;box.right-=23;DrawTextW(dc,label,-1,&box,DT_SINGLELINE|DT_VCENTER);
    SelectObject(dc,GetStockObject(DC_PEN));SetDCPenColor(dc,pageAccent);
    int x=r.right-15,y=r.bottom/2;MoveToEx(dc,x-3,y-2,nullptr);LineTo(dc,x,y+1);LineTo(dc,x+4,y-3);
    RestoreDC(dc,saved);
    if(msg==WM_PAINT)EndPaint(wnd,&ps);
    return 0;
}

bool readStartup(const wchar_t *keyPath=startupKey) {
    DWORD bytes=0;
    return RegGetValueW(HKEY_CURRENT_USER,keyPath,L"SCREEN",RRF_RT_REG_SZ,nullptr,nullptr,&bytes)==ERROR_SUCCESS && bytes>sizeof(wchar_t);
}

void toggleStartup(HWND wnd,const wchar_t *keyPath=startupKey) {
    LONG status;
    if(readStartup(keyPath)) {
        HKEY key{};
        status=RegOpenKeyExW(HKEY_CURRENT_USER,keyPath,0,KEY_SET_VALUE,&key);
        if(status==ERROR_SUCCESS){status=RegDeleteValueW(key,L"SCREEN");RegCloseKey(key);}
    } else {
        wchar_t executable[MAX_PATH]{};
        DWORD length=GetModuleFileNameW(nullptr,executable,ARRAYSIZE(executable));
        std::wstring command=std::wstring(1,L'"')+std::wstring(executable,length)+L'"'+L" --background";
        if(!length || command.size()>=260) status=ERROR_FILENAME_EXCED_RANGE;
        else status=RegSetKeyValueW(HKEY_CURRENT_USER,keyPath,L"SCREEN",REG_SZ,command.c_str(),
                                    DWORD((command.size()+1)*sizeof(wchar_t)));
    }
    startupEnabled=readStartup(keyPath);
    SetDlgItemTextW(wnd,308,startupEnabled?L"自启已开启":L"自启已关闭");
    toast::show(wnd, status == ERROR_SUCCESS ? L"启动设置已更新。" : L"无法更新登录启动项，请检查文件路径及系统权限。",
                status == ERROR_SUCCESS ? toast::Kind::Success : toast::Kind::Error);
    InvalidateRect(GetDlgItem(wnd,308),nullptr,FALSE);
}

void switchPage(HWND wnd,bool settings) {
    settingsPage=settings;
    for(int id:{210,216,217})ShowWindow(GetDlgItem(wnd,id),settings?SW_HIDE:SW_SHOW);
    for(int id:{301,302,303,304,305,306,307,308,310,311,312,313,110,111,112,113,114,115,116,117,118,119})
        ShowWindow(GetDlgItem(wnd,id),settings?SW_SHOW:SW_HIDE);
    if(settings){
        SetDlgItemTextW(wnd,311,hideHomeOnCapture?L"已开启":L"已关闭");
        startupEnabled=readStartup();
        SetDlgItemTextW(wnd,308,startupEnabled?L"自启已开启":L"自启已关闭");
    }
    InvalidateRect(wnd,nullptr,TRUE);
}
void openPage(bool settings) {
    if(stage!=Stage::Idle)closeFrame();
    switchPage(home,settings);
    ShowWindow(home,IsIconic(home)?SW_RESTORE:SW_SHOW);
    SetForegroundWindow(home);
    SetFocus(GetDlgItem(home,settings?213:212));
}

void paintViewfinder(Gdiplus::Graphics &g, int canvasWidth, int canvasHeight) {
    using namespace Gdiplus;
    auto state=g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.ScaleTransform(canvasWidth/720.f,canvasHeight/390.f);
    LinearGradientBrush field(Point(0,390),Point(720,0),Color(255,18,18,18),Color(255,62,62,62));
    g.FillRectangle(&field,0,0,720,390);

    // Project a stack of bevelled capture frames onto an oblique image plane.
    const PointF contour[]={{-84,-98},{82,-98},{100,-80},{100,78},
                            {81,98},{-80,98},{-100,78},{-100,-80}};
    auto ring=[&](float depth,float radius,PointF (&out)[8]){
        for(int i=0;i<8;++i){
            float u=contour[i].X*radius,v=contour[i].Y*radius;
            out[i]={496.f+.94f*u-.42f*v+depth*.68f,166.f+.17f*u+.73f*v-depth*.81f};
        }
    };
    for(int layer=0;layer<7;++layer){
        float z=layer*11.f;
        PointF outer[8], inner[8], lower[8];
        ring(z,1,outer);ring(z,.87f,inner);ring(z-5,1,lower);
        BYTE light=BYTE(92+layer*20);
        for(int i=0;i<8;++i){
            int j=(i+1)%8;
            PointF side[]={outer[i],outer[j],lower[j],lower[i]};
            SolidBrush wall(i<3?Color(255,96,96,96):Color(255,47,47,47));
            g.FillPolygon(&wall,side,4);
            PointF face[]={outer[i],outer[j],inner[j],inner[i]};
            LinearGradientBrush foil(PointF(380,80),PointF(640,227),
                Color(255,light,light,light),Color(255,BYTE(56+layer*8),BYTE(56+layer*8),BYTE(56+layer*8)));
            g.FillPolygon(&foil,face,4);
        }
        Pen rim(Color(155,237,237,237),1.0f);
        g.DrawPolygon(&rim,outer,8);
        Pen lip(layer==6?Color(255,255,255,255):Color(125,156,156,156),layer==6?2.f:1.f);
        g.DrawPolygon(&lip,inner,8);
    }
    // Fine registration marks share the geometry of the screenshot overlay.
    Pen tick(Color(125,179,179,179),1.f);
    for(int i=0;i<22;++i) g.DrawLine(&tick,24.f+i*7,22.f,24.f+i*7,(i%5==0)?32.f:26.f);
    for(auto point:{Point(30,360),Point(688,30),Point(688,360)}){
        g.DrawLine(&tick,point.X-4,point.Y,point.X+4,point.Y);
        g.DrawLine(&tick,point.X,point.Y-4,point.X,point.Y+4);
    }
    g.Restore(state);
}

bool drawPageControl(const DRAWITEMSTRUCT *item) {
    using namespace Gdiplus;
    const int id=item->CtlID;
    HDC dc=item->hDC;RECT r=item->rcItem;
    const LONG w=r.right-r.left,h=r.bottom-r.top;
    int saved=SaveDC(dc);
    bool nav=id==212 || id==213;
    bool active=(id==212&&!settingsPage)||(id==213&&settingsPage);
    bool primary=id==115;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    if(id==210){
        paintViewfinder(g,w,h);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        FontFamily family(L"Segoe UI");
        Font mark(&family,h*.19f,FontStyleBold,UnitPixel);
        SolidBrush white(Color(255,245,245,245));
        g.DrawString(L"SCREEN",-1,&mark,PointF(w*.043f,h*.66f),&white);
    }else{
        COLORREF bg=primary?pageAccent:nav?(active?theme::gray(55):pageBg):
            id==216?theme::gray(30):id==217?theme::gray(46):theme::gray(44);
        Color surface;
        surface.SetFromCOLORREF(bg);
        const Color foreground = primary ? Color(255,28,28,28) :
                                 id==216 ? Color(255,169,169,169) : Color(255,235,235,235);
        ui_button::paint(g, {0.0f, 0.0f, float(w), float(h)}, {surface, foreground, 0},
                         ui_button::nativeState(*item), [&](Color color) {
            Pen line(Color(255,207,207,207),1.5f);
            if(active){SolidBrush marker(Color(255,233,233,233));g.FillRectangle(&marker,0,5,2,int(h)-10);}
            if(nav){
                float x=w*.23f,y=h*.5f;
                if(id==212){
                    PointF roof[]={{x-7,y},{x,y-6},{x+7,y},{x+7,y+6},{x-7,y+6},{x-7,y}};
                    g.DrawLines(&line,roof,6);
                }else{
                    for(int j=0;j<3;++j){float yy=y-5+j*5;float knob=x+(j==1?3:-2);
                        g.DrawLine(&line,x-7,yy,x+7,yy);g.DrawLine(&line,knob,yy-2,knob,yy+2);}
                }
            }else if(id==217){
                float x=w-22.f,y=18.f;
                g.DrawLine(&line,x-8,y+8,x,y);g.DrawLine(&line,x-8,y,x,y);g.DrawLine(&line,x,y,x,y+8);
            }else if(id==216){
                Pen hatch(Color(255,54,54,54),1.f);
                for(int k=0;k<90;k+=7)g.DrawLine(&hatch,int(w)-k,0,int(w),k);
            }else if(id==308 || id==311){
                bool enabled = id==308 ? startupEnabled : hideHomeOnCapture;
                float x=w-26.f,y=h*.5f;
                Pen track(enabled?Color(255,230,230,230):Color(255,141,141,141),2.f);
                g.DrawEllipse(&track,x-5,y-5,10.f,10.f);
                if(enabled){SolidBrush on(Color(255,230,230,230));g.FillEllipse(&on,x-2.5f,y-2.5f,5.f,5.f);}
            }
            wchar_t label[64]{};GetWindowTextW(item->hwndItem,label,ARRAYSIZE(label));
            Font labelFont(dc,homeHeading);
            SolidBrush ink(color);
            RectF box(0,0,float(w),float(h));
            StringFormat format;
            format.SetAlignment(StringAlignmentCenter);
            format.SetLineAlignment(StringAlignmentCenter);
            if(nav){box.X=w/3.f;box.Width-=box.X;}
            if(id==217||id==216){box.X=16;box.Width-=32;box.Height-=12;
                format.SetAlignment(StringAlignmentNear);format.SetLineAlignment(StringAlignmentFar);}
            if(id==308 || id==311)box.Width-=24;
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.DrawString(label,-1,&labelFont,box,&format,&ink);
        });
        if(item->itemState&ODS_FOCUS){Pen focus(Color(180,181,181,181),1.f);focus.SetDashStyle(DashStyleDot);
            g.DrawRectangle(&focus,3,3,int(w)-7,int(h)-7);}    }
    RestoreDC(dc,saved);
    return true;
}
