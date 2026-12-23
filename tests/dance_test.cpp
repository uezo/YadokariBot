// c++ -std=c++17 -Itests/host -Isrc tests/dance_test.cpp src/MotionController.cpp src/CrawlGait.cpp -o /tmp/dance_test
#include "MotionController.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

using namespace yadokaribot;

static uint32_t clockMs = 0;
unsigned long millis() { return clockMs; }

using Pose = std::array<int, 4>;

struct Body : BodyAdapter {
    Pose angles = {90, 90, 90, 90};
    bool begin() override { return true; }
    const char* name() const override { return "test"; }
    bool isReady() const override { return true; }
    uint8_t jointCount() const override { return 4; }
    void setJointAngle(uint8_t i, float angle) override { angles[i] = std::lround(angle); }
    float getJointAngle(uint8_t i) const override { return angles[i]; }
};

int checkDance(float intensity, bool tapAgain) {
    constexpr Pose leftSway = {1, -1, 1, -1};
    constexpr Pose rightSway = {-1, 1, -1, 1};
    constexpr Pose rightFront = {0, 1, 0, 0};
    constexpr Pose leftFront = {1, 0, 0, 0};
    constexpr Pose beats[] = {leftSway, rightSway, rightFront, rightFront,
                               leftSway, rightSway, leftFront, leftFront};
    constexpr Pose outward = {-1, 1, 1, -1};  // FL, FR, RL, RR
    constexpr Pose neutral = {90, 90, 90, 90};
    Body body;
    MotionController motion;
    motion.attachBody(&body);
    motion.standNeutral(MotionPriority::Autonomous);
    if (tapAgain) {
        // Tap again just before the first right-front lift would begin.
        motion.dance(intensity);
        for (int elapsed = 0; elapsed < 700; elapsed += 20) {
            motion.update(clockMs);
            clockMs += 20;
        }
    }

    motion.dance(intensity);
    int largestLift = 0;
    Pose previous = body.angles;
    for (unsigned elapsed = 0; elapsed < 10000; elapsed += 20, clockMs += 20) {
        motion.update(clockMs);
        assert(motion.activeAction() == MotionAction::Dance);
        const unsigned cycle = elapsed % 3000;
        if (cycle >= 2800) {
            assert(body.angles == neutral);
        } else {
            const Pose& direction = beats[cycle / 350];
            const unsigned phase = cycle % 350;
            for (unsigned i = 0; i < 4; ++i) {
                const int angle = (body.angles[i] - 90) * outward[i];
                if (direction[i] == 0) assert(angle == 0);
                // Each beat has a separate peak and returns to its starting pose.
                const int step = (body.angles[i] - previous[i]) * outward[i] * direction[i];
                if (phase >= 20 && phase <= 175) assert(step >= 0);
                if (phase >= 195) assert(step <= 0);
                if (phase <= 10 || phase >= 340) assert(std::abs(angle) <= 1);
                if (direction[i] && phase >= 160 && phase <= 190) {
                    assert(direction[i] * angle > 2);
                    largestLift = std::max(largestLift, angle);
                    if (intensity == 1.0f && (direction == rightFront || direction == leftFront)) {
                        assert(angle > 38);  // Each front-leg cheer must exceed the original peak.
                    }
                }
            }
        }
        previous = body.angles;
    }
    // The deadline can fall mid-beat. Allow the servos to ramp back.
    for (unsigned i = 0; i < 6; ++i, clockMs += 20) {
        motion.update(clockMs);
        assert(motion.activeAction() == MotionAction::Neutral);
    }
    assert(body.angles == neutral);
    return largestLift;
}

int main() {
    clockMs = 135700;
    const int fullLift = checkDance(1.0f, false);
    const int lightLift = checkDance(0.0f, true);
    assert(fullLift > lightLift && lightLift > 0);
}
