#pragma once

#include <atomic>
#include <cassert>
#include <string>

enum wl_status_t { WL_DISCONNECTED, WL_CONNECTED, WL_CONNECT_FAILED, WL_NO_SSID_AVAIL, WL_CONNECTION_LOST };
constexpr int WIFI_STA = 1;

struct TestWiFi {
    int begins = 0;
    int disconnects = 0;
    int stationStops = 0;
    bool stationEnabled = false;
    bool joining = false;
    bool deferDisconnect = false;
    bool autoReconnect = false;
    bool sleep = true;
    std::string ssid;
    wl_status_t beginResult = WL_DISCONNECTED;
    std::atomic<wl_status_t> link{WL_DISCONNECTED};

    bool mode(int value) { assert(value == WIFI_STA); stationEnabled = true; return true; }
    bool enableSTA(bool enabled) {
        if (!enabled && stationEnabled) {
            assert(!autoReconnect);
            ++stationStops;
            joining = false;
            link = WL_DISCONNECTED;
        }
        stationEnabled = enabled;
        return true;
    }
    bool setSleep(bool enabled) { sleep = enabled; return true; }
    bool setAutoReconnect(bool enabled) { autoReconnect = enabled; return true; }
    bool disconnect() {
        ++disconnects;
        if (!deferDisconnect) link = WL_DISCONNECTED;
        return true;
    }
    wl_status_t begin(const char* name, const char*) {
        ++begins;
        // The driver rejects a new configuration while joining the previous AP.
        if (joining) return WL_CONNECT_FAILED;
        ssid = name;
        link = beginResult;
        return beginResult;
    }
    wl_status_t status() const { return link.load(); }
};

inline TestWiFi WiFi;
