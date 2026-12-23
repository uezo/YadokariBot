#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace yadokaribot::blevolume {

// Keep 100% at the original master volume, even though M5Unified accepts up to 255.
constexpr uint8_t kFullScale = 200;

constexpr uint8_t percent(uint8_t volume) {
    return volume >= kFullScale ? 100 : (volume * 100 + kFullScale / 2) / kFullScale;
}

// Called from the BLE task. Parse at most three digits without libc conversion.
inline std::optional<uint8_t> parse(std::string_view command) {
    if (command.size() < 5 || command.size() > 7) return std::nullopt;
    if (command.substr(0, 4) != "VOL " && command.substr(0, 4) != "vol ") return std::nullopt;
    unsigned value = 0;
    for (char c : command.substr(4)) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + (c - '0');
    }
    if (value > 100) return std::nullopt;
    return static_cast<uint8_t>(value * kFullScale / 100);
}

}  // namespace yadokaribot::blevolume
