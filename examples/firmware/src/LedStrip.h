#pragma once

#include <ArduinoJson.h>
#include <cstdint>
#include <string_view>

namespace yadokaribot { class BleController; }

namespace ledstrip {

// The bot owns the Grove bus and BLE service. Call after bot.begin / bot.update.
void begin(uint8_t servoAddress, yadokaribot::BleController* ble = nullptr);
void handleCommand(std::string_view arguments);
void update();
void handleTag(JsonObjectConst attributes);
void handleAccepted();

}  // namespace ledstrip
