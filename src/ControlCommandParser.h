#pragma once

#include "ControlCommand.h"

#include <string_view>

namespace yadokaribot {

// Parse a POSE or FACE line with a single name. On failure out is unchanged.
bool parseNamedCommand(std::string_view text, ControlCommand& out);

}  // namespace yadokaribot
