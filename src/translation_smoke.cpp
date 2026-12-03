// Run the same DIB-to-OCR-to-translation pipeline as the toolbar, using synthetic screenshots.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include "translation.h"

// Wait until the real child is running with its pipes open before cancelling.
bool cancellationTest() {
    translation::Handle ready, cancel;
    auto name = L"Local\\SCREEN-smoke-" + std::to_wstring(GetCurrentProcessId());
    ready.h = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
    cancel.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ready.h || !cancel.h) return false;
    auto dir = translation::directory();
    dir.resize(dir.size() - std::wstring(L"offline\\").size());
    std::string input(1024 * 1024, 'A'), output;
    bool success = true;
    std::thread worker([&] {
        success = translation::filter(dir, L"translation-smoke.exe", name, input, output, cancel.h);
    });
    bool running = WaitForSingleObject(ready.h, 5000) == WAIT_OBJECT_0;
    SetEvent(cancel.h);
    worker.join();
    return running && !success;
}

int screenshotTest(bool tightCrop) {
    int w=tightCrop?60:840,h=tightCrop?18:100;
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,h,1,32,BI_RGB,DWORD(w*h*4)};
    HDC dc=CreateCompatibleDC(nullptr);
    if (!dc) return 2;
    void *bits=nullptr;
    HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!image) { DeleteDC(dc); return 2; }
    HGDIOBJ previous=SelectObject(dc,image);
    HFONT font=CreateFontW(tightCrop?-15:-36,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
                           DEFAULT_PITCH,L"Microsoft YaHei");
    if (!previous || !font) {
        DeleteDC(dc); DeleteObject(image); if (font) DeleteObject(font); return 2;
    }
    auto previousFont=SelectObject(dc,font);
    struct Cleanup {
        HDC dc;
        HGDIOBJ previous, previousFont;
        HBITMAP image;
        HFONT font;
        ~Cleanup() {
            if (previousFont) SelectObject(dc, previousFont);
            SelectObject(dc, previous);
            DeleteDC(dc); DeleteObject(font); DeleteObject(image);
        }
    } cleanup{dc, previous, previousFont, image, font};
    if (!previousFont) return 2;
    int passed=0;
    for(bool english:{true,false}) {
        RECT area{0,0,w,h};
        FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        const wchar_t *sample=english?L"The library opens at nine.":L"图书馆每天上午九点开放。";
        if(tightCrop) sample=english?L"Save":L"保存";
        TextOutW(dc,tightCrop?0:12,tightCrop?0:15,sample,int(wcslen(sample)));
        GdiFlush();
        auto dib=GlobalAlloc(GHND,sizeof(BITMAPINFOHEADER)+w*h*4);
        if(!dib) break;
        auto data=static_cast<BITMAPINFOHEADER*>(GlobalLock(dib));
        if(!data) { GlobalFree(dib); break; }
        *data=info.bmiHeader;
        SelectObject(dc, previous);
        int rows = GetDIBits(dc, image, 0, h, data+1, &info, DIB_RGB_COLORS);
        SelectObject(dc, image);
        if (rows != h) {
            GlobalUnlock(dib); GlobalFree(dib); break;
        }
        GlobalUnlock(dib);
        bool completed=false;
        std::wstring result;
        try {
            auto dir = translation::directory();
            auto extracted = translation::processText(dib, dir, english, translation::Operation::Extract, &completed);
            auto expected = tightCrop ? sample : (english ? L"library" : L"图书馆");
            if (!completed || extracted.find(expected) == std::wstring::npos) {
                fprintf(stderr,"Extraction failed (%dx%d, %s)\n",w,h,english?"English":"Chinese");
                char diagnostic[512]{};
                WideCharToMultiByte(CP_UTF8,0,extracted.c_str(),-1,diagnostic,sizeof(diagnostic),nullptr,nullptr);
                fprintf(stderr,"%s\n",diagnostic);
                GlobalFree(dib);
                break;
            }
            if (tightCrop) { GlobalFree(dib); ++passed; continue; }
            result = translation::processText(dib, dir, english, translation::Operation::Translate, &completed);
        }
        catch (...) { GlobalFree(dib); break; }
        GlobalFree(dib);
        int size=WideCharToMultiByte(CP_UTF8,0,result.c_str(),-1,nullptr,0,nullptr,nullptr);
        std::string utf8(size,'\0');
        WideCharToMultiByte(CP_UTF8,0,result.c_str(),-1,utf8.data(),size,nullptr,nullptr);
        printf("%s: %s\n",english?"en-zh":"zh-en",utf8.c_str());
        if(completed && result.compare(0,3,L"译文\n")==0 && result.find(sample)==std::wstring::npos) {
            auto translated=result.substr(3);
            bool targetScript=std::any_of(translated.begin(),translated.end(),[english](wchar_t c){
                return english?(c>=0x3400 && c<=0x9fff):((c>=L'A' && c<=L'Z')||(c>=L'a' && c<=L'z'));
            });
            if(targetScript) ++passed;
        }
    }
    return passed==2?0:1;
}

int wmain(int argc, wchar_t **argv) {
    if (argc == 2) {
        translation::Handle ready;
        ready.h = OpenEventW(EVENT_MODIFY_STATE, FALSE, argv[1]);
        if (!ready.h || !SetEvent(ready.h)) return 2;
        Sleep(15000);
        return 0;
    }
    if (!cancellationTest()) return 3;
    if (int status = screenshotTest(true)) return status;
    return screenshotTest(false);
}
