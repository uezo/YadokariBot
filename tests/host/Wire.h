#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

// Emulates register selection and contiguous reads used by Unit8Servos4LegAdapter.
struct TwoWire {
    std::array<uint8_t, 256> registers{};
    std::array<uint8_t, 3> pending{};
    size_t pendingCount = 0;
    size_t writeLimit = pending.size();
    uint8_t address = 0;
    uint8_t reg = 0;
    bool nack = false;
    int nackRegister = -1;
    bool shortRead = false;
    unsigned powerReads = 0;
    unsigned beginCalls = 0;
    bool beginOk = true;
    int sda = -1;
    int scl = -1;
    uint32_t frequency = 0;

    bool begin(int sdaPin, int sclPin, uint32_t freqHz) {
        ++beginCalls;
        sda = sdaPin;
        scl = sclPin;
        frequency = freqHz;
        return beginOk;
    }
    void beginTransmission(uint8_t target) {
        address = target;
        pendingCount = 0;
    }
    size_t write(uint8_t value) {
        if (pendingCount >= writeLimit) return 0;
        pending[pendingCount++] = value;
        return 1;
    }
    uint8_t endTransmission(bool = true) {
        if (nack || (pendingCount && pending[0] == nackRegister)) return 2;
        if (pendingCount) {
            reg = pending[0];
            for (size_t i = 1; i < pendingCount; ++i) registers[reg++] = pending[i];
        }
        return 0;
    }
    uint8_t requestFrom(uint8_t target, uint8_t count) {
        assert(target == address && reg == 0xf2 && count == 6);
        ++powerReads;
        return shortRead ? count - 1 : count;
    }
    int read() { return registers[reg++]; }
};

extern TwoWire Wire;
