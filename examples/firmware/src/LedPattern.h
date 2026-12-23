#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

namespace ledstrip {

constexpr size_t kCount = 15;
struct Color { uint8_t r, g, b; };
using Frame = std::array<Color, kCount>;

// Keep brightness modest on the supply shared with the four servos.
constexpr Color kPalette[] = {
    {0, 0, 0}, {24, 24, 24}, {32, 0, 0}, {32, 8, 0}, {30, 22, 0},
    {0, 32, 3}, {0, 24, 32}, {0, 3, 32}, {18, 0, 32}, {32, 0, 12}
};

// Smoothly interpolate random targets. Sampling by time keeps the flame
// continuous even when a busy loop skips a frame, without a shared RNG.
inline float candleNoise(uint32_t ms, uint32_t interval, uint32_t seed) {
    const auto sample = [](uint32_t x) {
        x = (x ^ (x >> 16)) * 0x7feb352du;
        x = (x ^ (x >> 15)) * 0x846ca68bu;
        return (x >> 24) / 255.0f;
    };
    const uint32_t step = ms / interval + seed * 0x9e3779b9u;
    const float t = float(ms % interval) / interval;
    const float blend = t * t * (3 - 2 * t);
    return sample(step) * (1 - blend) + sample(step + 1) * blend;
}

struct Pattern {
    enum class Mode { Off, Manual, Gaming, Comet, Breathe, Candle };
    Mode mode = Mode::Off;
    std::array<uint8_t, kCount> pixels{};

private:
    struct Preset {
        Mode mode;
        const char* ble;
        const char* tag;
    };
    static constexpr Preset presets[] = {
        {Mode::Off, "OFF", "off"},
        {Mode::Gaming, "GAMING", "gaming"},
        {Mode::Comet, "COMET", "comet"},
        {Mode::Breathe, "BREATHE", "breathe"},
        {Mode::Candle, "CANDLE", "candle"},
    };

    bool parsePixels(std::string_view value) {
        if (value.size() != kCount || value.find_first_not_of("0123456789") != value.npos) return false;
        for (size_t i = 0; i < kCount; ++i) pixels[i] = value[i] - '0';
        mode = Mode::Manual;
        return true;
    }

public:
    // A complete manual pattern fits in a single 19-byte BLE write including "PIX ".
    bool parse(std::string_view value) {
        for (const auto& preset : presets) {
            if (value == preset.ble) {
                mode = preset.mode;
                return true;
            }
        }
        return parsePixels(value);
    }

    bool parseTag(std::string_view attribute, std::string_view value) {
        if (attribute == "pixels") return parsePixels(value);
        if (attribute != "name") return false;
        for (const auto& preset : presets) {
            if (value == preset.tag) {
                mode = preset.mode;
                return true;
            }
        }
        return false;
    }

    std::string bleCommand() const {
        std::string command = "PIX ";
        for (const auto& preset : presets) {
            if (mode == preset.mode) return command + preset.ble;
        }
        for (uint8_t index : pixels) command += static_cast<char>('0' + index);
        return command;
    }

    Frame render(uint32_t elapsedMs) const {
        Frame frame{};
        switch (mode) {
            case Mode::Off: break;
            case Mode::Manual:
                for (size_t i = 0; i < kCount; ++i) frame[i] = kPalette[pixels[i]];
                break;
            case Mode::Gaming: {
                // One complete rainbow sweeps from LED 1 to LED 15 every 480 ms.
                const uint32_t shift = (elapsedMs % 480) * 96 / 480;
                for (size_t i = 0; i < kCount; ++i) {
                    const uint8_t hue = (i * 96 / kCount + 96 - shift) % 96;
                    const uint8_t up = hue % 32, down = 32 - up;
                    if (hue < 32) frame[i] = {down, up, 0};
                    else if (hue < 64) frame[i] = {0, down, up};
                    else frame[i] = {up, 0, down};
                }
                break;
            }
            case Mode::Comet: {
                constexpr Color tail[] = {
                    {12, 30, 32}, {0, 18, 30}, {0, 8, 22}, {0, 3, 13}, {0, 1, 6}, {0, 0, 2}
                };
                const size_t head = elapsedMs / 65 % kCount;
                for (size_t i = 0; i < std::size(tail); ++i) frame[(head + kCount - i) % kCount] = tail[i];
                break;
            }
            case Mode::Breathe: {
                const float phase = (elapsedMs % 3200) * (6.2831853f / 3200);
                const auto glow = static_cast<uint8_t>(17 + 15 * std::cos(phase));
                frame.fill({glow, static_cast<uint8_t>(glow / 3), static_cast<uint8_t>(glow / 8)});
                break;
            }
            case Mode::Candle: {
                // Shared swells, with smaller independent flickers at each LED.
                const float glow = 8 + 10 * candleNoise(elapsedMs, 470, 1)
                                     + 6 * candleNoise(elapsedMs, 135, 2);
                for (size_t i = 0; i < kCount; ++i) {
                    const float flicker = candleNoise(elapsedMs, 95 + 11 * (i % 5), i + 3);
                    const auto r = static_cast<uint8_t>(glow + 8 * flicker);
                    // Shift from deep amber to warm yellow as the flame brightens.
                    frame[i] = {r, static_cast<uint8_t>(2 + r * r / 88), static_cast<uint8_t>(r / 15)};
                }
                break;
            }
        }
        return frame;
    }
};

}  // namespace ledstrip
