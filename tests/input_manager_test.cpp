// c++ -std=c++17 -Isrc tests/input_manager_test.cpp src/InputManager.cpp -o /tmp/input_manager_test && /tmp/input_manager_test
#include "InputManager.h"

#include <cassert>
#include <deque>

using namespace yadokaribot;

struct Input : InputAdapter {
    bool available = true;
    bool held = false;
    unsigned updates = 0, polls = 0;
    std::deque<ControlAction> queue;

    bool begin() override { return available; }
    void update() override { ++updates; }
    const char* name() const override { return "test"; }
    bool pollCommand(ControlCommand& out) override {
        ++polls;
        if (held) {
            out.action = ControlAction::Move;
            return true;
        }
        if (queue.empty()) return false;
        out.action = queue.front();
        queue.pop_front();
        return true;
    }
};

static void checkInitialization() {
    Input missing, ready;
    missing.available = false;
    missing.queue.push_back(ControlAction::Dance);
    ready.queue.push_back(ControlAction::StandNeutral);
    InputManager manager;
    assert(manager.addAdapter(&missing) && manager.addAdapter(&ready));
    assert(!manager.beginAll());
    manager.updateAll();
    ControlCommand cmd;
    assert(!missing.updates && !missing.polls);
    assert(manager.pollCommand(cmd) && cmd.action == ControlAction::StandNeutral);
    assert(!manager.pollCommand(cmd));
    assert(!missing.polls && ready.updates == 1);

    // Reconnecting the device alone cannot replace a successful initialization.
    missing.available = true;
    manager.updateAll();
    assert(!manager.pollCommand(cmd) && !missing.updates && !missing.polls);
    assert(manager.beginAll());
    manager.updateAll();
    assert(missing.updates == 1);
    assert(manager.pollCommand(cmd) && cmd.action == ControlAction::Dance);
    assert(!manager.pollCommand(cmd));
}

static void checkBoundedDrain() {
    constexpr auto limit = InputManager::kMaxCommandsPerAdapter;
    Input joystick, buttons;
    joystick.held = true;
    buttons.queue = {ControlAction::StandNeutral, ControlAction::MuteMic, ControlAction::SetVolume,
                     ControlAction::Move, ControlAction::Crouch, ControlAction::Dance, ControlAction::SetFace};
    const auto burst = buttons.queue;
    InputManager manager;
    assert(manager.addAdapter(&joystick) && manager.addAdapter(&buttons));
    assert(manager.beginAll());
    manager.updateAll();
    ControlCommand cmd;
    // A held input must yield to the next adapter within the same update.
    for (unsigned i = 0; i < limit; ++i) {
        assert(manager.pollCommand(cmd) && cmd.action == ControlAction::Move);
    }
    for (auto expected : burst) assert(manager.pollCommand(cmd) && cmd.action == expected);
    assert(!manager.pollCommand(cmd) && joystick.polls == limit);

    // More than one update's worth of queued commands stays on the adapter.
    joystick.held = false;
    joystick.queue.assign(limit, ControlAction::Dance);
    joystick.queue.push_back(ControlAction::Wiggle);
    manager.updateAll();
    for (unsigned i = 0; i < limit; ++i) {
        assert(manager.pollCommand(cmd) && cmd.action == ControlAction::Dance);
    }
    assert(!manager.pollCommand(cmd) && joystick.queue.size() == 1);
    manager.updateAll();
    assert(manager.pollCommand(cmd) && cmd.action == ControlAction::Wiggle);
    assert(!manager.pollCommand(cmd));
}

int main() {
    checkInitialization();
    checkBoundedDrain();
}
