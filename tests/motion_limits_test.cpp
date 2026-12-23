// c++ -std=c++17 -Itests/host -Isrc tests/motion_limits_test.cpp src/{MotionController,CrawlGait,Unit8Servos4LegAdapter}.cpp -o /tmp/motion_limits_test
#include "Config.h"
#include "MotionController.h"
#include "Unit8Servos4LegAdapter.h"

#include <array>
#include <cassert>
#include <cstdlib>

using namespace yadokaribot;

TwoWire Wire;
static uint32_t clockMs = 0;
unsigned long millis() { return clockMs; }
void delay(unsigned long ms) { clockMs += ms; }

struct RecordingBody : Unit8Servos4LegAdapter {
    std::array<int, 4> writes{};
    void setJointAngle(uint8_t joint, float angle) override {
        ++writes.at(joint);
        Unit8Servos4LegAdapter::setJointAngle(joint, angle);
    }
};

int main() {
    Config config;
    config.servoNeutralDeg = 78;
    config.servoMinDeg = 60;
    config.servoMaxDeg = 120;
    config.servoI2cAddr = 0x27;
    config.servoInvert[0] = true;
    RecordingBody body;
    Wire.begin(config.i2cSdaPin, config.i2cSclPin, config.i2cFreqHz);
    body.configureSharedBus(config.servoI2cAddr, config.servoInvert, config.servoNeutralDeg);
    body.setAngleLimits(config.servoMinDeg, config.servoMaxDeg);
    assert(body.begin() && Wire.beginCalls == 1 && Wire.address == 0x27);
    assert(body.getJointAngle(0) == 78 && Wire.registers[0x50] == 102);

    MotionController motion;
    motion.configure(0, config.motionUpdateIntervalMs, config.servoNeutralDeg);
    motion.attachBody(&body);
    motion.standNeutral(MotionPriority::Autonomous);
    auto tick = [&]() {
        clockMs += config.motionUpdateIntervalMs;
        motion.update(clockMs);
    };
    tick();
    assert(body.getJointAngle(0) == 78);
    motion.setJointAngle(4, 90);
    assert(!motion.hasManualRequest());

    // Expanding a partial request must leave the intervening channels untouched.
    const float first[] = {80};
    body.writes = {};
    motion.setJointAngles(first, 1);
    motion.setJointAngle(3, 75);
    tick();
    assert(body.getJointAngle(0) == 80 && body.getJointAngle(3) == 75);
    assert(body.getJointAngle(1) == 78 && body.getJointAngle(2) == 78);
    assert((body.writes == std::array<int, 4>{1, 0, 0, 1}));
    body.writes = {};
    motion.setJointAngle(3, 60);
    motion.setJointAngle(3, 72);
    tick();
    assert(body.getJointAngle(3) == 72 && body.writes[3] == 1);
    body.writes = {};
    motion.setJointAngles(first, 1);
    tick();
    assert((body.writes == std::array<int, 4>{1, 0, 0, 0}));
    motion.clearPriority(MotionPriority::ManualControl);
    tick();
    assert(body.getJointAngle(0) == 78 && body.getJointAngle(3) == 78);

    // A failed write must not move the origin of the next 8-degree step.
    body.writes = {};
    motion.setJointAngle(0, 180);
    Wire.nackRegister = 0x50;
    tick();
    assert((body.writes == std::array<int, 4>{1, 0, 0, 0}));
    assert(body.getJointAngle(0) == 78);
    Wire.nackRegister = -1;
    tick();
    assert(body.getJointAngle(0) == 86);
    for (int i = 0; i < 20; ++i) tick();
    assert(body.getJointAngle(0) == 120);
    motion.standNeutral(MotionPriority::ManualControl);
    tick();
    assert(body.getJointAngle(0) == 112);

    motion.pose(MotionAction::Prone);
    for (int i = 0; i < 20; ++i) tick();
    assert(body.getJointAngle(0) == 60 && body.getJointAngle(1) == 120);
    motion.standNeutral(MotionPriority::ManualControl);
    tick();
    assert(body.getJointAngle(0) == 68 && body.getJointAngle(1) == 112);

    // Repeated drive commands reuse the current beat. Check the actual register
    // increments with one inverted channel and an asymmetric range of motion.
    motion.setMinCycleMs(2001, 2400);
    for (bool pivot : {false, true}) {
        for (int i = 0; i < 400; ++i) {
            if (i % 6 == 0) motion.move(pivot ? 0 : 1, pivot ? 1 : 0);
            const auto before = Wire.registers;
            Wire.nackRegister = i == 35 ? 0x52 : -1;
            tick();
            int total = 0;
            for (int reg = 0x50; reg < 0x54; ++reg) {
                const int step = std::abs(Wire.registers[reg] - before[reg]);
                assert(step <= 8);
                total += step;
            }
            assert(total <= (pivot ? 10 : 8));
        }
        assert(motion.lastCycleMs() == (pivot ? 2400 : 2020));
    }
    assert(Wire.powerReads == 0);

    // A shortened stride must remain in range and cannot shorten the cycle.
    for (auto direction : {std::array<float, 2>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        CrawlGait gait;
        float current[4] = {90, 90, 90, 90};
        unsigned moved = 0;
        for (int i = 0; i < 300; ++i) {
            gait.setAngleLimits(80, 100);
            float target[4];
            gait.update(direction[0], direction[1], 90, 20, 8, current, target);
            if (i >= 200) {
                assert(gait.lastCycleMs() == (direction[0] ? config.minWalkCycleMs : config.minTurnCycleMs));
            }
            for (int j = 0; j < 4; ++j) {
                assert(target[j] >= 80 && target[j] <= 100);
                if (i >= 200 && target[j] != current[j]) moved |= 1u << j;
                current[j] = target[j];
            }
        }
        assert(moved == 15);
    }
}
