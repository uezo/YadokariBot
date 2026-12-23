#pragma once

#include <cstdint>

namespace stick {

enum class Model : uint8_t { None, Hat, Mini };
struct Sample {
    Model model = Model::None;
    int x = 0;
    int y = 0;
    bool pressed = false;
};

void beginJoystick();
Sample readJoystick(uint32_t now);

}  // namespace stick
