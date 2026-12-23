#pragma once

#include "Controller.h"
#include "Microphone.h"
#include "Network.h"

namespace stick {
void beginScreen();
void drawScreen(const Controller& control, Model model, bool linked, uint32_t now,
                const Dictionary& ui, int led = -1, MicState mic = MicState::Unavailable,
                Network network = {});
}  // namespace stick
