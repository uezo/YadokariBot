#pragma once

#include <optional>
#include <string_view>

namespace yadokaribot {

struct WsHost {
    std::string_view name;
    std::optional<bool> useSsl;
};

// BLE supplies the port and path separately. A bare host leaves TLS unspecified.
inline WsHost parseWsHost(std::string_view host) {
    std::optional<bool> useSsl;
    if (host.substr(0, 6) == "wss://") {
        host.remove_prefix(6);
        useSsl = true;
    } else if (host.substr(0, 5) == "ws://") {
        host.remove_prefix(5);
        useSsl = false;
    }
    if (host.empty() || host.find('/') != host.npos) return {};
    return {host, useSsl};
}

}  // namespace yadokaribot
