#pragma once

#include "../Psram.h"

#include <cstdint>
#include <cstdlib>
#include <string>

using String = std::string;
unsigned long millis();
void delay(unsigned long ms);
inline bool testBluetoothStarted = false;
inline bool btStarted() { return testBluetoothStarted; }
inline uint32_t esp_random() { return 42; }
inline struct {
    void printf(const char*, ...) {}
    void println(const char*) {}
} Serial;
