// c++ -std=c++17 -Itests/host -Isrc tests/talking_test.cpp src/{MotionController,CrawlGait}.cpp -o /tmp/talking_test
#include "MotionController.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

using namespace yadokaribot;

// Exercise the millis() rollover during the long utterance.
static uint32_t clockMs = UINT32_MAX - 30000;
unsigned long millis() { return clockMs; }

namespace {
enum Leg { FL, FR, RL, RR };
using Pose = std::array<int, 4>;
constexpr Pose outward = {-1, 1, 1, -1};

struct Body : BodyAdapter {
    Pose splay{};
    bool begin() override { return true; }
    bool isReady() const override { return true; }
    const char* name() const override { return "test"; }
    uint8_t jointCount() const override { return 4; }
    float getJointAngle(uint8_t i) const override { return 90 + outward[i] * splay[i]; }
    void setJointAngle(uint8_t i, float angle) override {
        assert(angle >= 35 && angle <= 145);
        const int next = outward[i] * (std::lround(angle) - 90);
        assert(std::abs(next - splay[i]) <= 8);
        splay[i] = next;
    }
};

void checkSupport(const Pose& s, int hand) {
    if (hand == FR) assert(s[FL] == 0 && s[RL] == 22 && s[RR] == -12);
    else assert(s[FR] == 0 && s[RL] == -12 && s[RR] == 22);
}
}

int main() {
    MotionController motion;
    Body body;
    motion.attachBody(&body);
    motion.standNeutral(MotionPriority::Autonomous);
    auto tick = [&] { clockMs += 20; motion.update(clockMs); };
    const auto& s = body.splay;

    bool forward = false, backward = false, left = false, right = false;
    int waves[2] = {};
    int hand = -1, strokes = 0;
    uint32_t lastLanding = 0;
    bool falling = false;
    for (uint32_t elapsed = 0; elapsed < 600000; elapsed += 20) {
        // A stream of intensity updates must not restart the gesture clock.
        if (elapsed % 100 == 0) motion.talk((elapsed % 1100) / 1000.0f);
        const Pose previous = s;
        tick();
        assert(motion.activeAction() == MotionAction::Talking);
        assert(motion.activePriority() == MotionPriority::Conversation);
        if (elapsed >= 500 && elapsed < 700) {
            // The opening lean should already be pronounced and briefly held.
            const auto range = std::minmax_element(s.begin(), s.end());
            assert(*range.first > 0 && *range.second - *range.first >= 20);
            assert(s == previous);
        }

        if (elapsed == 120000) assert(waves[FL] + waves[FR] >= 12);
        // A deep lean can open the front legs past 30 degrees. Only a wave reaches 45.
        if (hand < 0 && std::max(s[FL], s[FR]) >= 45) {
            assert(elapsed >= 1100);  // A short acknowledgement only tilts.
            if (lastLanding) assert(elapsed - lastLanding >= 1400);
            hand = s[FL] >= 45 ? FL : FR;
            strokes = 0;
            falling = false;
        }
        if (hand >= 0) {
            checkSupport(s, hand);
            if (s[hand] < previous[hand]) falling = true;
            if (falling && s[hand] > previous[hand]) {
                ++strokes;
                falling = false;
            }
            // Interrupt a later wave while the foot is still high.
            if (elapsed >= 120000 && forward && backward && left && right &&
                waves[FL] && waves[FR] && strokes && s[hand] >= 45) break;
            if (s[hand] == 0) {
                assert(strokes == 1 || strokes == 2);
                ++waves[hand];
                hand = -1;
                lastLanding = elapsed;
            }
        } else if (*std::min_element(s.begin(), s.end()) > 0) {
            // Both corners of a lowered edge shorten together.
            forward |= s[FL] > s[RL] + 4 && s[FR] > s[RR] + 4;
            backward |= s[RL] > s[FL] + 4 && s[RR] > s[FR] + 4;
            left |= s[FL] > s[FR] + 4 && s[RL] > s[RR] + 4;
            right |= s[FR] > s[FL] + 4 && s[RR] > s[RL] + 4;
        }
    }
    assert(forward && backward && left && right);
    assert(waves[FL] && waves[FR] && hand >= 0 && s[hand] >= 45);

    motion.clearPriority(MotionPriority::Conversation);
    // Replay the same landing with another utterance arriving halfway down.
    Body resumedBody = body;
    MotionController resumed = motion;
    resumed.attachBody(&resumedBody);
    for (int elapsed = 0; elapsed < 800; elapsed += 20) {
        const int before = s[hand];
        tick();
        if (elapsed == 140) resumed.talk(0.5f);
        resumed.update(clockMs);
        if (elapsed <= 300) assert(resumedBody.splay == s);
        assert(s[hand] >= 0 && s[hand] <= before);
        if (s[hand] > 0) checkSupport(s, hand);
        if (elapsed == 100) assert(s[hand] > 0);  // Gentle landing.
    }
    assert(s == Pose{} && motion.activeAction() == MotionAction::Neutral);
    assert(resumed.activeAction() == MotionAction::Talking && resumedBody.splay != s);

    motion.talk(0.5f);
    tick();
    motion.crouch();
    motion.talk(1);
    tick();
    assert(motion.activeAction() == MotionAction::Crouch);
    motion.struggle();
    tick();
    assert(motion.activeAction() == MotionAction::Struggle);
    motion.clearPriority(MotionPriority::Reflex);
    motion.clearPriority(MotionPriority::ManualControl);
    tick();
    assert(motion.activeAction() == MotionAction::Talking);
}
