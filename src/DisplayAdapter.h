#pragma once

#include <cstdint>

namespace yadokaribot {

class DisplayAdapter {
public:
    virtual ~DisplayAdapter() = default;

    virtual bool begin() = 0;
    virtual bool isReady() const = 0;
    virtual int16_t width() const = 0;
    virtual int16_t height() const = 0;

    virtual void clear() = 0;
    virtual void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool lit) = 0;
    virtual void fillCircle(int16_t x, int16_t y, int16_t r, bool lit) = 0;
    virtual void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool lit) = 0;
    virtual void drawText(int16_t x, int16_t y, const char* text, bool lit) = 0;
    // Present UTF-8 notice text using the device's font and available screen area.
    virtual void drawTextBlock(const char* text) { drawText(0, 0, text, true); }
    // Logical top-left origin. Rows are byte-aligned, MSB first; zero bits are transparent.
    virtual void drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t* pixels) {
        if (!pixels || w <= 0 || h <= 0) return;
        const int32_t stride = (w + 7) / 8;
        const int32_t displayWidth = width();
        const int32_t displayHeight = height();
        for (int32_t row = 0; row < h && y + row < displayHeight; ++row) {
            if (y + row < 0) continue;
            const uint8_t* data = pixels + row * stride;
            for (int32_t col = 0; col < w && x + col < displayWidth; ++col) {
                if (x + col >= 0 && (data[col / 8] & (0x80 >> (col % 8)))) {
                    drawLine(x + col, y + row, x + col, y + row, true);
                }
            }
        }
    }
    virtual void flush() = 0;
};

}  // namespace yadokaribot
