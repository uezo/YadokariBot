#pragma once

#include "Defaults.h"
#include "LegTrim.h"

#include <cstdint>

namespace yadokaribot {

// Application-level setup. Each caller passes the values needed by its modules.
struct Config {
    // Keep existing names for applications that reference the constants.
    static constexpr uint32_t kDefaultConversationMoveTimeoutMs = defaults::kConversationMoveTimeoutMs;
    static constexpr uint8_t kDefaultSpeakerVolume = defaults::kSpeakerVolume;

    // Grove I2C pins (AtomS3 / AtomS3R / AtomS3R Cam default)
    int i2cSdaPin = defaults::kI2cSdaPin;
    int i2cSclPin = defaults::kI2cSclPin;
    uint32_t i2cFreqHz = defaults::kI2cFreqHz;

    // Unit 8Servos2-I2C (U222)
    uint8_t servoI2cAddr = defaults::kServoI2cAddr;
    float servoMinDeg = defaults::kServoMinDeg;
    float servoMaxDeg = defaults::kServoMaxDeg;
    float servoNeutralDeg = defaults::kServoNeutralDeg;
    // Per-channel direction invert (CH0=FL, CH1=FR, CH2=RL, CH3=RR)
    // All 4 legs mounted forward-facing (left/right mirrored) -> no extra invert needed
    bool servoInvert[4] = {false, false, false, false};

    // Unit Glass2 (128x64 transparent OLED; rotation=2 for upside-down mount)
    uint8_t glass2I2cAddr = defaults::kGlass2I2cAddr;
    uint8_t glass2Rotation = defaults::kGlass2Rotation;

    // Motion & behavior (default idle is still to preserve servo life)
    bool autonomousEnabled = false;
    uint32_t manualTimeoutMs = defaults::kManualTimeoutMs;
    // Forward, backward and turns requested by the conversation. Zero restores the default.
    uint32_t conversationMoveTimeoutMs = kDefaultConversationMoveTimeoutMs;
    uint32_t motionUpdateIntervalMs = defaults::kMotionUpdateIntervalMs;
    // Shortest four-leg cycle. Raising the minimum limits the top speed only.
    // Rounded up to 20 ms frames, with floors of 1000 ms and 1200 ms respectively.
    uint16_t minWalkCycleMs = defaults::kMinWalkCycleMs;  // Forward / backward
    uint16_t minTurnCycleMs = defaults::kMinTurnCycleMs;  // Left / right pivot

    // Posture monitor (IMU)
    float postureFlippedZThreshold = defaults::kPostureFlippedZThreshold;
    float postureUprightZThreshold = defaults::kPostureUprightZThreshold;
    uint32_t postureFlipHoldMs = defaults::kPostureFlipHoldMs;
    float postureShakeThresholdG = defaults::kPostureShakeThresholdG;

    // The application registers and names its BLE controller before bot.begin().
    bool bleEnabled = true;
    char bleDeviceName[32] = "YadokariBot";

    // Audio (Atomic Echo Base / M5.Mic & M5.Speaker)
    bool micDefaultMuted = defaults::kMicDefaultMuted;
    uint32_t micSampleRate = defaults::kMicSampleRate;
    uint8_t micMagnification = defaults::kMicMagnification;
    uint16_t micFrameSamples = defaults::kMicFrameSamples;
    uint8_t speakerVolume = kDefaultSpeakerVolume;  // Startup volume (0..255). Read speaker.volume() at runtime.

    // Optional online AIAvatarKit settings (leave empty for offline-only mode)
    char wifiSsid[64] = "";
    char wifiPass[64] = "";
    char wsHost[128] = "";
    uint16_t wsPort = 443;
    char wsPath[128] = "/ws";
    bool wsUseSsl = true;  // The transport uses this value on every port.
    char userId[64] = "yadokari";

    bool debugLog = true;

    // CH0..3 (FL, FR, RL, RR). Positive opens the leg, negative closes it, before servoInvert.
    LegTrim legTrimDeg{};
};

}  // namespace yadokaribot
