#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>
#include "image_bounds.h"
#include <array>
#include <vector>
#include <cstdio>
#include <fcntl.h>
#include <io.h>

using namespace winrt;
using namespace Windows::Graphics::Imaging;
using namespace Windows::Media::Ocr;
using namespace Windows::Storage::Streams;

bool isCjk(wchar_t ch) {
    return (ch >= 0x3400 && ch <= 0x9fff) || (ch >= 0x3000 && ch <= 0x303f) ||
           (ch >= 0xff01 && ch <= 0xff60);
}

int wmain(int argc, wchar_t **argv) {
    if (argc != 2) return 1;
    try {
        init_apartment(apartment_type::multi_threaded);
        if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1)
            return 1;
        InMemoryRandomAccessStream stream;
        DataWriter writer(stream);
        std::array<uint8_t, 8192> buffer;
        BITMAPFILEHEADER file{};
        BITMAPINFOHEADER header{};
        if (fread(&file, sizeof(file), 1, stdin) != 1 || fread(&header, sizeof(header), 1, stdin) != 1)
            return 1;
        auto bytes = image_bounds::dibBytes(header);
        auto maxDimension = OcrEngine::MaxImageDimension();
        if (!bytes || file.bfType != 0x4d42 || file.bfOffBits != sizeof(file) + sizeof(header) ||
            file.bfSize != sizeof(file) + bytes || UINT(header.biWidth) > maxDimension ||
            UINT(header.biHeight) > maxDimension)
            return 1;
        auto write = [&](const void *data, size_t n) {
            auto p = static_cast<const uint8_t *>(data);
            writer.WriteBytes({p, p + n});
        };
        write(&file, sizeof(file));
        write(&header, sizeof(header));
        size_t remaining = bytes - sizeof(header);
        size_t size;
        while ((size = fread(buffer.data(), 1, buffer.size(), stdin)) != 0) {
            if (size > remaining) return 1;
            write(buffer.data(), size);
            remaining -= size;
        }
        if (remaining || ferror(stdin)) return 1;
        writer.StoreAsync().get();
        writer.DetachStream();
        stream.Seek(0);
        auto decoder = BitmapDecoder::CreateAsync(stream).get();
        bool bilingual = wcscmp(argv[1], L"auto") == 0;
        auto engine = OcrEngine::TryCreateFromLanguage(Windows::Globalization::Language(bilingual ? L"zh-Hans-CN" : argv[1]));
        if (!engine) engine = OcrEngine::TryCreateFromUserProfileLanguages();
        if (!engine) {
            auto languages = OcrEngine::AvailableRecognizerLanguages();
            if (languages.Size()) engine = OcrEngine::TryCreateFromLanguage(languages.GetAt(0));
        }
        if (!engine) return 2;
        auto recognize = [&](unsigned scale, bool highContrast = false) {
            BitmapTransform transform;
            transform.ScaledWidth(UINT(header.biWidth) * scale);
            transform.ScaledHeight(UINT(header.biHeight) * scale);
            transform.InterpolationMode(BitmapInterpolationMode::Cubic);
            if (scale == 1) {
                auto bitmap = decoder.GetSoftwareBitmapAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Ignore).get();
                return engine.RecognizeAsync(bitmap).get().Lines();
            }
            unsigned w = transform.ScaledWidth(), h = transform.ScaledHeight();
            constexpr unsigned margin = 16;
            auto data = decoder.GetPixelDataAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Ignore,
                transform, ExifOrientationMode::IgnoreExifOrientation, ColorManagementMode::DoNotColorManage).get().DetachPixelData();
            unsigned pitch = (std::max)(256u, w + margin*2), rows = (std::max)(128u, h + margin*2);
            uint32_t background;
            memcpy(&background, data.data() + (w-1)*4, sizeof(background));
            std::vector<uint32_t> padded(size_t(pitch)*rows, background);
            for (unsigned y=0; y<h; ++y)
                memcpy(padded.data() + size_t(y+margin)*pitch + margin, data.data()+size_t(y)*w*4, w*4);
            if (highContrast) {
                auto luminance = [](uint32_t pixel) {
                    return (77*((pixel>>16)&255) + 150*((pixel>>8)&255) + 29*(pixel&255)) >> 8;
                };
                unsigned low=255, high=0;
                for (auto pixel : padded) {
                    auto value = luminance(pixel);
                    low = (std::min)(low,value);
                    high = (std::max)(high,value);
                }
                unsigned threshold = (low+high)/2;
                bool lightBackground = luminance(background) >= threshold;
                for (auto &pixel : padded)
                    pixel = ((luminance(pixel) >= threshold) == lightBackground) ? 0xffffffffu : 0xff000000u;
            }
            DataWriter pixels;
            auto begin = reinterpret_cast<const uint8_t *>(padded.data());
            pixels.WriteBytes({begin, begin + padded.size()*4});
            auto bitmap = SoftwareBitmap::CreateCopyFromBuffer(pixels.DetachBuffer(), BitmapPixelFormat::Bgra8,
                pitch, rows, BitmapAlphaMode::Ignore);
            return engine.RecognizeAsync(bitmap).get().Lines();
        };
        unsigned scale = 1;
        if (header.biHeight <= 96 || (header.biWidth <= 480 && header.biHeight <= 320)) {
            unsigned longest = (std::max)(UINT(header.biWidth), UINT(header.biHeight));
            if (maxDimension > 32)
                scale = (std::max)(1u, (std::min)(3u, (maxDimension-32) / longest));
        }
        auto lines = recognize(1);
        if (scale > 1 && !lines.Size()) lines = recognize(scale);
        if (scale > 1 && !lines.Size()) lines = recognize(scale, true);
        if (bilingual && !lines.Size() && engine.RecognizerLanguage().LanguageTag() != L"en-US") {
            engine = OcrEngine::TryCreateFromLanguage(Windows::Globalization::Language(L"en-US"));
            if (engine) lines = recognize(scale);
        }
        for (auto line : lines) {
            std::wstring textLine(line.Text());
            std::wstring normalized;
            for (size_t i = 0; i < textLine.size(); ++i) {
                if (textLine[i] == L' ' && i && i + 1 < textLine.size() &&
                    isCjk(textLine[i-1]) && isCjk(textLine[i+1])) continue;
                normalized += textLine[i];
            }
            auto text = to_string(normalized);
            fwrite(text.data(), 1, text.size(), stdout);
            fputc('\n', stdout);
        }
        return 0;
    } catch (...) { return 3; }
}
