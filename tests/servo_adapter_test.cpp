// c++ -std=c++17 -Itests/host -Isrc tests/servo_adapter_test.cpp src/Unit8Servos4LegAdapter.cpp -o /tmp/servo_adapter_test
#include "Unit8Servos4LegAdapter.h"

#include <cassert>
#include <limits>

TwoWire Wire;
void delay(unsigned long) {}

static void testAngleLimits() {
    TwoWire bus;
    yadokaribot::Unit8Servos4LegAdapter body(bus);
    auto reject = [&](float minDeg, float maxDeg, float neutralDeg) {
        body.configureSharedBus(0x25, nullptr, neutralDeg);
        body.setAngleLimits(minDeg, maxDeg);
        assert(!body.begin() && !body.isReady());
        body.setJointAngle(0, 70);
        assert(!bus.address);  // No probe, mode setup, or initial joint commands.
    };
    reject(120, 60, 90);
    reject(60, 120, 59);
    reject(60, 120, 121);
    reject(-1, 120, 90);
    reject(60, 181, 90);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    reject(nan, 120, 90);
    reject(60, nan, 90);
    reject(60, 120, nan);
    reject(-inf, 120, 90);
    reject(60, inf, 90);
    reject(60, 120, inf);

    body.setAngleLimits(0, 180);
    for (float neutral : {0.0f, 180.0f}) {
        body.configureSharedBus(0x25, nullptr, neutral);
        assert(body.begin() && body.isReady());
        assert(bus.registers[0x50] == neutral);
    }
    // A bad runtime limit must not slip past the startup check.
    body.setAngleLimits(60, 120);
    assert(!body.isReady());
    body.setJointAngle(0, 75);
    assert(body.getJointAngle(0) == 180 && bus.registers[0x50] == 180);
}

static void testBusAndCommands() {
    TwoWire bus;
    yadokaribot::Unit8Servos4LegAdapter body(bus, 0x26, 6, 7, 100000);
    bus.beginOk = false;
    assert(!body.begin() && !body.isReady() && !bus.address);
    bus.beginOk = true;
    assert(body.begin() && body.isReady());
    assert(bus.beginCalls == 2 && bus.sda == 6 && bus.scl == 7 && bus.frequency == 100000);
    assert(bus.address == 0x26 && bus.registers[0xd0] == 50 && bus.registers[0xd1] == 0);
    assert(bus.registers[0x50] == 90 && Wire.beginCalls == 0);

    const bool inverted[] = {false, true, false, true};
    body.configureSharedBus(0x27, inverted, 84.25f);
    assert(!body.isReady());
    body.setJointAngle(0, 60);
    assert(body.getJointAngle(0) == 90);
    assert(body.begin() && bus.beginCalls == 2 && bus.address == 0x27);
    for (uint8_t i = 0; i < 4; ++i) {
        assert(bus.registers[i] == 3);
        assert(bus.registers[0x50 + i] == (inverted[i] ? 96 : 84));
        assert(body.getJointAngle(i) == 84.25f);
    }
    body.setJointAngle(1, 170);
    assert(body.getJointAngle(1) == 145 && bus.registers[0x51] == 35);
    body.setJointAngle(1, std::numeric_limits<float>::quiet_NaN());
    assert(body.isReady() && body.getJointAngle(1) == 145);

    bus.nackRegister = 0x51;
    body.setJointAngle(1, 64);
    assert(body.isReady() && body.getJointAngle(1) == 145 && bus.registers[0x51] == 35);
    body.setJointAngle(2, 72);
    assert(body.getJointAngle(2) == 72 && bus.registers[0x52] == 72);
    bus.nackRegister = -1;
    body.setJointAngle(1, 64);
    assert(body.getJointAngle(1) == 64 && bus.registers[0x51] == 116);
    bus.writeLimit = 1;
    body.setJointAngle(1, 80);
    assert(body.isReady() && body.getJointAngle(1) == 64);

    bus.writeLimit = bus.pending.size();
    const float angles[] = {20, 90, 100, 150};
    body.setJointAngles(angles, 4);
    body.update();
    assert(bus.registers[0x50] == 35 && bus.registers[0x51] == 90);
    assert(bus.registers[0x52] == 100 && bus.registers[0x53] == 35);
    assert(bus.powerReads == 0);
}

static void testPartialSetup() {
    for (int reg : {0xd0, 0x02, 0x52}) {
        TwoWire bus;
        yadokaribot::Unit8Servos4LegAdapter body(bus);
        assert(body.begin());
        body.setJointAngle(2, 70);
        bus.nackRegister = reg;
        assert(!body.begin() && !body.isReady());
        assert(body.getJointAngle(2) == 70 && bus.registers[0x52] == 70);
        bus.nackRegister = -1;
        assert(body.begin() && body.isReady() && body.getJointAngle(2) == 90);
        assert(bus.beginCalls == 0);
    }
}

static void testLegTrim() {
    TwoWire bus;
    yadokaribot::Unit8Servos4LegAdapter body(bus);
    body.configureSharedBus(0x25, nullptr, 90, {0, 0, -16, 0});
    assert(!body.begin() && !bus.address);
    const bool inverted[] = {false, true, true, false};
    const yadokaribot::LegTrim trim{3, 4, -5, -6};
    body.configureSharedBus(0x25, inverted, 84.25f, trim);
    body.setAngleLimits(60, 120);
    assert(body.begin() && body.legTrimApplied());
    assert(bus.registers[0x50] == 81 && bus.registers[0x51] == 92);
    assert(bus.registers[0x52] == 101 && bus.registers[0x53] == 90);
    for (int i = 0; i < 4; ++i) assert(body.getJointAngle(i) == 84.25f);
    assert(!body.setLegTrim({0, 16, 0, 0}) && body.legTrim() == trim);

    // Trim cannot push the angle past a stop. Keep logical targets independent of trim.
    const float limits[] = {61, 119, 60, 150};
    body.setJointAngles(limits, 4);
    assert(bus.registers[0x50] == 60 && bus.registers[0x51] == 60);
    assert(bus.registers[0x52] == 120 && bus.registers[0x53] == 120);
    assert(body.getJointAngle(0) == 61 && body.getJointAngle(3) == 120);
    body.setJointAngle(1, 100);
    assert(bus.registers[0x51] == 76 && body.getJointAngle(1) == 100);
    body.configureSharedBus(0x25, inverted, 90);
    assert(body.begin() && body.legTrim() == yadokaribot::LegTrim{});
    for (int i = 0; i < 4; ++i) assert(bus.registers[0x50 + i] == 90);
}

int main() {
    testAngleLimits();
    testBusAndCommands();
    testPartialSetup();
    testLegTrim();
}
