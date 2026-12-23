// c++ -std=c++17 -Itests/host/network -Itests/host -Isrc -Iexamples/firmware/src tests/leg_calibration_test.cpp src/{MotionController,CrawlGait,Unit8Servos4LegAdapter,ConfigStore}.cpp -o /tmp/leg_calibration_test
#include "LegCalibration.h"
#include <Preferences.h>
#include <cassert>

using namespace yadokaribot;
using namespace std::string_view_literals;

TwoWire Wire;
static uint32_t clockMs;
unsigned long millis() { return clockMs; }
void delay(unsigned long ms) { clockMs += ms; }

int main() {
    Unit8Servos4LegAdapter body;
    MotionController motion;
    motion.attachBody(&body);
    motion.standNeutral(MotionPriority::Autonomous);
    calibration::LegCalibration calibration;
    auto tick = [&]() { motion.update(clockMs += 20); };
    calibration::Frame frame;
    auto command = [&](std::string_view text, calibration::Source source = calibration::Source::Ble) {
        const auto reply = calibration.handle(calibration::parse(text), body, motion);
        reply.format(frame, body.legTrim(), source);
        return reply.status;
    };
    assert(command("GET") == 'U' && command("FL 1") == 'U');
    assert(body.begin());
    calibration.begin(body.legTrim());
    assert(command("GET", calibration::Source::Usb) == 'S' && frame == "UTRIM S+00+00+00+00"sv);
    assert(command("") == 'S' && frame == "TRIM S+00+00+00+00"sv);
    for (auto invalid : {"FL -16", "RR +16", "FL +", "FL --1", "RL 1.5", "RR 2x", "RR  0",
                         "FR 99999", "FF 1", "FR", "FL 1 ", "SAVE 1", "UNDO!", "RESET ", "0 1"}) {
        assert(command(invalid) == 'I' && body.legTrim() == LegTrim{});
    }
    assert(command("fl +2") == 'D');
    assert(command("FR 1") == 'D');
    assert(command("RL -2", calibration::Source::Usb) == 'D' && frame == "UTRIM D+02+01-02+00"sv);
    assert(command("RR +2") == 'D' && frame == "TRIM D+02+01-02+02"sv);
    assert(command("SAVE") == 'B' && !nvs_test::writes);

    Wire.nackRegister = 0x50;
    tick();
    assert(Wire.registers[0x50] == 90 && Wire.registers[0x51] == 91);
    assert(Wire.registers[0x52] == 89 && Wire.registers[0x53] == 89);
    Wire.nackRegister = -1;
    tick();
    assert(Wire.registers[0x50] == 89 && !body.legTrimApplied());
    tick();
    assert(Wire.registers[0x50] == 88 && Wire.registers[0x51] == 91);
    assert(Wire.registers[0x52] == 88 && Wire.registers[0x53] == 88);
    assert(body.legTrimApplied() && motion.isAtNeutral());
    assert(command("FL 2") == 'D'); // Absolute, not additive.
    assert(command("save") == 'S' && nvs_test::writes == 1);
    assert(command("SAVE") == 'S' && nvs_test::writes == 1);
    Config boot;
    assert(ConfigStore::load(boot));
    Unit8Servos4LegAdapter restarted;
    restarted.configureSharedBus(boot.servoI2cAddr, boot.servoInvert, boot.servoNeutralDeg, boot.legTrimDeg);
    assert(restarted.begin() && restarted.legTrimApplied() && Wire.registers[0x50] == 88);
    assert(restarted.legTrim() == body.legTrim());

    // Walking and pivoting use the same correction on every frame without accumulating it.
    const int offsets[] = {-2, 1, -2, -2};
    for (bool pivot : {false, true}) {
        for (int step = 0; step < 120; ++step) {
            motion.move(pivot ? 0 : 1, pivot ? -1 : 0);
            tick();
            for (int leg = 0; leg < 4; ++leg) {
                const int target = static_cast<int>(body.getJointAngle(leg) + 0.5f);
                assert(Wire.registers[0x50 + leg] == target + offsets[leg]);
            }
        }
    }
    motion.standNeutral();
    for (int i = 0; i < 10; ++i) tick();
    assert(motion.isAtNeutral());

    // A pending move, an active pose, the return ramp and a reflex all block edits.
    motion.walkForward();
    assert(command("FL 0") == 'B');
    motion.pose(MotionAction::Prone);
    for (int i = 0; i < 10; ++i) tick();
    assert(command("RESET") == 'B' && command("GET") == 'S');
    assert(Wire.registers[0x50] == 36 && Wire.registers[0x51] == 143);
    motion.standNeutral();
    tick();
    assert(command("FL 0") == 'B');
    for (int i = 0; i < 10; ++i) tick();
    motion.struggle();
    assert(command("RL +15") == 'B');
    motion.clearPriority(MotionPriority::Reflex);

    assert(command("RL +15") == 'D');
    tick();
    // Interrupt the preview. A supporting leg at neutral must keep its current trim.
    const float support[] = {80, 100, 90, 90};
    motion.setJointAngles(support, 4);
    for (int i = 0; i < 10; ++i) tick();
    assert(Wire.registers[0x52] == 89 && command("SAVE") == 'B');
    motion.standNeutral();
    for (int i = 0; i < 20; ++i) tick();
    assert(Wire.registers[0x52] == 105);
    nvs_test::failWrite = true;
    assert(command("SAVE") == 'E' && command("GET") == 'D');
    nvs_test::failWrite = false;
    assert(command("UNDO") == 'S' && body.legTrim() == boot.legTrimDeg);
    for (int i = 0; i < 20; ++i) tick();
    assert(Wire.registers[0x52] == 88);
    assert(command("RESET") == 'D' && body.legTrim() == LegTrim{} && nvs_test::writes == 1);
    tick();
    tick();
    assert(command("SAVE") == 'S' && nvs_test::writes == 2);
    assert(ConfigStore::load(boot) && boot.legTrimDeg == LegTrim{});
}
