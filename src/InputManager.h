#pragma once

#include "InputAdapter.h"

#include <cstdint>

namespace yadokaribot {

class InputManager {
public:
    static constexpr uint8_t kMaxAdapters = 4;
    static constexpr uint8_t kMaxCommandsPerAdapter = 8;

    bool addAdapter(InputAdapter* adapter);
    // False if any input failed. Successfully initialized inputs still run.
    bool beginAll();
    // Start a new polling cycle. Drain each input in registration order up
    // to kMaxCommandsPerAdapter, leaving any excess queued for the next cycle.
    void updateAll();
    bool pollCommand(ControlCommand& out);

    uint8_t adapterCount() const { return count_; }

private:
    struct Input {
        InputAdapter* adapter = nullptr;
        bool ready = false;
        uint8_t remaining = 0;
    };
    Input inputs_[kMaxAdapters];
    uint8_t count_ = 0;
};

}  // namespace yadokaribot
