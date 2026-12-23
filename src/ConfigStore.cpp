#include "ConfigStore.h"
#include "WsHost.h"

#include <Preferences.h>
#include <algorithm>
#include <cstring>

namespace yadokaribot {
namespace {

// One committed NVS value per group. The key versions the on-disk layout.
// Use zero-padded byte fields, independent of Config's layout and compiler ABI.
constexpr char kWifiKey[] = "wifi_v1";
constexpr char kWsKey[] = "ws_v1";
constexpr char kLegTrimKey[] = "trim_v1";

struct WifiV1 {
    char ssid[33];
    char pass[64];
};

struct WsV1 {
    char host[128];
    char path[128];
    uint8_t portLo;
    uint8_t portHi;
    uint8_t useSsl;
};

static_assert(sizeof(WifiV1) == 97 && sizeof(WsV1) == 259);
static_assert(sizeof(LegTrim) == 4);  // One signed byte per channel.
static_assert(sizeof(Config::wifiSsid) >= sizeof(WifiV1::ssid) &&
              sizeof(Config::wifiPass) >= sizeof(WifiV1::pass) &&
              sizeof(Config::wsHost) >= sizeof(WsV1::host) &&
              sizeof(Config::wsPath) >= sizeof(WsV1::path));

template <size_t N>
bool copyField(char (&dest)[N], const char* text) {
    const size_t length = strnlen(text, N);
    if (length == N) return false;
    std::memcpy(dest, text, length + 1);
    return true;
}

template <size_t N>
bool validField(const char (&text)[N]) {
    const size_t length = strnlen(text, N);
    return length < N && std::all_of(text + length, text + N, [](char c) { return c == '\0'; });
}

template <typename Record>
bool writeRecord(const char* key, const Record& record) {
    Preferences prefs;
    if (!prefs.begin(ConfigStore::kNamespace, false)) return false;
    const bool saved = prefs.putBytes(key, &record, sizeof(record)) == sizeof(record);
    prefs.end();
    return saved;
}

template <typename Record>
bool readRecord(Preferences& prefs, const char* key, Record& record) {
    return prefs.getBytesLength(key) == sizeof(record) &&
           prefs.getBytes(key, &record, sizeof(record)) == sizeof(record);
}

bool loadWifi(Preferences& prefs, Config& config) {
    WifiV1 wifi{};
    if (prefs.isKey(kWifiKey)) {
        if (!readRecord(prefs, kWifiKey, wifi)) return false;
    } else {
        // The legacy getString overload counts the NUL even for an empty password.
        if (!prefs.isKey("wifi_ssid") ||
            !prefs.getString("wifi_ssid", wifi.ssid, sizeof(wifi.ssid)) ||
            !prefs.getString("wifi_pass", wifi.pass, sizeof(wifi.pass))) return false;
    }
    if (!wifi.ssid[0] || !validField(wifi.ssid) || !validField(wifi.pass)) return false;
    strlcpy(config.wifiSsid, wifi.ssid, sizeof(config.wifiSsid));
    strlcpy(config.wifiPass, wifi.pass, sizeof(config.wifiPass));
    return true;
}

bool loadWs(Preferences& prefs, Config& config) {
    WsV1 ws{};
    uint16_t port;
    if (prefs.isKey(kWsKey)) {
        if (!readRecord(prefs, kWsKey, ws)) return false;
        port = ws.portLo | (static_cast<uint16_t>(ws.portHi) << 8);
    } else {
        if (!prefs.isKey("ws_host") ||
            !prefs.getString("ws_host", ws.host, sizeof(ws.host)) ||
            !prefs.getString("ws_path", ws.path, sizeof(ws.path))) return false;
        port = prefs.getUShort("ws_port", 0);
        ws.useSsl = prefs.getUChar("ws_ssl", 0xff);  // putBool stores a byte.
    }
    if (!validField(ws.host) || !validField(ws.path) || !port || ws.useSsl > 1) return false;
    // Older firmware stored the BLE scheme in the host. Recover both formats
    // in memory without rewriting NVS or changing the saved port and path.
    const auto host = parseWsHost(ws.host);
    if (host.name.empty()) return false;
    strlcpy(config.wsHost, host.name.data(), sizeof(config.wsHost));
    strlcpy(config.wsPath, ws.path[0] ? ws.path : "/ws", sizeof(config.wsPath));
    config.wsPort = port;
    config.wsUseSsl = host.useSsl.value_or(ws.useSsl != 0);
    return true;
}

bool loadLegTrim(Preferences& prefs, Config& config) {
    LegTrim values{};
    if (!prefs.isKey(kLegTrimKey) || !readRecord(prefs, kLegTrimKey, values) || !validLegTrim(values)) return false;
    config.legTrimDeg = values;
    return true;
}

}  // namespace

bool ConfigStore::load(Config& config) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) return false;
    const bool wifi = loadWifi(prefs, config);
    const bool ws = loadWs(prefs, config);
    const bool trim = loadLegTrim(prefs, config);
    prefs.end();
    return wifi || ws || trim;
}

bool ConfigStore::saveWifi(const char* ssid, const char* pass) {
    WifiV1 wifi{};
    if (!ssid || !*ssid || !copyField(wifi.ssid, ssid) || !copyField(wifi.pass, pass ? pass : "")) return false;
    return writeRecord(kWifiKey, wifi);
}

bool ConfigStore::saveWs(const char* host, uint16_t port, const char* path, bool useSsl) {
    WsV1 ws{};
    if (!host || !port || !copyField(ws.host, host)) return false;
    const auto parsed = parseWsHost(ws.host);
    if (parsed.name.empty() || parsed.useSsl.has_value()) return false;
    if (!copyField(ws.path, (path && *path) ? path : "/ws")) return false;
    ws.portLo = static_cast<uint8_t>(port);
    ws.portHi = static_cast<uint8_t>(port >> 8);
    ws.useSsl = useSsl;
    return writeRecord(kWsKey, ws);
}

bool ConfigStore::saveLegTrim(const LegTrim& values) {
    return validLegTrim(values) && writeRecord(kLegTrimKey, values);
}

bool ConfigStore::clear() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    const bool cleared = prefs.clear();
    prefs.end();
    return cleared;
}

}  // namespace yadokaribot
