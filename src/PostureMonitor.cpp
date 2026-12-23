#include "PostureMonitor.h"

#include <M5Unified.h>
#include <algorithm>
#include <cmath>

namespace yadokaribot {

namespace {
constexpr uint32_t kPairTimeoutMs = 200;
constexpr uint32_t kSettleMs = 500;
constexpr uint32_t kCandidateMs = 1600;
constexpr uint32_t kStillMs = 3000;
constexpr uint32_t kMaxHoldWithoutEvidenceMs = 2000 + kSettleMs + kStillMs;
constexpr uint8_t kWindowIntervals = 5;  // 200 ms at 25 Hz
constexpr float kLiftG = 0.06f, kLiftDps = 12.0f;
constexpr float kSwayG = 0.006f, kSwayDps = 0.8f;
constexpr float kImpactDeltaG = 0.45f;
constexpr uint32_t kRestValidMs = 700;
constexpr float kRestG = 0.018f, kRestDps = 3.0f;
constexpr float kRiseG = 0.05f, kPeakRiseG = 0.10f;
}

float PostureMonitor::HandMotion::Vector::distance(const Vector& other) const {
    const float dx = x - other.x, dy = y - other.y, dz = z - other.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

float PostureMonitor::HandMotion::Vector::dot(const Vector& other) const {
    return x * other.x + y * other.y + z * other.z;
}

void PostureMonitor::HandMotion::observe(uint32_t nowMs, Vector accel, Vector gyro) {
    // Catch the upward impulse before the hand settles. Require two samples
    // so a single knock cannot trigger a lift. A preceding drop disarms it.
    if (rest.valid) {
        const float norm = std::sqrt(rest.gravity.dot(rest.gravity));
        const float rise = accel.dot(rest.gravity) / norm - norm;
        if (nowMs - rest.atMs > kRestValidMs || rise < -kPeakRiseG) {
            rest = {};
        } else if (rise >= kRiseG && rest.previousRise >= kRiseG &&
                   std::max(rise, rest.previousRise) >= kPeakRiseG) {
            lifted = true;
            rest = {};
        } else {
            rest.previousRise = rise;
        }
    }

    // Measure changes from a local reference so a fixed tilt or gyro bias cannot sustain a hold.
    if (!window.samples) {
        window = {accel, gyro, 0, 0, 1};
        return;
    }
    window.peakG = std::max(window.peakG, accel.distance(window.accel));
    window.peakDps = std::max(window.peakDps, gyro.distance(window.gyro));
    const bool lift = window.peakG >= kLiftG || window.peakDps >= kLiftDps;
    const bool sway = window.peakG >= kSwayG && window.peakDps >= kSwayDps;
    // A change of grip or intermittent sway can sustain a hold. Starting
    // another gesture still requires three consecutive gentle windows.
    if (state == Held && (lift || sway)) lastMotionMs = nowMs;
    // A change of support can come just before a scheduled gesture. Invalidate
    // the preceding gentle sway immediately, even partway through this window.
    if (lift) matches = 0;
    if (++window.samples <= kWindowIntervals) return;

    if (state == Idle && window.peakG < kRestG && window.peakDps < kRestDps) {
        rest = {accel, nowMs, 0, true};
    }
    window = {accel, gyro, 0, 0, 1};  // Include the transition across the window boundary.
    if (lift && state != Held) {
        state = LiftCandidate;
        lastMotionMs = nowMs;
    }
    if (state == Idle || lift) return;
    if (!sway) {
        matches = 0;
        return;
    }
    if (matches < kConfirmWindows) ++matches;
    if (matches == kConfirmWindows) {
        state = Held;
        rest = {};
        lastMotionMs = nowMs;
    }
}

void PostureMonitor::configure(float flippedZThreshold,
                               float uprightZThreshold,
                               uint32_t flipHoldMs,
                               float shakeThresholdG) {
    flippedZThreshold_ = flippedZThreshold;
    uprightZThreshold_ = uprightZThreshold;
    flipHoldMs_ = flipHoldMs;
    shakeThresholdG_ = shakeThresholdG;
}

bool PostureMonitor::begin() {
    if (!M5.Imu.isEnabled()) {
        // Fallback for AtomS3R / AtomS3R Cam internal I2C bus (SDA=45, SCL=0 on I2C_NUM_1)
        M5.In_I2C.begin(I2C_NUM_1, 45, 0);
        M5.Imu.begin(&M5.In_I2C, M5.getBoard());
    }
    enabled_ = M5.Imu.isEnabled();
    flipped_ = false;
    flipDetectStartMs_ = 0;
    uprightDetectStartMs_ = 0;
    lastShakeMs_ = 0;
    lastSampleMs_ = 0;
    lastGyroMs_ = 0;
    gyroZDeg_ = 0.0f;
    angularSpeedDps_ = 0.0f;
    hand_ = {};
    lastPairMs_ = 0;
    motorGrace_ = false;
    impactDetected_ = false;
    return enabled_;
}

void PostureMonitor::emit(PostureEvent event) {
    if (internalCallback_) internalCallback_(event);
    if (auto cb = callback_.load()) cb(event);
}

void PostureMonitor::simulateEvent(PostureEvent event) {
    if (event == PostureEvent::Flipped) {
        flipped_ = true;
        hand_ = {};
    } else if (event == PostureEvent::Upright || event == PostureEvent::Landed) {
        flipped_ = false;
    }
    emit(event);
}

void PostureMonitor::update(uint32_t nowMs, bool selfMotion) {
    hand_.lifted = false;
    impactDetected_ = false;
    if (!enabled_) return;
    if (selfMotion) {
        lastSelfMotionMs_ = nowMs;
        motorGrace_ = true;
        hand_.window = {};
        hand_.matches = 0;
        if (!isHeld()) hand_ = {};
    }
    // Allow time to confirm a hold again after the motors settle. Long moves cannot extend it.
    const uint32_t sinceMotor = nowMs - lastSelfMotionMs_;
    if (sinceMotor >= kSettleMs + kStillMs) motorGrace_ = false;
    const uint32_t timeout = !isHeld() ? kCandidateMs :
                             motorGrace_ ? kMaxHoldWithoutEvidenceMs : kStillMs;
    if (nowMs - lastPairMs_ >= kPairTimeoutMs ||
        (hand_.state != HandMotion::Idle && nowMs - hand_.lastMotionMs >= timeout)) {
        hand_ = {};
    }
    if (nowMs - lastSampleMs_ < 40) return;  // 25 Hz
    lastSampleMs_ = nowMs;

    const auto sensors = M5.Imu.update();
    if (!sensors) return;
    const auto data = M5.Imu.getImuData();
    const bool gyro = sensors & M5.Imu.sensor_mask_gyro;
    if (gyro) {
        const uint32_t elapsed = nowMs - lastGyroMs_;
        if (lastGyroMs_ != 0 && elapsed <= 120) {
            gyroZDeg_ += (gyroZDps_ + data.gyro.z) * 0.0005f * elapsed;
        }
        lastGyroMs_ = nowMs;
        gyroZDps_ = data.gyro.z;
    }
    if (!(sensors & M5.Imu.sensor_mask_accel)) return;
    ax_ = data.accel.x;
    ay_ = data.accel.y;
    az_ = data.accel.z;
    const float mag = std::sqrt(ax_ * ax_ + ay_ * ay_ + az_ * az_);
    if (nowMs - lastPairMs_ > 80) hand_.rest.previousRise = 0;
    if (gyro) {
        lastPairMs_ = nowMs;
        const HandMotion::Vector rate{data.gyro.x, data.gyro.y, data.gyro.z};
        angularSpeedDps_ = std::sqrt(rate.dot(rate));
    }
    const bool observing = gyro && (!motorGrace_ || sinceMotor >= kSettleMs);
    impactDetected_ = std::abs(mag - 1.0f) >= kImpactDeltaG;
    if (flipped_ || az_ < flippedZThreshold_) {
        hand_ = {};
    } else if (impactDetected_) {
        // A jolt can mean a re-grip as well as a landing. Suppress the next
        // gesture immediately, then let sustained stillness end the hold.
        if (isHeld()) {
            hand_.window = {};
            hand_.matches = 0;
            if (observing) hand_.lastMotionMs = nowMs;
        } else {
            hand_ = {};
        }
    } else if (observing) {
        hand_.observe(nowMs, {ax_, ay_, az_}, {data.gyro.x, data.gyro.y, data.gyro.z});
    }

    // Flip detection (with hold hysteresis)
    if (!flipped_) {
        if (az_ < flippedZThreshold_) {
            if (flipDetectStartMs_ == 0) {
                flipDetectStartMs_ = nowMs;
            } else if (nowMs - flipDetectStartMs_ >= flipHoldMs_) {
                flipped_ = true;
                flipDetectStartMs_ = 0;
                uprightDetectStartMs_ = 0;
                emit(PostureEvent::Flipped);
            }
        } else {
            flipDetectStartMs_ = 0;
        }
    } else {
        if (az_ > uprightZThreshold_) {
            if (uprightDetectStartMs_ == 0) {
                uprightDetectStartMs_ = nowMs;
            } else if (nowMs - uprightDetectStartMs_ >= flipHoldMs_) {
                flipped_ = false;
                uprightDetectStartMs_ = 0;
                flipDetectStartMs_ = 0;
                emit(PostureEvent::Upright);
            }
        } else {
            uprightDetectStartMs_ = 0;
        }
    }

    // Shake detection (with cooldown)
    if (mag > shakeThresholdG_ && (nowMs - lastShakeMs_ > 1500)) {
        lastShakeMs_ = nowMs;
        emit(PostureEvent::Shaken);
    }
}

}  // namespace yadokaribot
