// c++ -std=c++17 -Itests/host/network -Isrc tests/config_store_test.cpp src/ConfigStore.cpp -o /tmp/config_store_test && /tmp/config_store_test
#include "ConfigStore.h"
#include <Preferences.h>

#include <cassert>
#include <cstring>
#include <string_view>

using namespace yadokaribot;
using namespace nvs_test;

static Config load(bool expected = true) {
    Config cfg;
    std::strcpy(cfg.wifiSsid, "initial");
    std::strcpy(cfg.wifiPass, "initial-pass");
    std::strcpy(cfg.wsHost, "initial.invalid");
    std::strcpy(cfg.wsPath, "/initial");
    cfg.wsPort = 8080;
    cfg.wsUseSsl = false;
    assert(ConfigStore::load(cfg) == expected);
    return cfg;
}

static void wifi(const Config& cfg, std::string_view ssid = "initial", std::string_view pass = "initial-pass") {
    assert(cfg.wifiSsid == ssid && cfg.wifiPass == pass);
}

static void ws(const Config& cfg, std::string_view host = "initial.invalid", uint16_t port = 8080,
               std::string_view path = "/initial", bool ssl = false) {
    assert(cfg.wsHost == host && cfg.wsPort == port && cfg.wsPath == path && cfg.wsUseSsl == ssl);
}

static void testSaveAndFailure() {
    wifi(load(false));
    assert(ConfigStore::saveWifi("open", ""));
    assert(ConfigStore::saveWs("new.invalid", 1, "", true));
    assert(entries.size() == 2 && writes == 2);
    wifi(load(), "open", "");
    ws(load(), "new.invalid", 1, "/ws", true);

    const std::string ssid(32, 's'), pass(63, 'p'), host(127, 'h'), path = "/" + std::string(126, 'x');
    assert(ConfigStore::saveWifi(ssid.c_str(), pass.c_str()));
    assert(ConfigStore::saveWs(host.c_str(), 65535, path.c_str(), false));
    assert(!ConfigStore::saveWifi("", ""));
    assert(!ConfigStore::saveWifi((ssid + "s").c_str(), ""));
    assert(!ConfigStore::saveWifi("other", (pass + "p").c_str()));
    for (const char* invalid : {"", "ws://other", "wss://other", "https://other", "other/path"}) {
        assert(!ConfigStore::saveWs(invalid, 443, "/"));
    }
    assert(!ConfigStore::saveWs("other", 0, "/"));
    assert(!ConfigStore::saveWs((host + "h").c_str(), 443, "/"));
    assert(!ConfigStore::saveWs("other", 443, (path + "x").c_str()));
    failWrite = true;
    assert(!ConfigStore::saveWifi("other", ""));
    assert(!ConfigStore::saveWs("other", 443, "/"));
    assert(!ConfigStore::clear());
    failWrite = false;
    failBegin = true;
    assert(!ConfigStore::saveWifi("other", "") && !ConfigStore::clear());
    ws(load(false));
    failBegin = false;
    assert(writes == 4);
    wifi(load(), ssid, pass);
    ws(load(), host, 65535, path, false);
    assert(ConfigStore::clear() && entries.empty());
}

static void testSavedWsScheme() {
    // Older receivers saved the scheme from a BLE command in the host field.
    entries = {{"ws_host", "wss://server.invalid"}, {"ws_port", uint16_t{443}},
               {"ws_path", "/robot/ws"}, {"ws_ssl", uint8_t{1}}};
    const int before = writes;
    ws(load(), "server.invalid", 443, "/robot/ws", true);
    entries["ws_host"] = "ws://server.invalid";
    ws(load(), "server.invalid", 443, "/robot/ws", false);
    assert(writes == before);

    // Reproduce an existing ws_v1 record with a stale TLS flag.
    assert(ConfigStore::saveWs("server.invalid", 8443, "/robot/ws", false));
    auto& bytes = std::get<Blob>(entries.at("ws_v1"));
    std::memcpy(bytes.data(), "wss://server.invalid", sizeof("wss://server.invalid"));
    const auto original = entries;
    ws(load(), "server.invalid", 8443, "/robot/ws", true);
    assert(entries == original && writes == before + 1);

    for (const char* host : {"wss://", "https://example.com", "wss://ws://example.com", "ws://example.com/path"}) {
        std::memset(bytes.data(), 0, 128);
        std::memcpy(bytes.data(), host, std::strlen(host));
        ws(load(false));
    }
    assert(ConfigStore::clear());
}

static void testLegacyAndCorruption() {
    const int before = writes;
    entries = {{"wifi_ssid", "legacy"}, {"wifi_pass", ""}, {"ws_host", "legacy.invalid"},
               {"ws_path", "/old"}, {"ws_port", uint16_t{8443}}, {"ws_ssl", uint8_t{1}}};
    wifi(load(), "legacy", "");
    ws(load(), "legacy.invalid", 8443, "/old", true);
    const auto legacy = entries;
    for (const auto& [key, value] : legacy) {
        entries.erase(key);
        const auto cfg = load();
        if (key.find("wifi_") == 0) {
            wifi(cfg);
            ws(cfg, "legacy.invalid", 8443, "/old", true);
        } else {
            wifi(cfg, "legacy", "");
            ws(cfg);
        }
        entries[key] = value;
    }
    entries["wifi_ssid"] = std::string(33, 's');
    entries["ws_ssl"] = uint8_t{2};
    const auto invalid = load(false);
    wifi(invalid);
    ws(invalid);
    entries = legacy;
    entries["ws_port"] = uint16_t{0};
    ws(load());
    entries["ws_port"] = uint8_t{80};  // Right value range, wrong NVS type.
    ws(load());
    assert(writes == before);
    entries = legacy;

    // A present but unreadable new record must never resurrect the legacy values.
    assert(ConfigStore::saveWifi("current", "pass"));
    wifi(load(), "current", "pass");
    ws(load(), "legacy.invalid", 8443, "/old", true);
    assert(ConfigStore::saveWs("current.invalid", 9000, "/new", false));
    failRead = "wifi_v1";
    wifi(load());
    ws(load(), "current.invalid", 9000, "/new", false);
    failRead = "ws_v1";
    wifi(load(), "current", "pass");
    ws(load());
    failRead.clear();

    auto& wifiBytes = std::get<Blob>(entries.at("wifi_v1"));
    auto& wsBytes = std::get<Blob>(entries.at("ws_v1"));
    assert(wifiBytes.size() == 33 + 64 && wsBytes.size() == 128 + 128 + 3);
    wifiBytes.back() = 'x';  // Nonzero padding after the string terminator.
    wifi(load());
    wifiBytes.back() = 0;
    wsBytes.back() = 2;
    ws(load());
    wsBytes.back() = 0;
    wsBytes[256] = wsBytes[257] = 0;
    ws(load());
    wifiBytes.assign(wifiBytes.size(), 'x');  // Missing terminators.
    wsBytes.pop_back();
    const auto malformed = load(false);
    wifi(malformed);
    ws(malformed);
    assert(ConfigStore::clear() && entries.empty());
    ws(load(false));
}

static void testLegTrim() {
    const int before = writes;
    const LegTrim saved{-15, 1, -2, 15};
    Config cfg;
    assert(cfg.legTrimDeg == LegTrim{});
    const LegTrim defaults{1, 2, 3, 4};
    cfg.legTrimDeg = defaults;
    assert(!ConfigStore::load(cfg) && cfg.legTrimDeg == defaults);
    assert(ConfigStore::saveLegTrim(saved));
    assert((std::get<Blob>(entries.at("trim_v1")) == Blob{0xf1, 1, 0xfe, 15}));
    assert(load().legTrimDeg == saved);
    assert(!ConfigStore::saveLegTrim({0, 16, 0, 0}));
    assert(!ConfigStore::saveLegTrim({0, 0, -16, 0}));
    failWrite = true;
    assert(!ConfigStore::saveLegTrim({}));
    failWrite = false;
    assert(load().legTrimDeg == saved && writes == before + 1);

    // Reject the whole group on a bad read, retaining the caller's own calibration.
    failRead = "trim_v1";
    assert(!ConfigStore::load(cfg) && cfg.legTrimDeg == defaults);
    failRead.clear();
    assert(ConfigStore::saveWifi("open", ""));
    assert(ConfigStore::saveWs("new.invalid", 443, "/ws"));
    assert(load().legTrimDeg == saved);
    for (auto invalid : {Blob{1, 2, 3}, Blob{1, 2, 3, 4, 5}, Blob{1, 2, 3, 16}, Blob{0xf0, 2, 3, 4}}) {
        entries["trim_v1"] = invalid;
        assert(ConfigStore::load(cfg) && cfg.legTrimDeg == defaults);
        wifi(cfg, "open", "");
        ws(cfg, "new.invalid", 443, "/ws", true);
    }
    assert(writes == before + 3);
    assert(ConfigStore::saveLegTrim({}));
    assert(ConfigStore::load(cfg) && cfg.legTrimDeg == LegTrim{});
    wifi(cfg, "open", "");
    ws(cfg, "new.invalid", 443, "/ws", true);
    assert(ConfigStore::clear() && entries.empty());
}

int main() {
    testSaveAndFailure();
    testSavedWsScheme();
    testLegacyAndCorruption();
    testLegTrim();
}
