// c++ -std=c++17 -Itests/host/microphone -Itests/host -Isrc -Iexamples/firmware/src tests/held_idle_behavior_test.cpp src/{PostureMonitor,MotionController,CrawlGait,Unit8Servos4LegAdapter,FaceController}.cpp -o /tmp/held_idle_behavior_test
#include "HeldIdleBehavior.h"
#include <M5Unified.h>
#include <Unit8Servos4LegAdapter.h>
#include <cassert>
#include <cmath>
#include <vector>

using namespace yadokaribot;

TwoWire Wire;
static uint32_t nowMs = UINT32_MAX - 5000;
unsigned long millis() { return nowMs; }
void delay(unsigned long ms) { nowMs += ms; }

int main() {
    Unit8Servos4LegAdapter body;
    MotionController motion;
    PostureMonitor posture;
    FaceController face;
    HeldIdleBehavior behavior;
    assert(behavior.sleepDelayMs == 60000 && !behavior.isSleepy());
    assert(body.begin() && posture.begin());
    motion.attachBody(&body);
    motion.standNeutral(MotionPriority::Autonomous);
    bool available = true;
    struct Start {
        uint32_t ms;
        SmallGesture gesture;
    };
    std::vector<Start> starts;
    auto tick = [&] {
        nowMs += 20;
        posture.update(nowMs, !motion.isAtNeutral());
        motion.update(nowMs);
        face.update(nowMs);
        const bool active = motion.isSmallGestureActive();
        const auto gesture = behavior.update(nowMs, posture, available && body.legTrimApplied(), motion, face);
        assert(gesture.has_value() == (!active && motion.isSmallGestureActive()));
        if (gesture) {
            if (starts.empty()) assert(*gesture == SmallGesture::Fidget);
            starts.push_back({nowMs, *gesture});
        }
    };
    auto still = [&](int ms) {
        M5.Imu.data = {};
        for (int t = 0; t < ms; t += 20) tick();
    };
    auto sway = [&](int ms, float angle = 0.0f, float spin = 0.0f, float g = 1.0f) {
        const float radians = angle * 0.017453293f;
        for (int t = 0; t < ms; t += 20) {
            const float sign = (nowMs / 40) % 2 ? 1 : -1;
            M5.Imu.data = {{g * std::sin(radians) + 0.012f * sign, 0, g * std::cos(radians)},
                           {0, 1.5f * sign, spin}};
            tick();
        }
    };
    auto lift = [&](bool sudden = true) {
        M5.Imu.data = {{0, 0, sudden ? 1.12f : 1.03f}, {0, 16, 0}};
        for (int i = 0; i < 4; ++i) tick();
        assert(!posture.isHeld() && !motion.isSmallGestureActive());
        const bool surprised = sudden && behavior.enabled && available;
        assert(face.expression() == (surprised ? Expression::Surprised : Expression::Neutral));
        sway(300);
        assert(face.expression() == (surprised ? Expression::Surprised : Expression::Neutral));
        sway(700);
        assert(posture.isHeld() && face.expression() == Expression::Neutral);
    };

    still(1500);
    assert(starts.empty());
    lift();
    assert(starts.size() == 1 && motion.isSmallGestureActive());
    still(6000);  // Quiet placement, including the end of the first fidget.
    assert(!posture.isHeld() && motion.isIdle() && starts.size() == 1);

    // A gentle lift during a neutral stop can establish a hold. The first
    // gesture must wait until manual control expires, without a second lift.
    starts.clear();
    const auto manualStopMs = nowMs;
    motion.standNeutral(MotionPriority::ManualControl);
    lift(false);
    assert(motion.hasManualRequest() && starts.empty());
    sway(2000);
    assert(starts.size() == 1 && !motion.hasManualRequest());
    assert(starts.front().ms - manualStopMs >= defaults::kManualTimeoutMs);
    still(6000);
    available = false;
    lift();
    still(4000);
    available = true;

    // An explicit preview still works with automatic reactions disabled.
    behavior.enabled = false;
    assert(motion.startSmallGesture(SmallGesture::Breathe));
    sway(1000);
    assert(motion.isSmallGestureActive());
    still(2000);
    lift();
    assert(starts.size() == 1);
    behavior.enabled = true;
    available = false;  // PTT or a reply, even if no other motion was requested.
    sway(3000);
    assert(motion.isIdle() && starts.size() == 1);
    available = true;
    tick();
    assert(motion.isSmallGestureActive());
    available = false;
    tick();
    assert(!motion.isSmallGestureActive());
    still(4000);

    // Keep moving for two minutes, including a millis() wrap near the sleepy transition.
    available = true;
    starts.clear();
    nowMs = UINT32_MAX - 61000;
    still(600);
    lift();
    uint32_t stoppedMs = 0;
    unsigned breaths = 0, twitches = 0;
    for (int t = 0; t < 120000; t += 20) {
        const bool moving = motion.isSmallGestureActive();
        const auto count = starts.size();
        sway(20);
        assert(posture.isHeld());
        if (moving && !motion.isSmallGestureActive()) stoppedMs = nowMs;
        const auto& last = starts.back();
        const bool sleepy = last.ms - starts.front().ms >= 60000;
        assert(behavior.isSleepy() == sleepy);
        assert(face.expression() == (sleepy ? Expression::Sleepy : Expression::Neutral));
        if (starts.size() != count) {
            // At 25 Hz the first fresh reading is 520 ms after the last motor tick.
            const auto pause = last.ms - stoppedMs;
            assert(pause >= 1100 && pause <= 1160);
            if (sleepy) {
                assert(last.gesture == SmallGesture::Breathe || last.gesture == SmallGesture::Twitch);
                if (last.gesture == SmallGesture::Breathe) ++breaths;
                else ++twitches;
            } else {
                assert(last.gesture == SmallGesture::Fidget || last.gesture == SmallGesture::Tuck ||
                       last.gesture == SmallGesture::Stretch);
            }
        }
        assert(nowMs - last.ms <= 3160);  // Even after a minute, no extra timer.
    }
    // The fixed simulated clock makes the gesture sequence reproducible.
    assert(breaths > twitches && twitches > 0);
    for (int i = 0; !motion.isSmallGestureActive() && i < 60; ++i) sway(20);
    assert(motion.isSmallGestureActive());
    M5.Imu.data.accel.z = 1.7f;  // A jolt wakes the robot and keeps the held estimate.
    tick();
    tick();
    assert(posture.isHeld() && !behavior.isSleepy() && !motion.isSmallGestureActive());
    const auto count = starts.size();
    sway(1000);
    assert(posture.isHeld() && face.expression() == Expression::Neutral);
    assert(motion.isIdle() && count == starts.size());
    sway(300);
    assert(starts.size() == count + 1 && face.expression() == Expression::Neutral);
    still(6000);
    assert(!posture.isHeld() && motion.isIdle() && starts.size() == count + 1);
    assert(face.expression() == Expression::Neutral);

    // Accelerated bench trial. Fall asleep already tilted, then change the
    // angle relative to that pose while the legs are moving.
    behavior.sleepDelayMs = 10000;
    starts.clear();
    lift();
    assert(starts.size() == 1 && starts.front().gesture == SmallGesture::Fidget);
    auto fallAsleep = [&](uint32_t since, float angle) {
        while (!behavior.isSleepy() && nowMs - since < 13000) sway(20, angle);
        assert(nowMs - since >= 10000 && behavior.isSleepy());
        assert(face.expression() == Expression::Sleepy);
    };
    fallAsleep(starts.front().ms, 40);
    for (int i = 0; i < 500 && starts.back().gesture != SmallGesture::Breathe; ++i) sway(20, 40);
    assert(starts.back().gesture == SmallGesture::Breathe);
    sway(200, 40);
    sway(40, 0);  // A single outlier, even when update() runs twice per sample.
    assert(behavior.isSleepy());
    sway(200, 25);
    assert(behavior.isSleepy() && motion.isSmallGestureActive());
    sway(80, 0);
    assert(posture.isHeld() && !behavior.isSleepy() && !motion.isSmallGestureActive());
    assert(face.expression() == Expression::Neutral);

    // A fresh sleep interval after waking. A quick spin without tilt also
    // wakes the robot during the post-gesture settling period.
    fallAsleep(nowMs, 0);
    while (motion.isSmallGestureActive()) sway(20);
    sway(40, 0, 125);
    assert(behavior.isSleepy());
    M5.Imu.mask = TestImu::sensor_mask_accel;
    sway(80, 0, 125);
    M5.Imu.mask = TestImu::sensor_mask_accel | TestImu::sensor_mask_gyro;
    sway(40, 0, 125);
    assert(behavior.isSleepy());  // Missing samples break the confirmation pair.
    sway(40, 0, 125);
    assert(!behavior.isSleepy() && posture.isHeld());

    // Sub-impact acceleration wakes it without replacing a user-selected face.
    fallAsleep(nowMs, 0);
    face.setExpression(Expression::Happy);
    sway(80, 0, 0, 1.25f);
    assert(!behavior.isSleepy() && posture.isHeld() && face.expression() == Expression::Happy);
}
