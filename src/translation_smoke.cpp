// Run the same DIB-to-OCR-to-translation pipeline as the toolbar, using synthetic screenshots.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include "translation.h"

// Wait until the real child is running with its pipes open before cancelling.
bool cancellationTest() {
    translation::Handle ready, cancel;
    auto name = L"Local\\VeilShot-smoke-" + std::to_wstring(GetCurrentProcessId());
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

bool qrExtractionTest() {
    // Version 2 QR fixtures encoding a URL and two lines of Chinese text.
    constexpr DWORD url[] = {
        0x01fdb57f, 0x01055a41, 0x01741e5d, 0x01756d5d, 0x0175fb5d, 0x01040d41, 0x01fd557f,
        0x00004f00, 0x013ecbd1, 0x00b2d7a0, 0x006efb6f, 0x00cac131, 0x01ee1fe9, 0x0091b5af,
        0x007b9bcc, 0x00d8ca80, 0x007f82df, 0x00113900, 0x00153b7f, 0x01f11a41, 0x007f4f5d,
        0x01ce1c5d, 0x00a7ea5d, 0x00fc4e41, 0x01c68d7f
    };
    constexpr DWORD chinese[] = {
        0x01fc367f, 0x01054e41, 0x0175295d, 0x0174b95d, 0x0175335d, 0x01044341, 0x01fd557f,
        0x00002900, 0x007c7a7d, 0x015897a3, 0x002fd0d4, 0x0041a01f, 0x0061b44d, 0x0092e391,
        0x004739c1, 0x0167289d, 0x01df1f7d, 0x0071b700, 0x00d5507f, 0x01f1a141, 0x005f7d5d,
        0x0190b75d, 0x01358d5d, 0x0159b641, 0x01eb377f
    };
    constexpr int w = 340, h = 185, module = 4, size = 25;
    HGLOBAL dib = GlobalAlloc(GHND, sizeof(BITMAPINFOHEADER) + w * h * 4);
    if (!dib) return false;
    auto header = static_cast<BITMAPINFOHEADER *>(GlobalLock(dib));
    if (!header) { GlobalFree(dib); return false; }
    *header = {sizeof(*header), w, h, 1, 32, BI_RGB, w * h * 4};
    auto pixels = reinterpret_cast<DWORD *>(header + 1);
    std::fill_n(pixels, w * h, 0xffffffff);
    auto draw = [&](const DWORD (&code)[size], int left, int top) {
        for (int y = 0; y < size * module; ++y)
            for (int x = 0; x < size * module; ++x)
                if ((code[y / module] >> (x / module)) & 1)
                    pixels[size_t(h - 1 - top - y) * w + left + x] = 0xff000000;
    };
    draw(url, 24, 20);
    draw(chinese, 194, 55);
    GlobalUnlock(dib);
    bool completed = false;
    auto result = translation::processText(dib, translation::directory(), false, translation::Operation::Extract,
                                           &completed);
    GlobalFree(dib);
    return completed && result == L"https://example.org/qr?x=1\n二维码测试\n第二行";
}

int screenshotTest(bool tightCrop, bool mixedSize = false) {
    int w=tightCrop?60:840,h=mixedSize?350:(tightCrop?18:100);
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
    int cases = mixedSize ? 6 : 2;
    for(int index=0; index<cases; ++index) {
        bool english = index==0;
        RECT area{0,0,w,h};
        FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        const wchar_t *sample=english?L"The library opens at nine.":L"图书馆每天上午九点开放。";
        if(tightCrop) sample=english?L"Save":L"保存";
        if (index<2) TextOutW(dc,tightCrop?0:12,tightCrop?0:15,sample,int(wcslen(sample)));
        if (mixedSize && index<3) {
            HFONT caption=CreateFontW(-15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
            auto old=SelectObject(dc,caption);
            auto color=SetTextColor(dc,RGB(242,242,242));
            TextOutW(dc,18,270,L"保存",2);
            SetTextColor(dc,color);
            SelectObject(dc,old);
            DeleteObject(caption);
        }
        if (mixedSize && index == 4) {
            TextOutW(dc, 12, 15, L"Alpha", 5);
            TextOutW(dc, 240, 15, L"Beta", 4);
            TextOutW(dc, 50, 75, L"Gamma", 5);
            TextOutW(dc, 240, 75, L"Delta", 5);
            TextOutW(dc, 12, 220, L"Omega", 5);
        }
        if (mixedSize && index == 5) {
            const wchar_t label[] = L"OPENAI  iPhone  GitHub  API";
            TextOutW(dc, 12, 15, label, ARRAYSIZE(label) - 1);
            auto pen = CreatePen(PS_SOLID, 2, RGB(170, 170, 170));
            auto oldPen = SelectObject(dc, pen);
            auto oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Ellipse(dc, 30, 204, 48, 229);
            Rectangle(dc, 98, 204, 120, 227);
            MoveToEx(dc, 98, 216, nullptr);
            LineTo(dc, 120, 216);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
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
            if (index == 5) {
                bool correct = completed && extracted.find(L"OPENAI") != extracted.npos &&
                               extracted.find(L"iPhone") != extracted.npos &&
                               extracted.find(L"GitHub") != extracted.npos && extracted.find(L"API") != extracted.npos &&
                               extracted.find(L'\n') == extracted.npos;
                GlobalFree(dib);
                if (!correct) {
                    char diagnostic[512]{};
                    WideCharToMultiByte(CP_UTF8, 0, extracted.c_str(), -1, diagnostic, sizeof(diagnostic), nullptr, nullptr);
                    fprintf(stderr, "Unexpected case/icon OCR output:\n%s\n", diagnostic);
                    return 1;
                }
                ++passed;
                continue;
            }
            if (index == 4) {
                auto row = extracted.find(L'\n');
                auto beta = extracted.find(L"Beta"), delta = extracted.find(L"Delta");
                auto gamma = extracted.find(L"Gamma");
                bool correct = completed && extracted.find(L"Alpha") == 0 && beta < row &&
                    row != extracted.npos && delta != extracted.npos && delta - row - 1 == beta &&
                    gamma > row + 1 && gamma < delta &&
                    extracted.find(L"\n\nOmega", delta) != extracted.npos;
                GlobalFree(dib);
                if (!correct) {
                    fwprintf(stderr, L"Unexpected formatted OCR output:\n%ls\n", extracted.c_str());
                    return 1;
                }
                ++passed;
                continue;
            }
            if (index>=2) {
                bool correct = index==2 ? completed && extracted==L"保存" :
                    !completed && extracted==L"No text was detected in the selection.";
                GlobalFree(dib);
                if (!correct) {
                    fprintf(stderr, "Unexpected OCR result for fixture %d (completed=%d).\n", index, completed);
                    char diagnostic[512]{};
                    WideCharToMultiByte(CP_UTF8, 0, extracted.c_str(), -1, diagnostic, sizeof(diagnostic), nullptr, nullptr);
                    fprintf(stderr, "%s\n", diagnostic);
                    return 1;
                }
                ++passed;
                continue;
            }
            auto expected = tightCrop ? sample : (english ? L"library" : L"图书馆");
            auto captionPos = extracted.find(L"保存");
            if (!completed || extracted.find(expected) == std::wstring::npos ||
                (mixedSize && (captionPos == std::wstring::npos || captionPos <= extracted.find(expected) ||
                 extracted.find(L"保存",captionPos+2) != std::wstring::npos))) {
                fprintf(stderr,"Extraction failed (%dx%d, %s)\n",w,h,english?"English":"Chinese");
                char diagnostic[512]{};
                WideCharToMultiByte(CP_UTF8,0,extracted.c_str(),-1,diagnostic,sizeof(diagnostic),nullptr,nullptr);
                fprintf(stderr,"%s\n",diagnostic);
                GlobalFree(dib);
                break;
            }
            if (tightCrop || mixedSize) { GlobalFree(dib); ++passed; continue; }
            result = translation::processText(dib, dir, english, translation::Operation::Translate, &completed);
        }
        catch (...) { GlobalFree(dib); break; }
        GlobalFree(dib);
        int size=WideCharToMultiByte(CP_UTF8,0,result.c_str(),-1,nullptr,0,nullptr,nullptr);
        std::string utf8(size,'\0');
        WideCharToMultiByte(CP_UTF8,0,result.c_str(),-1,utf8.data(),size,nullptr,nullptr);
        printf("%s: %s\n",english?"en-zh":"zh-en",utf8.c_str());
        if(completed && result.compare(0, ARRAYSIZE(translation::resultHeading) - 1, translation::resultHeading) == 0 &&
           result.find(sample)==std::wstring::npos) {
            auto translated=result.substr(3);
            bool targetScript=std::any_of(translated.begin(),translated.end(),[english](wchar_t c){
                return english?(c>=0x3400 && c<=0x9fff):((c>=L'A' && c<=L'Z')||(c>=L'a' && c<=L'z'));
            });
            if(targetScript) ++passed;
        }
    }
    return passed==cases?0:1;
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
    if (!qrExtractionTest()) { fputs("QR extraction failed.\n", stderr); return 4; }
    if (int status = screenshotTest(false,true)) return status;
    if (int status = screenshotTest(true)) return status;
    return screenshotTest(false);
}
