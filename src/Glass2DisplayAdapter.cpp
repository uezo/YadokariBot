#include "Glass2DisplayAdapter.h"
#include <cstring>

namespace yadokaribot {

Glass2DisplayAdapter::Glass2DisplayAdapter(int sdaPin, int sclPin, uint8_t i2cAddr, uint8_t rotation)
    : sdaPin_(sdaPin), sclPin_(sclPin), i2cAddr_(i2cAddr), rotation_(rotation), canvas_(&glass2_) {}

void Glass2DisplayAdapter::configure(int sdaPin, int sclPin, uint8_t i2cAddr, uint8_t rotation) {
    ready_ = false;
    sdaPin_ = sdaPin;
    sclPin_ = sclPin;
    i2cAddr_ = i2cAddr;
    rotation_ = rotation;
    freqHz_ = defaults::kI2cFreqHz;
    sharedBus_ = false;
}

void Glass2DisplayAdapter::configureSharedBus(int sdaPin, int sclPin, uint32_t freqHz,
                                              uint8_t i2cAddr, uint8_t rotation) {
    configure(sdaPin, sclPin, i2cAddr, rotation);
    freqHz_ = freqHz;
    sharedBus_ = true;
}

bool Glass2DisplayAdapter::begin() {
    // Probe I2C address first so missing hardware stays safely disabled
    ready_ = false;
    if (!sharedBus_ && !Wire.begin(sdaPin_, sclPin_, freqHz_)) return false;
    Wire.beginTransmission(i2cAddr_);
    if (Wire.endTransmission() != 0) return false;

    // Wire uses I2C port 0. Keep the driver on the bus and address just probed.
    if (!glass2_.init(sdaPin_, sclPin_, freqHz_, 0, i2cAddr_)) return false;
    glass2_.setRotation(rotation_);
    // Older M5GFX Glass2 drivers use rotation 1 as the landscape origin.
    if (glass2_.width() != width()) {
        glass2_.setRotation((rotation_ & 4) | ((rotation_ + 1) & 3));
    }
    canvas_.setColorDepth(1);
    if (!canvas_.createSprite(width(), height())) return false;
    canvas_.fillScreen(TFT_BLACK);
    canvas_.pushSprite(0, 0);
    std::memcpy(lastFrame_, canvas_.getBuffer(), sizeof(lastFrame_));
    lastPushMs_ = millis();
    ready_ = true;
    return true;
}

void Glass2DisplayAdapter::clear() {
    if (!ready_) return;
    canvas_.fillScreen(TFT_BLACK);
}

void Glass2DisplayAdapter::fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool lit) {
    if (!ready_) return;
    canvas_.fillRoundRect(x, y, w, h, r, lit ? TFT_WHITE : TFT_BLACK);
}

void Glass2DisplayAdapter::fillCircle(int16_t x, int16_t y, int16_t r, bool lit) {
    if (!ready_) return;
    canvas_.fillCircle(x, y, r, lit ? TFT_WHITE : TFT_BLACK);
}

void Glass2DisplayAdapter::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool lit) {
    if (!ready_) return;
    canvas_.drawLine(x0, y0, x1, y1, lit ? TFT_WHITE : TFT_BLACK);
}

void Glass2DisplayAdapter::drawText(int16_t x, int16_t y, const char* text, bool lit) {
    if (!ready_ || !text) return;
    canvas_.setTextColor(lit ? TFT_WHITE : TFT_BLACK);
    canvas_.drawString(text, x, y);
}

void Glass2DisplayAdapter::drawTextBlock(const char* text) {
    if (!ready_ || !text) return;
    const auto* previousFont = canvas_.getFont();
    canvas_.setCursor(0, 0, &lgfx::fonts::lgfxJapanGothic_16);
    canvas_.setTextSize(1);
    canvas_.setTextColor(TFT_WHITE);
    canvas_.setTextWrap(true, false);
    canvas_.print(text);
    canvas_.setFont(previousFont);
}

void Glass2DisplayAdapter::drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t* pixels) {
    if (!ready_ || !pixels) return;
    canvas_.drawBitmap(x, y, pixels, w, h, TFT_WHITE);
}

void Glass2DisplayAdapter::flush() {
    if (!ready_) return;
    // A full identical frame occupies the shared servo bus for over a motion tick.
    const void* pixels = canvas_.getBuffer();
    const uint32_t now = millis();
    if (now - lastPushMs_ < 2000 && std::memcmp(lastFrame_, pixels, sizeof(lastFrame_)) == 0) return;
    canvas_.pushSprite(0, 0);
    std::memcpy(lastFrame_, pixels, sizeof(lastFrame_));
    lastPushMs_ = now;
}

}  // namespace yadokaribot
