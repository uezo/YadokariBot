#pragma once

#include "Defaults.h"

#include <atomic>
#include <cstdint>

namespace yadokaribot {

enum class PostureEvent : uint8_t {
    Upright = 0,
    Flipped,
    PickedUp,
    Shaken,
    Landed
};

using PostureCallback = void (*)(PostureEvent event);

class PostureMonitor {
public:
    PostureMonitor() = default;

    void configure(float flippedZThreshold,
                   float uprightZThreshold,
                   uint32_t flipHoldMs,
                   float shakeThresholdG);

    bool begin();
    // Self-generated movement suspends hand detection but not flip or shake detection.
    void update(uint32_t nowMs, bool selfMotion = false);

    bool isEnabled() const { return enabled_; }
    bool isFlipped() const { return flipped_; }
    // The estimate survives a brief gesture. Require fresh evidence before another.
    bool isHeld() const { return hand_.state == HandMotion::Held; }
    bool hasRecentHandMotion() const { return hand_.matches == HandMotion::kConfirmWindows; }
    // One-update signals. A sudden lift from rest can precede a confirmed hold.
    bool justLifted() const { return hand_.lifted; }
    bool impactDetected() const { return impactDetected_; }

    // Shares one application callback with bot.onPostureEvent(). The bot
    // handles each event first. Passing nullptr clears only the application hook.
    void onEvent(PostureCallback cb) { callback_.store(cb); }

    // Last read acceleration in G
    float ax() const { return ax_; }
    float ay() const { return ay_; }
    float az() const { return az_; }
    // Last paired IMU sample, including readings during servo motion.
    uint32_t motionSampleMs() const { return lastPairMs_; }
    float angularSpeedDps() const { return angularSpeedDps_; }
    // Integrated body Z rotation in degrees, for comparing the start and end of a short pivot.
    float gyroZDeg() const { return gyroZDeg_; }

    // Manual trigger for testing without IMU or physical flip
    void simulateEvent(PostureEvent event);

private:
    friend class YadokariBot;
    void setInternalEventHandler(PostureCallback cb) { internalCallback_ = cb; }
    void emit(PostureEvent event);

    struct HandMotion {
        enum State { Idle, LiftCandidate, Held } state = Idle;
        static constexpr uint8_t kConfirmWindows = 3;
        struct Vector {
            float x, y, z;
            float distance(const Vector& other) const;
            float dot(const Vector& other) const;
        };
        void observe(uint32_t nowMs, Vector accel, Vector gyro);
        // A recent rest sample supplies the up direction even on a tilted surface.
        struct Rest {
            Vector gravity;
            uint32_t atMs;
            float previousRise;
            bool valid;
        } rest{};
        bool lifted = false;
        uint32_t lastMotionMs = 0;
        uint8_t matches = 0;
        struct Window {
            Vector accel, gyro;
            float peakG, peakDps;
            uint8_t samples;
        } window{};
    } hand_;
    uint32_t lastPairMs_ = 0;
    uint32_t lastSelfMotionMs_ = 0;
    bool motorGrace_ = false;
    bool impactDetected_ = false;

    bool enabled_ = false;
    bool flipped_ = false;

    float flippedZThreshold_ = defaults::kPostureFlippedZThreshold;
    float uprightZThreshold_ = defaults::kPostureUprightZThreshold;
    uint32_t flipHoldMs_ = defaults::kPostureFlipHoldMs;
    float shakeThresholdG_ = defaults::kPostureShakeThresholdG;

    uint32_t flipDetectStartMs_ = 0;
    uint32_t uprightDetectStartMs_ = 0;
    uint32_t lastShakeMs_ = 0;
    uint32_t lastSampleMs_ = 0;

    float ax_ = 0.0f;
    float ay_ = 0.0f;
    float az_ = 1.0f;
    float angularSpeedDps_ = 0.0f;
    uint32_t lastGyroMs_ = 0;
    float gyroZDps_ = 0.0f;
    float gyroZDeg_ = 0.0f;

    PostureCallback internalCallback_ = nullptr;
    std::atomic<PostureCallback> callback_{nullptr};
};

}  // namespace yadokaribot
