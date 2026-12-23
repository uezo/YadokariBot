#pragma once

#include "Config.h"

namespace yadokaribot {

// Persistent NVS storage for Wi-Fi, AIAvatarKit server settings and leg trim (ESP32 Preferences).
class ConfigStore {
public:
    static constexpr const char* kNamespace = "yadokari";

    // Each complete, valid group overrides the caller's defaults independently.
    // Returns true if at least one group loaded. Reading never migrates or writes data.
    static bool load(Config& config);
    // A save validates and writes one complete group. Empty Wi-Fi passwords are valid.
    static bool saveWifi(const char* ssid, const char* pass);
    // Pass a bare host. The port, path and TLS setting are stored separately.
    static bool saveWs(const char* host, uint16_t port, const char* path, bool useSsl = true);
    static bool saveLegTrim(const LegTrim& values);
    // Erases both current and legacy keys in the Yadokari namespace.
    static bool clear();
};

}  // namespace yadokaribot
