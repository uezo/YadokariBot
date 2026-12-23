#pragma once

#include <cstddef>
#include <cstdint>

namespace stick {

enum class MicState : uint8_t { Unavailable, Muted, On, Pending };

// The robot reports 1 for both fixed ON and active PTT. An empty
// characteristic means audio was not initialized.
inline MicState decodeMic(const uint8_t* value, size_t size) {
    if (!value || size != 1 || *value > 1) return MicState::Unavailable;
    return *value ? MicState::On : MicState::Muted;
}

}  // namespace stick
