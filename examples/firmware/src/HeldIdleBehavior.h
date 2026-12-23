#pragma once

#include <FaceController.h>
#include <MotionController.h>
#include <PostureMonitor.h>
#include <cmath>
#include <optional>
#include <random>

// The application owns the choice and timing of idle reactions.
class HeldIdleBehavior {
public:
    bool enabled = true;
    uint32_t sleepDelayMs = 60000;

    bool isSleepy() const { return sleepPose_.has_value(); }

    // Return only newly accepted automatic gestures for the application's log.
    std::optional<yadokaribot::SmallGesture> update(
            uint32_t nowMs, const yadokaribot::PostureMonitor& posture, bool available,
            yadokaribot::MotionController& motion, yadokaribot::FaceController& face) {
        using namespace yadokaribot;
        const bool held = enabled && posture.isHeld();
        const bool blocked = !enabled || !available || posture.isFlipped() || posture.impactDetected();
        // Check before the playing_ guard so even a mid-breath tilt can wake us.
        const bool wake = held && sleepPose_ &&
                          (posture.impactDetected() || sleepPose_->disturbed(posture));
        if (!held || blocked || wake) {
            if (playing_) motion.cancelSmallGesture();
            if (awakeSinceMs_ || blocked) face.clearExpression(ExpressionSource::Idle);
            playing_ = false;
            if (!held || wake) sleepPose_.reset();
            if (!held) awakeSinceMs_.reset();
            if (wake) awakeSinceMs_ = nowMs;
            // The face can react during the lift, before the hand settles.
            if (!blocked && posture.justLifted() && motion.isIdle()) {
                face.setExpression(Expression::Surprised, ExpressionSource::Idle, 500);
            }
            return std::nullopt;
        }

        if (playing_ && motion.isSmallGestureActive()) return std::nullopt;
        playing_ = false;
        if (!motion.isIdle()) {
            face.clearExpression(ExpressionSource::Idle);
            return std::nullopt;
        }
        // Motor settling and fresh sway already provide a pause between gestures.
        if (!posture.hasRecentHandMotion()) return std::nullopt;

        const bool sleepy = isSleepy() || (awakeSinceMs_ && nowMs - *awakeSinceMs_ >= sleepDelayMs);
        SmallGesture gesture = SmallGesture::Fidget;
        if (!awakeSinceMs_) {
            // Seeding every gesture from regularly spaced ticks repeats the same choices.
            random_.seed(nowMs);
        } else if (sleepy) {
            gesture = random_() % 6 == 0 ? SmallGesture::Twitch : SmallGesture::Breathe;
        } else {
            const auto choice = random_() % 4;
            if (choice == 0) gesture = SmallGesture::Stretch;
            if (choice == 1) gesture = SmallGesture::Tuck;
        }
        if (!motion.startSmallGesture(gesture, random_() % 2)) return std::nullopt;

        if (!awakeSinceMs_) awakeSinceMs_ = nowMs;
        if (sleepy) {
            if (!sleepPose_) sleepPose_.emplace(posture);
            face.setExpression(Expression::Sleepy, ExpressionSource::Idle);
        }
        playing_ = true;
        return gesture;
    }

private:
    // Keep the gravity direction at sleep onset across successive breaths.
    struct SleepPose {
        explicit SleepPose(const yadokaribot::PostureMonitor& posture)
            : x(posture.ax()), y(posture.ay()), z(posture.az()), sampleMs(posture.motionSampleMs()) {}

        bool disturbed(const yadokaribot::PostureMonitor& posture) {
            const uint32_t elapsed = posture.motionSampleMs() - sampleMs;
            if (!elapsed) return false;
            sampleMs = posture.motionSampleMs();
            const float ax = posture.ax(), ay = posture.ay(), az = posture.az();
            const float g = std::sqrt(ax * ax + ay * ay + az * az);
            constexpr float cos30 = 0.8660254f;
            const bool tilted = x * ax + y * ay + z * az <= cos30 * g * std::sqrt(x * x + y * y + z * z);
            const bool moved = tilted || std::abs(g - 1.0f) >= 0.20f || posture.angularSpeedDps() >= 90.0f;
            // Ignore isolated spikes and stale readings at the 25 Hz sample rate.
            const bool confirmed = moved && previousMoved && elapsed <= 80;
            previousMoved = moved;
            return confirmed;
        }

        float x, y, z;
        uint32_t sampleMs;
        bool previousMoved = false;
    };
    std::optional<SleepPose> sleepPose_;
    std::optional<uint32_t> awakeSinceMs_;
    std::minstd_rand random_;
    bool playing_ = false;  // Only cancel our own gestures, leaving USB previews alone.
};
