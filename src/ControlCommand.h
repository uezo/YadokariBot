#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace yadokaribot {

enum class ControlAction : uint8_t {
    None = 0,
    Move,
    StandNeutral,
    Crouch,
    Dance,
    Wiggle,
    ToggleAutonomous,
    UnmuteMic,
    MuteMic,
    ToggleMicMute,
    SetFace,
    SetWifiConfig,
    SetWsConfig,
    SetPose,
    SetVolume,
    StartPushToTalk,
    EndPushToTalk,
    CancelPushToTalk
};

struct ControlCommand {
    // Payload lengths in bytes, excluding the terminating NUL.
    static constexpr std::size_t kMaxSsidBytes = 32;  // ESP32 Wi-Fi limit
    static constexpr std::size_t kMaxPasswordBytes = 63;
    static constexpr std::size_t kMaxWsFieldBytes = 127;

    ControlAction action = ControlAction::None;
    float vx = 0.0f;         // -1.0 (back) .. +1.0 (forward)
    float omega = 0.0f;      // -1.0 (left) .. +1.0 (right)
    float intensity = 1.0f;  // 0.0 .. 1.0
    char arg1[kMaxWsFieldBytes + 1] = "";  // Pose or face name, Wi-Fi SSID, or bare WS host
    char arg2[kMaxWsFieldBytes + 1] = "";  // Wi-Fi pass or WS path
    uint16_t port = 443;     // WS port
    uint8_t speakerVolume = 0;  // M5Unified master volume (0..255)
    std::optional<bool> wsUseSsl;  // Empty when the input left TLS unspecified.
};

using ControlCallback = void (*)(const ControlCommand& cmd);

}  // namespace yadokaribot
