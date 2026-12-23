#pragma once

#include <cstdint>

// Values shared by standalone modules and the standard robot configuration.
// Runtime settings are always passed explicitly by the caller.
namespace yadokaribot::defaults {

inline constexpr int kI2cSdaPin = 2;
inline constexpr int kI2cSclPin = 1;
inline constexpr uint32_t kI2cFreqHz = 400000;
inline constexpr uint8_t kServoI2cAddr = 0x25;
inline constexpr float kServoMinDeg = 35.0f;
inline constexpr float kServoMaxDeg = 145.0f;
inline constexpr float kServoNeutralDeg = 90.0f;
inline constexpr uint8_t kGlass2I2cAddr = 0x3C;
inline constexpr uint8_t kGlass2Rotation = 2;

inline constexpr uint32_t kManualTimeoutMs = 3000;
inline constexpr uint32_t kConversationMoveTimeoutMs = 10000;
inline constexpr uint32_t kMotionUpdateIntervalMs = 20;
inline constexpr uint16_t kMinWalkCycleMs = 1680;
inline constexpr uint16_t kMinTurnCycleMs = 1720;

inline constexpr float kPostureFlippedZThreshold = -0.60f;
inline constexpr float kPostureUprightZThreshold = 0.45f;
inline constexpr uint32_t kPostureFlipHoldMs = 350;
inline constexpr float kPostureShakeThresholdG = 2.2f;

inline constexpr uint32_t kMicSampleRate = 16000;
inline constexpr uint8_t kMicMagnification = 16;
inline constexpr uint16_t kMicFrameSamples = 512;
inline constexpr bool kMicDefaultMuted = true;
inline constexpr uint8_t kSpeakerVolume = 100;

}  // namespace yadokaribot::defaults
