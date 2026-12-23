#pragma once

#include <ConfigStore.h>
#include <MotionController.h>
#include <Unit8Servos4LegAdapter.h>
#include <cstdio>
#include <iterator>
#include <string_view>

namespace calibration {

// A BLE callback can enqueue this by value. Only the application loop talks to the bot and NVS.
struct Command {
    enum Kind { Invalid, Get, Set, Save, Undo, Reset } kind = Invalid;
    uint8_t leg = 0;
    int8_t degrees = 0;
};

inline Command parse(std::string_view args) {
    char upper[6];  // Longest argument is "FL -15".
    if (args.size() > sizeof(upper)) return {};
    for (size_t i = 0; i < args.size(); ++i) {
        const char c = args[i];
        upper[i] = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    }
    args = {upper, args.size()};
    if (args.empty() || args == "GET") return {Command::Get};
    if (args == "SAVE") return {Command::Save};
    if (args == "UNDO") return {Command::Undo};
    if (args == "RESET") return {Command::Reset};
    if (args.size() < 4 || args[2] != ' ') return {};
    auto number = args.substr(3);
    const bool negative = number.front() == '-';
    if (negative || number.front() == '+') number.remove_prefix(1);
    if (number.empty() || number.size() > 2) return {};
    int value = 0;
    for (char c : number) {
        if (c < '0' || c > '9') return {};
        value = value * 10 + c - '0';
    }
    if (value > yadokaribot::kMaxLegTrimDeg) return {};
    constexpr std::string_view legs[] = {"FL", "FR", "RL", "RR"};
    for (uint8_t i = 0; i < std::size(legs); ++i) {
        if (args.substr(0, 2) == legs[i]) {
            return {Command::Set, i, static_cast<int8_t>(negative ? -value : value)};
        }
    }
    return {};
}

enum class Source { Ble, Usb };
// Reserve space for any int8_t. Valid trims (±15°) still use three bytes each.
using Frame = char[sizeof("UTRIM S-128-128-128-128")];

struct Reply {
    char status;
    const char* message;

    // USB state updates must not acknowledge a pending BLE command. Both fit the default MTU.
    void format(Frame& frame, const yadokaribot::LegTrim& trim, Source source) const {
        std::snprintf(frame, sizeof(frame), "%s %c%+03d%+03d%+03d%+03d",
                      source == Source::Usb ? "UTRIM" : "TRIM", status, trim[0], trim[1], trim[2], trim[3]);
    }
};

class LegCalibration {
public:
    void begin(const yadokaribot::LegTrim& startup) { saved_ = startup; }

    Reply handle(Command cmd, yadokaribot::Unit8Servos4LegAdapter& body, yadokaribot::MotionController& motion) {
        if (cmd.kind == Command::Invalid || cmd.leg >= body.jointCount()) {
            return {'I', "Use TRIM <FL|FR|RL|RR> <-15..15> or GET/SAVE/UNDO/RESET"};
        }
        if (!body.isReady()) return {'U', "Servo driver unavailable"};
        if (cmd.kind != Command::Get && !motion.isAtNeutral()) {
            return {'B', "Return to neutral with n and wait, then retry"};
        }
        auto values = body.legTrim();
        if (cmd.kind == Command::Save) {
            if (!body.legTrimApplied()) return {'B', "Waiting for servo writes, retry SAVE"};
            if (values != saved_ && !yadokaribot::ConfigStore::saveLegTrim(values)) {
                return {'E', "Save failed, preview still active"};
            }
            saved_ = values;
            return {'S', "Saved"};
        }
        if (cmd.kind != Command::Get) {
            if (cmd.kind == Command::Undo) values = saved_;
            if (cmd.kind == Command::Reset) values = {};
            if (cmd.kind == Command::Set) values[cmd.leg] = cmd.degrees;
            if (!body.setLegTrim(values)) return {'I', "Invalid trim"};
            motion.standNeutral();
        }
        if (values != saved_) return {'D', "Preview, use TRIM SAVE to keep"};
        return {'S', "Matches startup settings"};
    }

private:
    yadokaribot::LegTrim saved_{};
};

}  // namespace calibration
