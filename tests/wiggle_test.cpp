// c++ -std=c++17 -Itests/host -Isrc tests/wiggle_test.cpp src/MotionController.cpp src/CrawlGait.cpp -o /tmp/wiggle_test
#include "MotionController.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
uint32_t nowMs = 0;
constexpr float pi = 3.14159265f;

class Body : public yadokaribot::BodyAdapter {
public:
    bool begin() override { return true; }
    const char* name() const override { return "test"; }
    bool isReady() const override { return true; }
    uint8_t jointCount() const override { return 4; }
    void setJointAngle(uint8_t i, float angle) override { angles[i] = std::round(angle); }
    float getJointAngle(uint8_t i) const override { return angles[i]; }

    float angles[4] = {90, 90, 90, 90};
};

void checkWiggle(float intensity, float audio, yadokaribot::MotionPriority priority) {
    constexpr uint32_t periodMs = 2400;
    constexpr uint32_t startMs = 135700;
    Body body;
    yadokaribot::MotionController motion;
    motion.attachBody(&body);
    motion.setAudioAmplitude(audio);
    nowMs = startMs;
    motion.wiggle(intensity, priority);
    for (uint32_t elapsed = 0; elapsed < 10000; elapsed += 20) {
        nowMs = startMs + elapsed;
        // Audio chunks refresh wiggle intensity during a conversation.
        if (priority == yadokaribot::MotionPriority::Conversation && elapsed % 100 == 0) {
            motion.wiggle(intensity, priority);
        }
        motion.update(nowMs);
        if (elapsed < 200) continue;  // Allow entry from neutral under the slew limit.

        // Height of the spherical tip on a 35-degree shaft, from the leg CAD.
        constexpr int splaySign[] = {-1, 1, 1, -1};
        float z[4];
        for (int i = 0; i < 4; ++i) {
            const float angle = splaySign[i] * (body.angles[i] - 90) * pi / 180;
            z[i] = -std::sin(35 * pi / 180) * (30.5f * std::cos(angle) - 6.6f * std::sin(angle));
        }
        const float frontSlope = (z[0] + z[1] - z[2] - z[3]) / (4 * 32);
        const float rightSlope = (z[1] + z[3] - z[0] - z[2]) / (4 * 44);
        const float tilt = std::hypot(frontSlope, rightSlope);
        const float phase = 2 * pi * (elapsed % periodMs) / periodMs;
        const float alignment = frontSlope * std::cos(phase) + rightSlope * std::sin(phase);
        if (!(tilt > 0.012f && tilt < 0.065f && alignment > 0.98f * tilt)) {
            std::fprintf(stderr, "Unexpected body tilt at %u ms (front %.3f, right %.3f)\n",
                         elapsed, frontSlope, rightSlope);
            std::exit(1);
        }
    }
}
}  // namespace

unsigned long millis() { return nowMs; }

int main() {
    using yadokaribot::MotionPriority;
    checkWiggle(0, 0, MotionPriority::ManualControl);
    checkWiggle(0.7f, 0, MotionPriority::ManualControl);
    checkWiggle(1, 1, MotionPriority::Conversation);
}
