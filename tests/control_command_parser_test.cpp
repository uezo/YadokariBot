// c++ -std=c++17 -Isrc tests/control_command_parser_test.cpp src/ControlCommandParser.cpp -o /tmp/control_command_parser_test
#include "ControlCommandParser.h"

#include <cassert>
#include <string>

using namespace yadokaribot;

static_assert(static_cast<uint8_t>(ControlAction::StandNeutral) == 2);
static_assert(static_cast<uint8_t>(ControlAction::UnmuteMic) == 7);
static_assert(static_cast<uint8_t>(ControlAction::MuteMic) == 8);
static_assert(static_cast<uint8_t>(ControlAction::ToggleMicMute) == 9);
static_assert(static_cast<uint8_t>(ControlAction::SetWifiConfig) == 11);
static_assert(static_cast<uint8_t>(ControlAction::SetWsConfig) == 12);
static_assert(static_cast<uint8_t>(ControlAction::SetPose) == 13);

int main() {
    ControlCommand cmd;
    cmd.action = ControlAction::SetWsConfig;
    cmd.arg1[0] = 'a';
    cmd.arg2[0] = 'b';
    cmd.port = 1234;
    cmd.vx = 1;
    cmd.omega = -1;
    cmd.intensity = 0.5f;
    cmd.speakerVolume = 99;

    auto reject = [&](std::string_view text) {
        assert(!parseNamedCommand(text, cmd));
        assert(cmd.action == ControlAction::SetWsConfig);
        assert(std::string_view(cmd.arg1) == "a" && std::string_view(cmd.arg2) == "b");
        assert(cmd.port == 1234 && cmd.vx == 1 && cmd.omega == -1);
        assert(cmd.intensity == 0.5f && cmd.speakerVolume == 99);
    };
    for (auto invalid : {"", "F", "POSE", "face ", "POSE   ", "face \t", "Face happy",
                         "pOse prone", "MOVE 1", "face happy\n", "pose prone extra"}) {
        reject(invalid);
    }
    reject(std::string("FACE happy") + '\0' + "x");
    const std::string longest(sizeof(cmd.arg1) - 1, 'x');
    reject("POSE " + longest + "x");

    assert(parseNamedCommand("pose " + longest, cmd));
    assert(cmd.action == ControlAction::SetPose && cmd.arg1 == longest);
    assert(!cmd.arg2[0] && cmd.port == 443 && cmd.vx == 0 && cmd.omega == 0);
    assert(cmd.intensity == 1 && cmd.speakerVolume == 0);
    assert(parseNamedCommand("POSE wave_hand", cmd));
    assert(cmd.action == ControlAction::SetPose && std::string_view(cmd.arg1) == "wave_hand");
    assert(parseNamedCommand("FACE neutral", cmd));
    assert(cmd.action == ControlAction::SetFace && std::string_view(cmd.arg1) == "neutral");
    assert(parseNamedCommand("face happy", cmd));
    assert(cmd.action == ControlAction::SetFace && std::string_view(cmd.arg1) == "happy");
}
