#pragma once

#include "Language.h"
#include <string_view>

namespace stick {

// A passive scan may see the service UUID without the name in the scan response.
inline bool matchesAutoConnectName(std::string_view name) {
    constexpr std::string_view prefix = "Yadokari";
    return name.empty() || name.substr(0, prefix.size()) == prefix;
}

// The optional network status read can outlive the BLE link. Keep the previous
// reconnect target until discovery has finished on a live connection.
template<class Address, class Connected, class WatchNetwork>
bool finishDiscovery(Address& reconnectTarget, const Address& candidate,
                     Connected connected, WatchNetwork watchNetwork) {
    if (!connected()) return false;
    watchNetwork();
    if (!connected()) return false;
    reconnectTarget = candidate;
    return true;
}

// Stable slots while the picker is open. BLE scan results may change order.
struct Target {
    char address[18]{};
    uint8_t type = 0;
    int rssi = 0;
    bool connected = false;
    bool saved = false;
    bool visible = false;
};

struct Targets {
    static constexpr int Capacity = 16;
    Target rows[Capacity]{};
    int count = 0;
    int requested = -1;
    Text status = Text::None;
};

}  // namespace stick
