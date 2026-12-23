#pragma once

#include "Targets.h"
#include "Microphone.h"
#include "Network.h"
#include "TrimReport.h"
class Preferences;

// Call from the Arduino loop task. PTT is scoped to a single connection.
namespace robotlink {
void begin(Preferences* settings);
void update(bool picking, stick::Targets& targets, bool viewingNetwork = false);
bool connected();
// Current applied LED menu index, -1 for unknown/mixed, -2 for PIX ERROR.
int ledIndex();
stick::MicState micState();
// Synchronous BLE read. Returns 0–100 percent or -1 if unavailable.
int readVolume();
// Unknown when disconnected or when the robot lacks the optional status report.
stick::Network network();
// Drain the current link's trim notifications before processing user input.
std::optional<stick::TrimReport> takeTrim();
bool send(const char* command);
}  // namespace robotlink
