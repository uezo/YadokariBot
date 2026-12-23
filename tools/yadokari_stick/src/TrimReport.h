#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace stick {

struct TrimReport {
    char status{};
    int8_t values[4]{};  // FL, FR, RL, RR
    bool usb{};
};

// TX notifications are byte spans, without a terminating NUL. USB updates
// carry the same values, but cannot acknowledge a request from this Stick.
inline std::optional<TrimReport> decodeTrim(const char* data, size_t size) {
    if (!data || (size != 18 && size != 19)) return {};
    std::string_view frame(data, size);
    const bool usb = frame.front() == 'U';
    if (usb) frame.remove_prefix(1);
    if (frame.size() != 18 || frame.substr(0, 5) != "TRIM " ||
        std::string_view("SDEBUI").find(frame[5]) == frame.npos) return {};

    TrimReport report{frame[5], {}, usb};
    frame.remove_prefix(6);
    for (auto& value : report.values) {
        if ((frame[0] != '+' && frame[0] != '-') ||
            frame[1] < '0' || frame[1] > '9' || frame[2] < '0' || frame[2] > '9') return {};
        const int degrees = 10 * (frame[1] - '0') + (frame[2] - '0');
        if (degrees > 15) return {};
        value = static_cast<int8_t>(frame[0] == '-' ? -degrees : degrees);
        frame.remove_prefix(3);
    }
    return report;
}

}  // namespace stick
