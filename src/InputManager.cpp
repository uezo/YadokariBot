#include "InputManager.h"

namespace yadokaribot {

bool InputManager::addAdapter(InputAdapter* adapter) {
    if (!adapter || count_ >= kMaxAdapters) return false;
    inputs_[count_++].adapter = adapter;
    return true;
}

bool InputManager::beginAll() {
    bool allReady = true;
    for (uint8_t i = 0; i < count_; ++i) {
        auto& input = inputs_[i];
        input.ready = input.adapter->begin();
        input.remaining = input.ready ? kMaxCommandsPerAdapter : 0;
        if (!input.ready) allReady = false;
    }
    return allReady;
}

void InputManager::updateAll() {
    for (uint8_t i = 0; i < count_; ++i) {
        auto& input = inputs_[i];
        if (!input.ready) continue;
        input.adapter->update();
        input.remaining = kMaxCommandsPerAdapter;
    }
}

bool InputManager::pollCommand(ControlCommand& out) {
    for (uint8_t i = 0; i < count_; ++i) {
        auto& input = inputs_[i];
        if (!input.remaining) continue;
        if (input.adapter->pollCommand(out)) {
            --input.remaining;
            return true;
        }
        input.remaining = 0;
    }
    return false;
}

}  // namespace yadokaribot
