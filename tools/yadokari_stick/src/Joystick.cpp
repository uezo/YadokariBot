#include "Joystick.h"
#include <Arduino.h>
#include <Wire.h>

namespace stick {
namespace {
constexpr uint8_t kHatAddress = 0x38;
constexpr uint8_t kMiniAddress = 0x54;
Model detected = Model::None;
uint32_t nextProbe = 0;
bool busReady = false;

bool readBytes(uint8_t address, uint8_t reg, uint8_t* data, size_t count) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(true) != 0) return false;
    if (Wire.requestFrom(address, count, true) != count) return false;
    for (size_t i = 0; i < count; ++i) {
        int value = Wire.read();
        if (value < 0) return false;
        data[i] = static_cast<uint8_t>(value);
    }
    return true;
}

bool poll(Model model, Sample& out) {
    uint8_t data[3];
    if (model == Model::Hat) {
        if (!readBytes(kHatAddress, 0x02, data, 3)) return false;
    } else {
        // Mini JoyC firmware v1 prepares only one byte per position request.
        if (!readBytes(kMiniAddress, 0x20, &data[0], 1) ||
            !readBytes(kMiniAddress, 0x21, &data[1], 1) ||
            !readBytes(kMiniAddress, 0x30, &data[2], 1)) return false;
    }
    if (data[2] > 1) return false;
    out = {model, static_cast<int8_t>(data[0]), static_cast<int8_t>(data[1]), data[2] == 0};
    return true;
}
}  // namespace

void beginJoystick() {
    busReady = Wire.begin(0, 26, 100000UL);
    if (busReady) Wire.setTimeOut(20);
}

Sample readJoystick(uint32_t now) {
    Sample result;
    if (detected != Model::None) {
        if (poll(detected, result)) return result;
        Serial.println("[joy] read failed");
        detected = Model::None;
        nextProbe = now + 250;
        return {};
    }
    if (static_cast<int32_t>(now - nextProbe) < 0) return {};
    nextProbe = now + 400;
    if (!busReady) beginJoystick();
    if (busReady && (poll(Model::Mini, result) || poll(Model::Hat, result))) {
        detected = result.model;
        Serial.printf("[joy] %s\n", detected == Model::Hat ? "Hat (0x38)" : "Mini JoyC (0x54)");
    }
    return result;
}
}  // namespace stick
