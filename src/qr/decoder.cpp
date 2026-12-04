#include "../image_bounds.h"
#include <ReadBarcode.h>
#include <algorithm>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <vector>

int main() {
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1)
        return 1;
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER header{};
    if (fread(&file, sizeof(file), 1, stdin) != 1 || fread(&header, sizeof(header), 1, stdin) != 1)
        return 1;
    auto bytes = image_bounds::dibBytes(header);
    if (!bytes || file.bfType != 0x4d42 || file.bfOffBits != sizeof(file) + sizeof(header) ||
        file.bfSize != sizeof(file) + bytes)
        return 1;

    try {
        std::vector<uint8_t> pixels(bytes - sizeof(header));
        if (fread(pixels.data(), 1, pixels.size(), stdin) != pixels.size() ||
            fgetc(stdin) != EOF || ferror(stdin))
            return 1;

        // The clipboard DIB is bottom-up BGRA. Expose its rows in screen order without copying.
        int stride = header.biWidth * 4;
        ZXing::ImageView image(pixels.data() + pixels.size() - stride, header.biWidth, header.biHeight,
                               ZXing::ImageFormat::BGRA, -stride);
        auto options = ZXing::ReaderOptions().formats(ZXing::BarcodeFormat::QRCode).textMode(ZXing::TextMode::Plain);
        auto codes = ZXing::ReadBarcodes(image, options);
        auto firstPixel = [](const auto &code) {
            auto position = code.position();
            auto top = std::min_element(position.begin(), position.end(), [](auto a, auto b) { return a.y < b.y; });
            auto left = std::min_element(position.begin(), position.end(), [](auto a, auto b) { return a.x < b.x; });
            return std::pair(top->y, left->x);
        };
        std::stable_sort(codes.begin(), codes.end(), [&](const auto &a, const auto &b) {
            return firstPixel(a) < firstPixel(b);
        });
        bool found = false;
        for (const auto &code : codes) {
            if (!code.isValid()) continue;
            auto text = code.text();
            if (text.empty() || text.find('\0') != text.npos) continue;
            if (found && fputc('\n', stdout) == EOF) return 1;
            if (fwrite(text.data(), 1, text.size(), stdout) != text.size()) return 1;
            found = true;
        }
        return fflush(stdout) == 0 ? 0 : 1;
    } catch (...) {
        return 1;
    }
}
