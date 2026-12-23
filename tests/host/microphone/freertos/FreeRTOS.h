#pragma once

using BaseType_t = int;
using TaskHandle_t = void*;
using portMUX_TYPE = int;
constexpr portMUX_TYPE portMUX_INITIALIZER_UNLOCKED = 0;
constexpr int pdTRUE = 1;
constexpr int pdPASS = 1;
constexpr int pdMS_TO_TICKS(int ms) { return ms; }
