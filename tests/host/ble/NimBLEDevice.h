#pragma once

// GATT in memory for BleController host tests.
#include <cstdint>
#include <map>
#include <memory>
#include <string>

namespace NIMBLE_PROPERTY {
constexpr unsigned READ = 1, WRITE = 2, WRITE_NR = 4, NOTIFY = 8;
}

struct NimBLEConnInfo {};
struct NimBLEServer;
class NimBLECharacteristic;
struct NimBLEServerCallbacks {
    virtual ~NimBLEServerCallbacks() = default;
    virtual void onConnect(NimBLEServer*, NimBLEConnInfo&) {}
    virtual void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) {}
};
struct NimBLECharacteristicCallbacks {
    virtual ~NimBLECharacteristicCallbacks() = default;
    virtual void onRead(NimBLECharacteristic*, NimBLEConnInfo&) {}
    virtual void onWrite(NimBLECharacteristic*, NimBLEConnInfo&) {}
};

class NimBLECharacteristic {
public:
    std::unique_ptr<NimBLECharacteristicCallbacks> callbacks;
    unsigned properties = 0;
    unsigned notifications = 0;
    std::string value;
    std::string lastNotification;

    void setCallbacks(NimBLECharacteristicCallbacks* cb) { callbacks.reset(cb); }
    void setValue(const char* text) { value = text; }
    void setValue(uint8_t byte) { value.assign(1, static_cast<char>(byte)); }
    void setValue(const uint8_t* data, size_t len) { value.assign(reinterpret_cast<const char*>(data), len); }
    const std::string& getValue() const { return value; }
    bool notify() { lastNotification = value; ++notifications; return true; }
    bool notify(const uint8_t* data, size_t len) {
        lastNotification.assign(reinterpret_cast<const char*>(data), len);
        ++notifications;
        return true;
    }
};

struct NimBLEService {
    std::map<std::string, NimBLECharacteristic> characteristics;
    NimBLECharacteristic* createCharacteristic(const char* uuid, unsigned props, int = 0) {
        auto& c = characteristics[uuid];
        c.properties = props;
        return &c;
    }
};
struct NimBLEServer {
    std::unique_ptr<NimBLEServerCallbacks> callbacks;
    NimBLEService service;
    void setCallbacks(NimBLEServerCallbacks* cb) { callbacks.reset(cb); }
    NimBLEService* createService(const char*) { return &service; }
};
struct NimBLEAdvertisementData {
    std::string name;
    bool complete = true;
    bool setName(const std::string& value, bool isComplete = true) {
        if (value.size() > 29) return false;
        name = value;
        complete = isComplete;
        return true;
    }
};
struct NimBLEAdvertising {
    bool startOk = true;
    bool responseOk = true;
    bool scanEnabled = false;
    NimBLEAdvertisementData response;
    unsigned services = 0;
    std::string serviceUuid;
    bool addServiceUUID(const char* uuid) { serviceUuid = uuid; ++services; return true; }
    void enableScanResponse(bool enabled) { scanEnabled = enabled; }
    bool setScanResponseData(const NimBLEAdvertisementData& data) {
        if (!responseOk) return false;
        response = data;
        return true;
    }
    bool start() { return startOk; }
};
struct NimBLEDevice {
    static inline NimBLEServer server;
    static inline NimBLEAdvertising advertising;
    static inline bool initOk = true;
    static inline std::string deviceName;
    static bool init(const char* name) { deviceName = name; return initOk; }
    static NimBLEServer* createServer() { return &server; }
    static NimBLEAdvertising* getAdvertising() { return &advertising; }
    static bool startAdvertising() { return true; }
};
