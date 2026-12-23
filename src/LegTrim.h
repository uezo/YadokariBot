#pragma once

#include <array>
#include <cstdint>

namespace yadokaribot {

// FL, FR, RL, RR. Positive splay opens a leg toward its end of the body.
inline constexpr int kSplaySign[] = {-1, 1, 1, -1};
using LegTrim = std::array<int8_t, 4>;
inline constexpr int kMaxLegTrimDeg = 15;

constexpr bool validLegTrim(const LegTrim& values) {
    for (int deg : values) {
        if (deg < -kMaxLegTrimDeg || deg > kMaxLegTrimDeg) return false;
    }
    return true;
}

}  // namespace yadokaribot
