#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>

namespace stick {
enum class LinkState : uint8_t {
    Unknown, Unconfigured, Connecting, Connected, NoSsid, Failed, Disconnected, WaitingForWifi
};

struct Network {
    LinkState wifi = LinkState::Unknown;
    LinkState ws = LinkState::Unknown;
};

constexpr bool operator==(Network a, Network b) {
    return a.wifi == b.wifi && a.ws == b.ws;
}
constexpr bool operator!=(Network a, Network b) { return !(a == b); }

// BLE v1 uses different state numbers for Wi-Fi and WebSocket. The last
// four bytes are two (sequence, result) pairs for saves made by other clients.
constexpr Network decodeNetwork(const uint8_t* data, size_t size) {
    constexpr LinkState wifi[] = {
        LinkState::Unconfigured, LinkState::Connecting, LinkState::Connected,
        LinkState::NoSsid, LinkState::Failed, LinkState::Disconnected
    };
    constexpr LinkState ws[] = {
        LinkState::Unconfigured, LinkState::WaitingForWifi, LinkState::Connecting,
        LinkState::Connected, LinkState::Disconnected
    };
    if (!data || size != 7 || data[0] != 1 ||
        data[1] >= std::size(wifi) || data[2] >= std::size(ws) ||
        data[4] > 2 || data[6] > 2) return {};
    return {wifi[data[1]], ws[data[2]]};
}
}  // namespace stick
