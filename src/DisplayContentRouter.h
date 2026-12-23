#pragma once

#include "DisplayCanvas.h"
#include "DisplayController.h"

#include <ArduinoJson.h>
#include <string>
#include <vector>

namespace yadokaribot {

// Both arguments are borrowed. Return false to use the message's fallback text.
using DisplayContentHandler = bool (*)(JsonObjectConst semantic, DisplayCanvas& canvas);

class DisplayContentRouter {
public:
    // Register at setup time, before the network task starts.
    bool onDisplayContent(const char* kind, DisplayContentHandler handler);
    bool show(DisplayController& display, const DisplayRequest& request, JsonObjectConst semantic) const;

private:
    struct Entry {
        std::string kind;
        DisplayContentHandler handler;
    };
    std::vector<Entry> entries_;
};

}  // namespace yadokaribot
