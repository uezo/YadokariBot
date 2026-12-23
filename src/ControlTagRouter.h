#pragma once

#include <ArduinoJson.h>
#include <string>
#include <vector>

namespace yadokaribot {

// Attributes are borrowed from the current WebSocket message.
using ControlTagHandler = void (*)(JsonObjectConst attributes);

class ControlTagRouter {
public:
    bool onControlTag(const char* name, ControlTagHandler handler) {
        if (!name || !*name || !handler) return false;
        for (auto& entry : entries_) {
            if (entry.name == name) {
                entry.handler = handler;
                return true;
            }
        }
        entries_.push_back({name, handler});
        return true;
    }

    void dispatch(JsonArrayConst tags) const {
        if (entries_.empty()) return;
        for (JsonObjectConst tag : tags) {
            const JsonString name = tag["name"].as<JsonString>();
            const JsonObjectConst attributes = tag["attributes"].as<JsonObjectConst>();
            if (!name.size() || !attributes) continue;
            for (const auto& entry : entries_) {
                if (entry.name.size() == name.size() && entry.name == name.c_str()) {
                    entry.handler(attributes);
                    break;
                }
            }
        }
    }

private:
    struct Entry {
        std::string name;
        ControlTagHandler handler;
    };
    std::vector<Entry> entries_;
};

}  // namespace yadokaribot
