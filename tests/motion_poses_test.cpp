// c++ -std=c++17 -Itests/host -Isrc tests/motion_poses_test.cpp src/{MotionController,CrawlGait}.cpp -o /tmp/motion_poses_test
#include "MotionController.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

using namespace yadokaribot;

static uint32_t clockMs = 1000;
unsigned long millis() { return clockMs; }

namespace {
enum Leg { FL, FR, RL, RR };
using Angles = std::array<int, 4>;
constexpr Angles neutral = {90, 90, 90, 90};

struct Body : BodyAdapter {
    Angles angles = neutral;
    bool begin() override { return true; }
    const char* name() const override { return "test"; }
    bool isReady() const override { return true; }
    uint8_t jointCount() const override { return 4; }
    void setJointAngle(uint8_t i, float angle) override {
        const int next = std::lround(angle);
        assert(next >= 35 && next <= 145);
        assert(std::abs(next - angles[i]) <= 8);
        angles[i] = next;
    }
    float getJointAngle(uint8_t i) const override { return angles[i]; }
};

struct Toe {
    float lateral, forward, height;
};

Toe toe(int leg, int angle) {
    // Rotate the CAD toe about its 35-degree shaft. Forward is positive
    // toward the nose and height is positive upward in the body frame.
    constexpr float rad = 3.14159265f / 180;
    constexpr Angles outward = {-1, 1, 1, -1};
    const float phi = outward[leg] * (angle - 90) * rad;
    const float x = 30.5f * std::cos(phi) - 6.6f * std::sin(phi);
    const float y = 30.5f * std::sin(phi) + 6.6f * std::cos(phi);
    return {x * std::cos(35 * rad) - 17 * std::sin(35 * rad),
            leg == FL || leg == FR ? y : -y,
            -x * std::sin(35 * rad) - 17 * std::cos(35 * rad)};
}

void checkManualStop(uint32_t timeoutMs) {
    Body body;
    MotionController motion;
    motion.configure(timeoutMs, 20);
    motion.attachBody(&body);
    auto tick = [&] { clockMs += 20; motion.update(clockMs); };
    motion.wiggle(0.5f, MotionPriority::Autonomous);
    motion.walkForward();
    for (int i = 0; i < 10; ++i) tick();
    assert(motion.activeAction() == MotionAction::Move && body.angles != neutral);
    motion.standNeutral();
    tick();
    assert(motion.activePriority() == MotionPriority::ManualControl);
    assert(motion.activeAction() == MotionAction::Neutral);
    for (int i = 0; i < 4; ++i) tick();
    assert(body.angles == neutral);
    for (int i = 0; i < 10; ++i) tick();
    assert(motion.activeAction() == (timeoutMs ? MotionAction::Wiggle : MotionAction::Neutral));
}

void checkReflexRecovery(uint32_t timeoutMs) {
    Body body;
    MotionController motion;
    motion.configure(timeoutMs, 20);
    motion.attachBody(&body);
    auto tick = [&] { clockMs += 20; motion.update(clockMs); };
    motion.standNeutral(MotionPriority::Autonomous);
    motion.walkForward();
    tick();
    assert(motion.activeAction() == MotionAction::Move);

    motion.struggle();
    assert(motion.hasReflexRequest() && !motion.hasManualRequest());
    tick();
    assert(motion.activeAction() == MotionAction::Struggle);
    // Repeated joystick input while flipped must not queue a move for recovery.
    motion.turnLeft();
    tick();
    assert(!motion.hasManualRequest() && motion.activeAction() == MotionAction::Struggle);
    motion.clearPriority(MotionPriority::Reflex);
    for (int i = 0; i < 8; ++i) tick();
    assert(motion.activePriority() == MotionPriority::Autonomous);
    assert(motion.activeAction() == MotionAction::Neutral && body.angles == neutral);

    // A pickup can start and end between ticks. A fresh command after landing works immediately.
    motion.crouch();
    motion.wiggle(0.8f, MotionPriority::Reflex);
    motion.setJointAngle(0, 70);
    motion.clearPriority(MotionPriority::Reflex);
    assert(!motion.hasReflexRequest() && !motion.hasManualRequest());
    motion.walkBackward();
    tick();
    assert(motion.activePriority() == MotionPriority::ManualControl);
    assert(motion.activeAction() == MotionAction::Move);
}

void checkPose(const char* name, MotionAction action, const std::array<bool, 4>& low) {
    Body body;
    MotionController motion;
    motion.attachBody(&body);
    motion.standNeutral(MotionPriority::Autonomous);
    assert(motion.pose(name));
    assert(!motion.pose(nullptr));
    assert(!motion.pose("unknown"));
    Angles planted{};
    int high = 0, lowWave = 0;
    const uint32_t start = clockMs;
    for (uint32_t elapsed = 0; elapsed < 10000; elapsed += 20) {
        clockMs = start + elapsed;
        motion.update(clockMs);
        assert(motion.activeAction() == action);
        if (action == MotionAction::WaveHand && elapsed == 200) {
            planted = body.angles;
            assert(planted[FR] == 90 && planted[RL] != 90 && planted[RR] != 90);
        }
        if (elapsed < 500) continue;
        if (action == MotionAction::Prone) {
            for (int leg = 0; leg < 4; ++leg) {
                const Toe tip = toe(leg, body.angles[leg]);
                assert(std::abs(tip.lateral) < 2);
                assert((leg < 2 ? tip.forward : -tip.forward) > 27);
                assert(tip.height > toe(leg, 90).height + 8);
            }
        } else if (action == MotionAction::WaveHand) {
            for (int leg : {FL, RL, RR}) {
                assert(body.angles[leg] == planted[leg]);
                assert(toe(FR, body.angles[FR]).height > toe(leg, body.angles[leg]).height);
            }
            const unsigned phase = (elapsed - 480) % 520;
            if (phase == 0) { assert(body.angles[FR] >= 140); ++high; }
            if (phase == 260) { assert(body.angles[FR] <= 124); ++lowWave; }
        } else {
            // Shorter reach on the selected pair lowers that edge of the shell.
            for (int leg = 0; leg < 4; ++leg) {
                const float dz = toe(leg, body.angles[leg]).height - toe(leg, 90).height;
                assert(low[leg] ? dz > 6.0f : std::fabs(dz) < 0.1f);
            }
        }
    }
    if (action == MotionAction::WaveHand) assert(high > 10 && lowWave > 10);
    for (unsigned elapsed = 10000; elapsed <= 10200; elapsed += 20) {
        clockMs = start + elapsed;
        motion.update(clockMs);
        assert(motion.activeAction() == MotionAction::Neutral);
    }
    assert(body.angles == neutral);

    motion.pose(action);
    for (int i = 0; i < 30; ++i) { clockMs += 20; motion.update(clockMs); }
    assert(body.angles != neutral);
    motion.standNeutral(MotionPriority::ManualControl);
    for (int i = 0; i < 10; ++i) { clockMs += 20; motion.update(clockMs); }
    assert(body.angles == neutral);
}
}

int main() {
    checkManualStop(0);
    checkManualStop(300);
    checkReflexRecovery(0);
    checkReflexRecovery(3000);
    checkPose("prone", MotionAction::Prone, {});
    checkPose("wave_hand", MotionAction::WaveHand, {});
    checkPose("tilt_right", MotionAction::TiltRight, {false, true, false, true});
    checkPose("tilt_left", MotionAction::TiltLeft, {true, false, true, false});
    checkPose("tilt_forward", MotionAction::TiltForward, {true, true, false, false});
    checkPose("tilt_backward", MotionAction::TiltBackward, {false, false, true, true});
}
