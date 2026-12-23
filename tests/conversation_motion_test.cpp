// c++ -std=c++17 -Itests/host -Isrc tests/conversation_motion_test.cpp src/{MotionController,CrawlGait}.cpp -o /tmp/conversation_motion_test
#include "MotionController.h"
#include "NameMap.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstring>

using namespace yadokaribot;

static uint32_t clockMs = UINT32_MAX - 159;
unsigned long millis() { return clockMs; }

struct Body : BodyAdapter {
    std::array<float, 4> angles = {90, 90, 90, 90};
    bool begin() override { return true; }
    const char* name() const override { return "test"; }
    bool isReady() const override { return true; }
    uint8_t jointCount() const override { return 4; }
    void setJointAngle(uint8_t i, float angle) override { angles[i] = angle; }
    float getJointAngle(uint8_t i) const override { return angles[i]; }
};

int main() {
    Body body;
    MotionController motion;
    motion.attachBody(&body);
    motion.configure(0, 20);
    motion.standNeutral(MotionPriority::Autonomous);
    auto tick = [&] {
        clockMs += 20;
        motion.update(clockMs);
    };

    NameMap<ConversationMotion> names(MotionController::resolveMotion);
    ConversationMotion resolved;
    for (const char* unknown : {"sit", "forward_fast", "direct_joints", "struggle", "tilt_left", ""}) {
        assert(!names.resolve(unknown, resolved));
    }
    assert(!names.add("sit", "unknown"));
    assert(names.add("sit", "CROUCH"));
    assert(names.resolve("SiT", resolved) && resolved.action == MotionAction::Crouch);
    assert(!std::strcmp(resolved.name, "crouch"));
    assert(names.resolve("forward", resolved) && resolved.vx == 1 && resolved.omega == 0);
    assert(names.resolve("BACKWARD", resolved) && resolved.vx == -1 && resolved.omega == 0);
    assert(names.resolve("turn_left", resolved) && resolved.vx == 0 && resolved.omega == -1);
    assert(names.resolve("Turn_Right", resolved) && resolved.vx == 0 && resolved.omega == 1);
    assert(!motion.startConversationMotion({}));
    assert(!motion.startConversationMotion({"invalid", MotionAction::Move, NAN}));
    assert(!motion.startConversationMotion({"invalid", MotionAction::Move}));
    assert(!motion.startConversationMotion({"invalid", MotionAction::DirectJoints}));

    auto start = [&](const char* name, uint32_t durationMs = 0) {
        ConversationMotion request;
        assert(names.resolve(name, request));
        request.durationMs = durationMs;
        return motion.startConversationMotion(request);
    };
    auto checkDuration = [&](const char* name, uint32_t requested, MotionAction action, uint32_t limit) {
        assert(start(name, requested));
        for (uint32_t t = 20; t < limit; t += 20) {
            // Neither refreshed speech nor its end can replace or extend a motion.
            motion.talk(0.5f);
            if (t % 200 == 0) motion.endSpeechGesture();
            tick();
            assert(motion.activePriority() == MotionPriority::Conversation);
            assert(motion.activeAction() == action);
        }
        tick();
        assert(!motion.hasConversationMotion() && motion.activeAction() == MotionAction::Neutral);
    };
    // The first move spans millis() rollover.
    checkDuration("forward", 0, MotionAction::Move, 10000);
    checkDuration("backward", 1000, MotionAction::Move, 1000);
    checkDuration("turn_left", UINT32_MAX, MotionAction::Move, 10000);

    // An acknowledgement can already be waving when the answer requests a walk.
    // Compare with a full-stick command starting from the same raised foot.
    for (uint16_t minCycle : {1680, 2200}) {
        motion.setMinCycleMs(minCycle, 1720);
        motion.talk();
        for (int i = 0; i < 3000 && body.angles[0] > 45 && body.angles[1] < 135; ++i) tick();
        assert(motion.activeAction() == MotionAction::Talking);
        assert(body.angles[0] <= 45 || body.angles[1] >= 135);
        Body manualBody = body;
        MotionController manual = motion;
        manual.attachBody(&manualBody);
        manual.move(1, 0);
        // Allow time to transfer weight from the raised foot before measuring a lap.
        assert(start("forward", 4000));
        for (int t = 20; t < 4000; t += 20) {
            motion.talk();
            if (t == 1500) motion.endSpeechGesture();
            tick();
            manual.update(clockMs);
            assert(motion.activeAction() == MotionAction::Move);
            assert(motion.lastCycleMs() == manual.lastCycleMs());
            assert(body.angles == manualBody.angles);
        }
        assert(motion.lastCycleMs() == minCycle);
        tick();
        assert(motion.activeAction() == MotionAction::Neutral);
    }
    motion.setMinCycleMs(defaults::kMinWalkCycleMs, defaults::kMinTurnCycleMs);
    motion.configure(100, 20, 90, 3200);
    checkDuration("turn_right", 0, MotionAction::Move, 3200);
    checkDuration("forward", 6000, MotionAction::Move, 3200);
    motion.configure(100, 20, 90, 0);
    checkDuration("turn_right", 0, MotionAction::Move, 10000);

    for (auto pose : {"sit", "prone"}) {
        assert(start(pose));
        for (int i = 0; i < 1000; ++i) {
            motion.talk();
            motion.endSpeechGesture();
            tick();
        }
        assert(motion.activeAction() == (pose[0] == 's' ? MotionAction::Crouch : MotionAction::Prone));
    }
    assert(start("stop"));
    tick();
    assert(!motion.hasConversationMotion() && motion.activeAction() == MotionAction::Neutral);
    motion.endSpeechGesture();
    checkDuration("crouch", 400, MotionAction::Crouch, 400);
    checkDuration("prone", 500, MotionAction::Prone, 500);

    // A long duration must not loop a gesture, nor may a short value cut it off.
    checkDuration("dance", UINT32_MAX, MotionAction::Dance, 3000);
    checkDuration("wiggle", 100, MotionAction::Wiggle, 2400);
    assert(names.add("wave_hands", "wave_hand"));
    assert(start("wave_hands", 10000));
    // Four full down-and-up cycles after the initial lift, then one landing.
    for (int t = 20; t <= 2860; t += 20) {
        tick();
        if (t < 2820) assert(motion.activeAction() == MotionAction::WaveHand);
        else assert(motion.activeAction() == MotionAction::Neutral);
        if (t >= 480 && t <= 2560) {
            if ((t - 480) % 520 == 0) assert(body.angles[1] == 142);
            if ((t - 480) % 520 == 260) assert(body.angles[1] == 122);
        }
        if (t == 2700) assert(body.angles[1] > 90 && body.angles[1] < 116);
        if (t >= 2820) assert(body.angles[1] == 90);
    }
    assert((body.angles == std::array<float, 4>{90, 90, 90, 90}));
    assert(start("wave_hand"));
    for (int i = 0; i < 60; ++i) tick();
    assert(motion.activeAction() == MotionAction::WaveHand);
    assert(start("stop"));
    for (int i = 0; i < 10; ++i) tick();
    assert(motion.activeAction() == MotionAction::Neutral);
    assert((body.angles == std::array<float, 4>{90, 90, 90, 90}));
    motion.endSpeechGesture();
    motion.talk();
    tick();
    assert(motion.activeAction() == MotionAction::Talking);
    motion.endSpeechGesture();

    // Manual input or a reflex permanently discards a conversation motion.
    assert(start("forward"));
    motion.move(-0.5f, 0);
    assert(!motion.hasConversationMotion() && !start("prone"));
    for (int i = 0; i < 4; ++i) {
        tick();
        assert(motion.activePriority() == MotionPriority::ManualControl);
    }
    tick();
    assert(motion.activeAction() == MotionAction::Neutral && !motion.hasManualRequest());
    assert(start("wiggle"));
    motion.setJointAngle(1, 75);
    assert(!motion.hasConversationMotion());
    motion.clearPriority(MotionPriority::ManualControl);
    assert(start("sit"));
    motion.struggle();
    assert(!motion.hasConversationMotion() && !start("backward"));
    tick();
    assert(motion.activeAction() == MotionAction::Struggle);
    motion.clearPriority(MotionPriority::Reflex);
    tick();
    assert(motion.activeAction() == MotionAction::Neutral);

    // Stop affects the conversation, even when manual control currently owns the legs.
    motion.talk();
    motion.walkForward(0.5f);
    assert(start("stop"));
    tick();
    assert(motion.activePriority() == MotionPriority::ManualControl && motion.activeAction() == MotionAction::Move);
    motion.clearPriority(MotionPriority::ManualControl);
    tick();
    assert(motion.activeAction() == MotionAction::Neutral);
}
