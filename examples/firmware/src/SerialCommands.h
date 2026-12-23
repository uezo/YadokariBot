#pragma once

#include <ControlCommandParser.h>
#include <MotionController.h>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string_view>

namespace serialcommands {

class LineReader {
public:
    // A completed line stays valid until the next byte arrives.
    const char* push(char byte) {
        if (byte == '\r' || byte == '\n') {
            const bool valid = !discard_ && size_ > 0;
            line_[size_] = '\0';
            size_ = 0;
            discard_ = false;
            return valid ? line_ : nullptr;
        }
        // Reject the whole line, including any valid-looking prefix or suffix.
        if (byte == '\0' || size_ == sizeof(line_) - 1) discard_ = true;
        if (!discard_) line_[size_++] = byte;
        return nullptr;
    }

private:
    char line_[256];
    std::size_t size_ = 0;
    bool discard_ = false;
};

enum class Action { Ignore, Control, Invoke, Flip, Upright, Status, Help, Trim, HeldOn, HeldOff, Gesture, HeldSleep };

inline constexpr std::string_view kSleepPrefix = "HELD SLEEP ";

inline std::optional<uint32_t> parseSleepDelayMs(std::string_view line) {
    if (line.substr(0, kSleepPrefix.size()) != kSleepPrefix) return std::nullopt;
    uint32_t seconds = 0;
    for (char c : line.substr(kSleepPrefix.size())) {
        if (c < '0' || c > '9') return std::nullopt;
        seconds = seconds * 10 + (c - '0');
        if (seconds > UINT32_MAX / 1000) return std::nullopt;
    }
    if (!seconds) return std::nullopt;
    return seconds * 1000;
}

inline constexpr const char* kGestureNames[] = {"twitch", "fidget", "stretch", "tuck", "breathe"};
static_assert(std::size(kGestureNames) == static_cast<size_t>(yadokaribot::SmallGesture::Breathe) + 1);

inline std::optional<yadokaribot::SmallGesture> parseGesture(std::string_view name) {
    for (size_t i = 0; i < std::size(kGestureNames); ++i) {
        if (name == kGestureNames[i]) return static_cast<yadokaribot::SmallGesture>(i);
    }
    return std::nullopt;
}

inline Action parse(std::string_view line, yadokaribot::ControlCommand& out) {
    using yadokaribot::ControlAction;
    if (line.size() != 1) {
        if (line.substr(0, 2) == "t ") return Action::Invoke;
        if (line == "HELD ON") return Action::HeldOn;
        if (line == "HELD OFF") return Action::HeldOff;
        if (line == "HELD SLEEP" || line.substr(0, kSleepPrefix.size()) == kSleepPrefix) return Action::HeldSleep;
        if (line.substr(0, 8) == "GESTURE ") return Action::Gesture;
        if (line == "TRIM" || line == "trim" || line.substr(0, 5) == "TRIM " || line.substr(0, 5) == "trim ") {
            return Action::Trim;
        }
        return yadokaribot::parseNamedCommand(line, out) ? Action::Control : Action::Ignore;
    }
    yadokaribot::ControlCommand cmd;
    switch (line[0]) {
        case 'w': cmd.action = ControlAction::Move; cmd.vx = 1.0f; break;
        case 's': cmd.action = ControlAction::Move; cmd.vx = -1.0f; break;
        case 'a': cmd.action = ControlAction::Move; cmd.omega = -1.0f; break;
        case 'd': cmd.action = ControlAction::Move; cmd.omega = 1.0f; break;
        case 'c': cmd.action = ControlAction::Crouch; break;
        case 'x': cmd.action = ControlAction::Dance; break;
        case 'u': cmd.action = ControlAction::Wiggle; cmd.intensity = 0.7f; break;
        case 'n': cmd.action = ControlAction::StandNeutral; break;
        case 'm': cmd.action = ControlAction::ToggleMicMute; break;
        case 'f': return Action::Flip;
        case 'r': return Action::Upright;
        case 'i': return Action::Status;
        case '?': return Action::Help;
        default: return Action::Ignore;
    }
    out = cmd;
    return Action::Control;
}

}  // namespace serialcommands
