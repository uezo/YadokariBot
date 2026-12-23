#pragma once

#include "DisplayAdapter.h"
#include "Defaults.h"

#include <M5UnitGLASS2.h>
#include <M5GFX.h>
#include <Wire.h>
#include <cstdint>

namespace yadokaribot {

class Glass2DisplayAdapter : public DisplayAdapter {
public:
    explicit Glass2DisplayAdapter(int sdaPin = defaults::kI2cSdaPin,
                                  int sclPin = defaults::kI2cSclPin,
                                  uint8_t i2cAddr = defaults::kGlass2I2cAddr,
                                  uint8_t rotation = defaults::kGlass2Rotation);

    // Select the bus and address before the first begin(). M5GFX retains its panel.
    void configure(int sdaPin, int sclPin, uint8_t i2cAddr = defaults::kGlass2I2cAddr,
                   uint8_t rotation = defaults::kGlass2Rotation);
    // The owner starts Wire before begin(). M5GFX needs the same pins and clock.
    void configureSharedBus(int sdaPin, int sclPin, uint32_t freqHz, uint8_t i2cAddr, uint8_t rotation);

    bool begin() override;
    bool isReady() const override { return ready_; }
    int16_t width() const override { return (rotation_ & 1) ? 64 : 128; }
    int16_t height() const override { return (rotation_ & 1) ? 128 : 64; }

    void clear() override;
    void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool lit) override;
    void fillCircle(int16_t x, int16_t y, int16_t r, bool lit) override;
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool lit) override;
    void drawText(int16_t x, int16_t y, const char* text, bool lit) override;
    void drawTextBlock(const char* text) override;
    void drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t* pixels) override;
    void flush() override;

private:
    int sdaPin_;
    int sclPin_;
    uint8_t i2cAddr_;
    uint8_t rotation_;
    uint32_t freqHz_ = defaults::kI2cFreqHz;
    bool sharedBus_ = false;
    bool ready_ = false;

    M5UnitGLASS2 glass2_;
    M5Canvas canvas_;
    uint8_t lastFrame_[128 * 64 / 8] = {};  // 1-bit sprite
    uint32_t lastPushMs_ = 0;
};

}  // namespace yadokaribot
