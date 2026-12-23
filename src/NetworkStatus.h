#pragma once

#include <cstdint>

namespace yadokaribot {

// Public status only. These byte values are also used by the BLE v1 frame.
struct NetworkStatus {
    enum class Wifi : uint8_t {
        Unconfigured = 0, Connecting = 1, Connected = 2, NoSsid = 3, Failed = 4, Disconnected = 5
    };
    enum class WebSocket : uint8_t {
        Unconfigured = 0, WaitingForWifi = 1, Connecting = 2, Connected = 3, Disconnected = 4
    };
    enum class SaveResult : uint8_t { None = 0, Saved = 1, Failed = 2 };
    struct Save {
        uint8_t sequence = 0;
        SaveResult result = SaveResult::None;

        void record(bool saved) {
            ++sequence;  // Even repeated saves must be distinguishable, including wraparound.
            result = saved ? SaveResult::Saved : SaveResult::Failed;
        }
    };

    Wifi wifi = Wifi::Unconfigured;
    WebSocket ws = WebSocket::Unconfigured;
    Save wifiSave;
    Save wsSave;
};

}  // namespace yadokaribot
