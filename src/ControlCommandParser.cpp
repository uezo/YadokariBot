#include "ControlCommandParser.h"

#include <cstring>

namespace yadokaribot {

bool parseNamedCommand(std::string_view text, ControlCommand& out) {
    const auto prefix = text.substr(0, 5);
    ControlAction action;
    if (prefix == "POSE " || prefix == "pose ") {
        action = ControlAction::SetPose;
    } else if (prefix == "FACE " || prefix == "face ") {
        action = ControlAction::SetFace;
    } else {
        return false;
    }

    const auto name = text.substr(prefix.size());
    if (name.empty() || name.size() >= sizeof(out.arg1)) return false;
    for (unsigned char c : name) {
        if (c <= ' ' || c == 0x7f) return false;
    }

    ControlCommand cmd;
    cmd.action = action;
    std::memcpy(cmd.arg1, name.data(), name.size());
    out = cmd;
    return true;
}

}  // namespace yadokaribot
