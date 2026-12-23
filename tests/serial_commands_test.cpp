// c++ -std=c++17 -Isrc -Iexamples/firmware/src tests/serial_commands_test.cpp src/ControlCommandParser.cpp -o /tmp/serial_commands_test
#include "SerialCommands.h"

#include <cassert>
#include <string>
#include <vector>

using namespace std::string_view_literals;
using serialcommands::Action;
using yadokaribot::ControlAction;

int main() {
    yadokaribot::ControlCommand cmd;
    auto control = [&](std::string_view line, ControlAction expected) {
        assert(serialcommands::parse(line, cmd) == Action::Control && cmd.action == expected);
    };
    control("w", ControlAction::Move);
    assert(cmd.vx == 1 && cmd.omega == 0);
    control("s", ControlAction::Move);
    assert(cmd.vx == -1 && cmd.omega == 0);
    control("a", ControlAction::Move);
    assert(cmd.vx == 0 && cmd.omega == -1);
    control("d", ControlAction::Move);
    assert(cmd.vx == 0 && cmd.omega == 1);
    control("c", ControlAction::Crouch);
    control("x", ControlAction::Dance);
    control("u", ControlAction::Wiggle);
    assert(cmd.intensity == 0.7f);
    control("n", ControlAction::StandNeutral);
    control("m", ControlAction::ToggleMicMute);
    control("POSE wave_hand", ControlAction::SetPose);
    assert(cmd.arg1 == "wave_hand"sv);
    control("face happy", ControlAction::SetFace);
    assert(cmd.arg1 == "happy"sv);
    assert(serialcommands::parse("f", cmd) == Action::Flip);
    assert(serialcommands::parse("r", cmd) == Action::Upright);
    assert(serialcommands::parse("i", cmd) == Action::Status);
    assert(serialcommands::parse("?", cmd) == Action::Help);
    assert(serialcommands::parse("HELD ON", cmd) == Action::HeldOn);
    assert(serialcommands::parse("HELD OFF", cmd) == Action::HeldOff);
    assert(serialcommands::parse("HELD ON ", cmd) == Action::Ignore);
    assert(serialcommands::parse("HELD SLEEP 10", cmd) == Action::HeldSleep);
    assert(serialcommands::parseSleepDelayMs("HELD SLEEP 10") == 10000);
    assert(serialcommands::parseSleepDelayMs("HELD SLEEP 60") == 60000);
    assert(serialcommands::parseSleepDelayMs("HELD SLEEP 1") == 1000);
    assert(serialcommands::parseSleepDelayMs("HELD SLEEP 4294967") == 4294967000u);
    for (auto line : {"HELD SLEEP", "HELD SLEEP ", "HELD SLEEP 0", "HELD SLEEP -1", "HELD SLEEP +1",
                      "HELD SLEEP 1.5", "HELD SLEEP  10", "HELD SLEEP 10 ", "HELD SLEEP 10 extra",
                      "HELD SLEEP 4294968", "HELD SLEEP 4294967297"}) {
        assert(serialcommands::parse(line, cmd) == Action::HeldSleep);
        assert(!serialcommands::parseSleepDelayMs(line));
    }
    for (auto line : {"HELD SLEEPY 10", "HELD SLEEP10", "10"}) {
        assert(serialcommands::parse(line, cmd) == Action::Ignore);
        assert(!serialcommands::parseSleepDelayMs(line));
    }
    assert(serialcommands::parse("GESTURE twitch", cmd) == Action::Gesture);
    using yadokaribot::SmallGesture;
    assert(serialcommands::parseGesture("twitch") == SmallGesture::Twitch);
    assert(serialcommands::parseGesture("fidget") == SmallGesture::Fidget);
    assert(serialcommands::parseGesture("stretch") == SmallGesture::Stretch);
    assert(serialcommands::parseGesture("tuck") == SmallGesture::Tuck);
    assert(serialcommands::parseGesture("breathe") == SmallGesture::Breathe);
    assert(!serialcommands::parseGesture("wiggle"));
    assert(!serialcommands::parseGesture("tuck extra"));
    for (auto text : {"TRIM", "trim", "TRIM FL -1", "trim rr +2", "TRIM SAVE", "TRIM UNDO", "TRIM RESET"}) {
        assert(serialcommands::parse(text, cmd) == Action::Trim);
    }
    assert(serialcommands::parse("TRIMMER", cmd) == Action::Ignore);
    assert(serialcommands::parse("t こんにちは", cmd) == Action::Invoke);
    for (char key : "wsadcxunmfri?"sv) {
        assert(serialcommands::parse(std::string(1, key) + " ", cmd) == Action::Ignore);
    }
    for (auto text : {"", "walk", "stop", "dance", "mic", "face", "face ", "face happy extra", "POSE ", "t", "??"}) {
        assert(serialcommands::parse(text, cmd) == Action::Ignore);
    }

    serialcommands::LineReader reader;
    std::vector<std::string> lines;
    auto feed = [&](std::string_view bytes) {
        for (char c : bytes) {
            if (const char* line = reader.push(c)) lines.emplace_back(line);
        }
    };
    feed("\r\nw\r\nPO");
    feed("SE prone\nm\0w\r\n\0f\nt text\0i\n"sv);
    const std::string longest = "t " + std::string(253, 'a');
    feed(longest + "\n" + longest + "x\n");
    feed(std::string(512, 'w'));
    feed("m\r?\n");
    assert((lines == std::vector<std::string>{"w", "POSE prone", longest, "?"}));
}
