#pragma once

#include "ControlCommand.h"

namespace yadokaribot {

class InputAdapter {
public:
    virtual ~InputAdapter() = default;

    // Returning false disables updates and polling until the next beginAll().
    virtual bool begin() = 0;
    virtual void update() = 0;
    virtual const char* name() const = 0;
    virtual bool isConnected() const { return false; }
    // Return one command without blocking. False ends polling for this cycle.
    virtual bool pollCommand(ControlCommand& out) = 0;
};

}  // namespace yadokaribot
