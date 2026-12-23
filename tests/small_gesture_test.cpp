// c++ -std=c++17 -Itests/host -Isrc tests/small_gesture_test.cpp src/{MotionController,CrawlGait,Unit8Servos4LegAdapter}.cpp -o /tmp/small_gesture_test
#include "MotionController.h"
#include "Unit8Servos4LegAdapter.h"

#include <array>
#include <cassert>
#include <cmath>

using namespace yadokaribot;

TwoWire Wire;
static uint32_t clockMs = UINT32_MAX - 175;  // Wrap halfway through the first stroke.
unsigned long millis() { return clockMs; }
void delay(unsigned long ms) { clockMs += ms; }

int main() {
    constexpr float neutral = 78;
    const bool inverted[] = {true, false, false, false};
    Unit8Servos4LegAdapter body;
    MotionController motion;
    motion.configure(100, 20, neutral);
    assert(!motion.startSmallGesture(SmallGesture::Twitch));
    motion.attachBody(&body);
    assert(!motion.isIdle());
    body.configureSharedBus(0x25, inverted, neutral, {2, 3, -1, 4});
    assert(body.begin());
    // Expected register values and opening directions after trim and FL inversion.
    constexpr int neutralOutput[] = {104, 81, 77, 74};
    constexpr int openingSign[] = {1, 1, 1, -1};
    assert(!motion.startSmallGesture(static_cast<SmallGesture>(255)));
    auto tick = [&](uint32_t ms = 20) {
        clockMs += ms;
        motion.update(clockMs);
    };

    // Peak times refer to a left lead. Empty entries must stay neutral throughout.
    auto check = [&](SmallGesture gesture, uint32_t duration, float splay, std::array<int, 4> peaks) {
        for (bool right : {false, true}) {
            assert(motion.isIdle() && motion.startSmallGesture(gesture, right));
            assert(motion.isSmallGestureActive() && !motion.isIdle());
            assert(!motion.startSmallGesture(SmallGesture::Twitch));
            std::array<float, 4> previous{};
            for (uint32_t t = 20; t <= duration; t += 20) {
                const auto before = Wire.registers;
                tick();
                assert(motion.activePriority() == MotionPriority::Autonomous);
                assert(motion.isSmallGestureActive() == (t < duration));
                assert(motion.activeAction() == (t < duration ? MotionAction::SmallGesture : MotionAction::Neutral));
                int totalStep = 0;
                for (int i = 0; i < 4; ++i) {
                    const int leg = i ^ right;
                    const float offset = (body.getJointAngle(leg) - neutral) * kSplaySign[leg];
                    // The fastest stroke rises 12 degrees in 150 ms with a peak slope of 1.5.
                    assert(std::abs(offset - previous[i]) <= 2.4f);
                    const int output = Wire.registers[0x50 + leg];
                    assert(std::abs(output - neutralOutput[leg] - openingSign[leg] * offset) <= 0.5f);
                    const int step = std::abs(output - before[0x50 + leg]);
                    assert(step <= 3);
                    totalStep += step;
                    assert(offset * splay >= 0 && std::abs(offset) <= std::abs(splay));
                    if (!peaks[i]) assert(offset == 0);
                    else if (std::abs(static_cast<int>(t) - peaks[i]) <= 10) {
                        assert(output == neutralOutput[leg] + openingSign[leg] * splay);
                    }
                    previous[i] = offset;
                }
                assert(totalStep <= 4);
            }
            tick();
            assert(motion.isIdle() && Wire.registers[0x50] == 104);  // 180 - (78 - 2).
        }
    };
    check(SmallGesture::Twitch, 300, 12, {150});
    check(SmallGesture::Fidget, 800, 16, {240, 560});
    check(SmallGesture::Stretch, 1500, 18, {300, 600, 900, 1200});
    check(SmallGesture::Tuck, 700, -10, {350, 350});
    check(SmallGesture::Breathe, 2000, 10, {840, 840, 1160, 1160});

    assert(motion.startSmallGesture(SmallGesture::Breathe));
    motion.setAudioAmplitude(0.5f);
    assert(!motion.isSmallGestureActive() && !motion.isIdle());
    motion.setAudioAmplitude(0);
    tick();

    // New requests take precedence immediately, even before the first frame.
    for (auto priority : {MotionPriority::ManualControl, MotionPriority::Conversation, MotionPriority::Reflex}) {
        assert(motion.startSmallGesture(SmallGesture::Fidget));
        motion.standNeutral(priority);
        assert(!motion.isSmallGestureActive() && !motion.startSmallGesture(SmallGesture::Twitch));
        tick();
        assert(motion.activePriority() == priority && !motion.isIdle());
        motion.clearPriority(priority);
        assert(!motion.isIdle());  // Still the current priority until update.
        tick();
        assert(motion.isIdle());
    }
    assert(motion.startSmallGesture(SmallGesture::Fidget));
    tick(240);  // A delayed update still obeys the controller's 8-degree step limit.
    assert(Wire.registers[0x50] == 112);
    tick();
    assert(Wire.registers[0x50] == 120);
    motion.talk();
    assert(!motion.isSmallGestureActive());
    tick();
    motion.endSpeechGesture();
    tick();
    assert(!motion.startSmallGesture(SmallGesture::Twitch));  // Blending out of speech.
    for (int i = 0; i < 30; ++i) tick();
    assert(motion.isIdle());
    motion.wiggle();
    motion.cancelSmallGesture();
    assert(!motion.startSmallGesture(SmallGesture::Twitch));
    for (int i = 0; i < 5; ++i) tick();
    assert(motion.activeAction() == MotionAction::Wiggle);
    motion.standNeutral(MotionPriority::Autonomous);
    tick();
    assert(!motion.isIdle());  // Still returning from the splayed stance.
    for (int i = 0; i < 8; ++i) tick();

    // A dropped neutral write keeps the next gesture blocked until it succeeds.
    body.setAngleLimits(75, 100);
    for (bool clear : {false, true}) {
        assert(motion.startSmallGesture(SmallGesture::Stretch));
        tick(300);
        assert(body.getJointAngle(0) == 75);
        if (clear) motion.clearPriority(MotionPriority::Autonomous);
        else motion.cancelSmallGesture();
        assert(!motion.isSmallGestureActive());
        Wire.nackRegister = 0x50;
        tick();
        assert(!motion.startSmallGesture(SmallGesture::Twitch));
        Wire.nackRegister = -1;
        tick();
        assert(motion.isIdle());
    }
}
