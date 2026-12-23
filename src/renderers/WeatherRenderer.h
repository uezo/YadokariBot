#pragma once

#include "DisplayCanvas.h"

#include <ArduinoJson.h>

namespace yadokaribot::renderers {

bool renderWeather(JsonObjectConst content, DisplayCanvas& canvas);

}  // namespace yadokaribot::renderers
