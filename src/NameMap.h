#pragma once

#include <string>
#include <strings.h>
#include <vector>

namespace yadokaribot {

// Setup owns the aliases. The receiver only reads them and never stores JSON strings.
template <typename T>
class NameMap {
public:
    using Resolver = bool (*)(const char*, T&);
    explicit NameMap(Resolver native) : native_(native) {}

    bool add(const char* serverName, const char* botName) {
        T value;
        if (!serverName || !*serverName || !native_(botName, value)) return false;
        for (auto& entry : aliases_) {
            if (strcasecmp(entry.name.c_str(), serverName) == 0) {
                entry.value = value;
                return true;
            }
        }
        aliases_.push_back({serverName, value});
        return true;
    }

    bool resolve(const char* name, T& out) const {
        if (!name || !*name) return false;
        for (const auto& entry : aliases_) {
            if (strcasecmp(entry.name.c_str(), name) == 0) {
                out = entry.value;
                return true;
            }
        }
        return native_(name, out);
    }

private:
    struct Entry {
        std::string name;
        T value;
    };
    Resolver native_;
    std::vector<Entry> aliases_;
};

}  // namespace yadokaribot
