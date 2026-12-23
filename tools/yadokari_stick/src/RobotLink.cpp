#include "RobotLink.h"
#include "Menu.h"
#include "Volume.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>

namespace robotlink {
namespace {
const NimBLEUUID serviceId("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
const NimBLEUUID rxId("6E400002-B5A3-F393-E0A9-E50E24DCCA9E");
const NimBLEUUID txId("6E400003-B5A3-F393-E0A9-E50E24DCCA9E");
const NimBLEUUID volumeId("6E400004-B5A3-F393-E0A9-E50E24DCCA9E");
const NimBLEUUID micId("6E400005-B5A3-F393-E0A9-E50E24DCCA9E");
const NimBLEUUID networkId("6E400006-B5A3-F393-E0A9-E50E24DCCA9E");

NimBLEClient* client = nullptr;
NimBLEScan* scan = nullptr;
NimBLERemoteCharacteristic* rx = nullptr;
using stick::Text;
using stick::Targets;
using stick::MicState;
Preferences* storage = nullptr;
NimBLEAddress saved{};  // Only an explicit, verified choice is persisted.
NimBLEAddress robot{};  // Also locks a first automatic connection until reboot.
std::atomic<int> appliedLed{-1};
bool txNotifications = false;
NimBLERemoteCharacteristic* volumeReport = nullptr;
NimBLERemoteCharacteristic* micReport = nullptr;
std::atomic<MicState> appliedMic{MicState::Unavailable};
std::atomic<uint32_t> micSession{0};
MicState requestedMic = MicState::Unavailable;
uint32_t micRequestAt = 0;

// One NVS write keeps the 48-bit MAC and its BLE address type together.
constexpr char kRobotKey[] = "robot";
NimBLEAddress loadRobot() {
    const uint64_t value = storage ? storage->getULong64(kRobotKey, 0) : 0;
    const uint64_t mac = value & 0xffffffffffffULL;
    if (!mac || (value >> 48) > 3) return {};
    return NimBLEAddress(mac, static_cast<uint8_t>(value >> 48));
}

bool rememberRobot() {
    if (!connected()) return false;
    if (saved == robot) return true;
    const uint64_t value = static_cast<uint64_t>(robot) | (uint64_t(robot.getType()) << 48);
    if (!storage || storage->putULong64(kRobotKey, value) != sizeof value) return false;
    saved = robot;
    Serial.printf("[BLE] Saved robot %s\n", saved.toString().c_str());
    return true;
}

// TX reads contain only the LED state. Keep BLE replies and USB trim updates
// in arrival order until the loop can process them.
struct TxMonitor {
    std::mutex mutex;
    uint32_t session = 0;
    stick::TrimReport reports[4]{};
    size_t count = 0;

    uint32_t reset() {
        std::lock_guard<std::mutex> lock(mutex);
        count = 0;
        return ++session;
    }

    void receive(uint32_t current, const char* data, size_t size) {
        std::lock_guard<std::mutex> lock(mutex);
        if (current != session) return;
        if (auto index = stick::ledIndex(data, size)) {
            appliedLed.store(*index);
            return;
        }
        const auto report = stick::decodeTrim(data, size);
        if (!report) return;
        if (count == std::size(reports)) {
            // USB activity must never evict a BLE reply.
            auto* end = reports + count;
            auto* drop = std::find_if(reports, end, [](const auto& r) { return r.usb; });
            if (drop == end) {
                if (report->usb) return;
                drop = reports;
            }
            std::move(drop + 1, end, drop);
            --count;
        }
        reports[count++] = *report;
    }

    void discardTrim() {
        std::lock_guard<std::mutex> lock(mutex);
        count = 0;  // An earlier notification cannot confirm the next request.
    }

    std::optional<stick::TrimReport> take() {
        std::lock_guard<std::mutex> lock(mutex);
        if (!count) return {};
        const auto first = reports[0];
        std::move(reports + 1, reports + count, reports);
        --count;
        return first;
    }
} txMonitor;

void closeLink() {
    rx = nullptr;
    txNotifications = false;
    txMonitor.reset();
}

void watchTx(NimBLERemoteService* service) {
    const uint32_t session = txMonitor.reset();
    auto* tx = service->getCharacteristic(txId);
    constexpr int pending = -3;
    appliedLed.store(pending);
    txNotifications = tx && tx->canNotify() && tx->subscribe(true,
        [session](NimBLERemoteCharacteristic*, uint8_t* data, size_t size, bool) {
            txMonitor.receive(session, reinterpret_cast<const char*>(data), size);
        });
    int initial = -1;
    if (tx && tx->canRead() && client->isConnected()) {
        const auto value = tx->readValue();
        initial = stick::ledIndex(reinterpret_cast<const char*>(value.data()), value.size()).value_or(-1);
    }
    // A PIX notification arriving during the initial read takes precedence.
    int expected = pending;
    appliedLed.compare_exchange_strong(expected, initial);
    Serial.printf("[BLE] LED index=%d notify=%d\n", appliedLed.load(), txNotifications);
}

void readMic() {
    auto expected = appliedMic.load();
    const auto value = micReport->readValue();
    // A notification during this read is newer than the snapshot.
    appliedMic.compare_exchange_strong(expected, stick::decodeMic(value.data(), value.size()));
}

void watchMic(NimBLERemoteCharacteristic* mic) {
    const uint32_t session = ++micSession;
    micReport = mic;
    requestedMic = MicState::Unavailable;
    appliedMic.store(MicState::Pending);
    const bool subscribed = mic->subscribe(true,
        [session](NimBLERemoteCharacteristic*, uint8_t* data, size_t size, bool) {
            if (session == micSession.load()) appliedMic.store(stick::decodeMic(data, size));
        });
    if (client->isConnected()) readMic();
    Serial.printf("[BLE] Mic state=%u notify=%d\n", unsigned(appliedMic.load()), subscribed);
}

const char* linkName(stick::LinkState state) {
    using stick::LinkState;
    switch (state) {
        case LinkState::Unconfigured: return "unconfigured";
        case LinkState::Connecting: return "connecting";
        case LinkState::Connected: return "connected";
        case LinkState::NoSsid: return "no-ssid";
        case LinkState::Failed: return "failed";
        case LinkState::Disconnected: return "disconnected";
        case LinkState::WaitingForWifi: return "waiting-for-wifi";
        default: return "unknown";
    }
}

// The NimBLE callback and the loop share only the snapshot and its version.
// Never hold the lock while waiting for a BLE operation.
struct NetworkMonitor {
    std::mutex mutex;
    uint32_t session = 0;
    uint32_t notifications = 0;
    stick::Network latest{};
    NimBLERemoteCharacteristic* fallback = nullptr;
    uint32_t lastRead = 0;

    void read(NimBLERemoteCharacteristic* source, uint32_t before) {
        const auto data = source->readValue();
        lastRead = millis();
        std::lock_guard<std::mutex> lock(mutex);
        if (before == notifications) latest = stick::decodeNetwork(data.data(), data.size());
    }

    void watch(NimBLERemoteService* service) {
        uint32_t current;
        {
            std::lock_guard<std::mutex> lock(mutex);
            current = ++session;
            notifications = 0;
            latest = {};
        }
        auto* source = service->getCharacteristic(networkId);
        const bool subscribed = source && source->canNotify() && connected() &&
            source->subscribe(true, [this, current](NimBLERemoteCharacteristic*, uint8_t* data,
                                                    size_t size, bool) {
                std::lock_guard<std::mutex> lock(mutex);
                if (current != session) return;
                ++notifications;
                latest = stick::decodeNetwork(data, size);
            });
        const bool readable = source && source->canRead() && connected();
        fallback = readable && !subscribed ? source : nullptr;
        if (readable) read(source, 0);
        const auto state = network();
        Serial.printf("[BLE] Network wifi=%s ws=%s read=%d notify=%d\n",
                      linkName(state.wifi), linkName(state.ws), readable, subscribed);
    }

    void refresh() {
        if (!fallback || millis() - lastRead < 3000) return;
        uint32_t before;
        {
            std::lock_guard<std::mutex> lock(mutex);
            before = notifications;
        }
        read(fallback, before);
    }
} networkMonitor;

// Only the loop task touches client state or inspects completed scan results.
struct ScanEvents final : NimBLEScanCallbacks {
    std::atomic<bool> done{true};
    void onScanEnd(const NimBLEScanResults&, int) override { done.store(true); }
} events;

// Let weaker candidates through even when another UART peripheral is nearby.
struct Skip {
    NimBLEAddress address{};
    uint32_t since = 0;
    uint32_t duration = 0;
};
Skip skipped[6];
size_t nextSkip = 0;

bool isUartCandidate(const NimBLEAdvertisedDevice& dev) {
    return dev.isConnectable() && dev.isAdvertisingService(serviceId);
}

NimBLEAddress pickCandidate() {
    const NimBLEAdvertisedDevice* best = nullptr;
    for (const auto* dev : scan->getResults()) {
        const auto address = dev->getAddress();
        if (!robot.isNull() && address != robot) continue;
        if (!isUartCandidate(*dev)) continue;
        if (address != robot && address != saved && !stick::matchesAutoConnectName(dev->getName())) continue;
        const auto coolingDown = [&](const Skip& s) {
            return address == s.address && millis() - s.since < s.duration;
        };
        if (std::any_of(std::begin(skipped), std::end(skipped), coolingDown)) continue;
        if (!best || dev->getRSSI() > best->getRSSI()) best = dev;
    }
    return best ? best->getAddress() : NimBLEAddress{};
}

bool discover(NimBLERemoteService* service) {
    // Verify the robot's characteristics before subscribing to its status.
    auto* volume = service->getCharacteristic(volumeId);
    if (!volume || !volume->canRead()) return false;
    auto* mic = service->getCharacteristic(micId);
    if (!mic || !mic->canRead() || !mic->canNotify()) return false;
    auto* channel = service->getCharacteristic(rxId);
    if (!channel || !channel->canWrite() || !channel->canWriteNoResponse()) return false;
    watchTx(service);  // Optional TX support does not gate motion or expressions.
    if (!client->isConnected()) return false;
    watchMic(mic);
    if (!client->isConnected()) return false;
    volumeReport = volume;
    rx = channel;
    return true;
}

bool connectRobot(const NimBLEAddress& address) {
    Serial.printf("[BLE] Checking %s\n", address.toString().c_str());
    const bool linked = client->connect(address);
    auto* service = linked ? client->getService(serviceId) : nullptr;
    if (service && discover(service)) {
        const auto watchNetwork = [service] { networkMonitor.watch(service); };
        if (!stick::finishDiscovery(robot, address, connected, watchNetwork)) {
            closeLink();
            return false;
        }
        Serial.println("[BLE] YadokariBot connected");
        return true;
    }
    closeLink();
    if (client->isConnected()) client->disconnect();
    skipped[nextSkip] = {address, millis(), linked ? 30000u : 3000u};
    nextSkip = (nextSkip + 1) % std::size(skipped);
    Serial.println(linked ? "[BLE] Unverified service" : "[BLE] Connection failed");
    return false;
}

struct Picker {
    bool open = false;
    NimBLEAddress ids[Targets::Capacity]{};
    uint32_t seen[Targets::Capacity]{};
    int pending = -1;
    uint32_t statusSince = 0;

    // Addresses stay in the original slots even if RSSI order changes or a
    // peripheral disappears. An old row can never select a different robot.
    int add(Targets& list, const NimBLEAddress& addr) {
        for (int i = 0; i < list.count; ++i) if (ids[i] == addr) return i;
        if (list.count >= Targets::Capacity) return -1;
        const int i = list.count++;
        ids[i] = addr;
        auto& row = list.rows[i];
        row.type = addr.getType();
        std::snprintf(row.address, sizeof row.address, "%s", addr.toString().c_str());
        return i;
    }

    void start(Targets& list) {
        *this = {};
        open = true;
        if (connected()) add(list, robot);  // Connected devices can stop advertising.
        if (!saved.isNull()) add(list, saved);
        Serial.println("[BLE] Robot picker open");
    }

    void results(Targets& list) {
        for (const auto* dev : scan->getResults()) {
            // Custom names are selectable. discover() still verifies the robot before saving.
            if (!isUartCandidate(*dev)) continue;
            const int i = add(list, dev->getAddress());
            if (i < 0) continue;
            seen[i] = millis();
            list.rows[i].rssi = dev->getRSSI();
        }
    }

    void refresh(Targets& list) {
        const uint32_t now = millis();
        if (pending < 0 && now - statusSince >= 2600) list.status = Text::None;
        const bool online = connected();
        for (int i = 0; i < list.count; ++i) {
            auto& row = list.rows[i];
            row.saved = ids[i] == saved;
            row.connected = online && ids[i] == robot;
            if (row.connected && (!row.visible || now - seen[i] >= 1200)) {
                row.rssi = client->getRssi();
                seen[i] = now;
            }
            row.visible = row.connected || (seen[i] && now - seen[i] < 3200);
        }
    }

    void finish(Targets& list, Text result) {
        pending = -1;
        statusSince = millis();
        list.status = result;
    }

    void choose(Targets& list, int index) {
        if (pending >= 0 || index < 0 || index >= list.count) return;
        if (list.rows[index].connected) {
            finish(list, rememberRobot() ? Text::Saved : Text::SaveFailed);
        } else if (!list.rows[index].visible) {
            finish(list, Text::Unavailable);
        } else {
            pending = index;
            list.status = Text::Connecting;
            statusSince = millis();
        }
    }

    // Let a running scan end and the old link close before reusing the client.
    void switchRobot(Targets& list) {
        if (millis() - statusSince > 4500) {
            finish(list, Text::ConnectFailed);
            return;
        }
        if (!events.done.load() || millis() - statusSince < 100) return;
        if (connected()) {
            // An earlier menu gesture may still be active. Stop it on the old link.
            if (!send("N") || !client->disconnect()) {
                finish(list, Text::ConnectFailed);
                return;
            }
            closeLink();
            return;
        }
        if (client->getConnHandle() != BLE_HS_CONN_HANDLE_NONE) return;
        if (!connectRobot(ids[pending])) {
            finish(list, Text::ConnectFailed);
            return;
        }
        finish(list, rememberRobot() ? Text::Saved : Text::SaveFailed);
    }
} picker;
}  // namespace

void begin(Preferences* settings) {
    storage = settings;
    saved = robot = loadRobot();
    if (!saved.isNull()) Serial.printf("[BLE] Preferred robot %s\n", saved.toString().c_str());
    if (NimBLEDevice::init("YadokariStick")) client = NimBLEDevice::createClient();
    if (!client) {
        Serial.println("[BLE] Init failed");
        return;
    }
    client->setConnectTimeout(1800);
    client->setConnectRetries(0);
    client->setConnectionParams(12, 24, 0, 150);  // 15-30 ms interval, 1.5 s timeout
    scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&events);
    scan->setMaxResults(64);
    scan->setActiveScan(false);
    scan->setInterval(100);
    scan->setWindow(60);
    Serial.println("[BLE] Searching for YadokariBot");
}

bool connected() {
    return rx && client->isConnected();
}

int ledIndex() {
    return connected() ? appliedLed.load() : -1;
}

MicState micState() {
    return connected() ? appliedMic.load() : MicState::Unavailable;
}

int readVolume() {
    if (!connected()) return -1;
    const auto value = volumeReport->readValue();
    return connected() ? stick::decodeVolume(value.data(), value.size()) : -1;
}

stick::Network network() {
    if (!connected()) return {};
    std::lock_guard<std::mutex> lock(networkMonitor.mutex);
    return networkMonitor.latest;
}

std::optional<stick::TrimReport> takeTrim() {
    if (!connected()) return {};
    return txMonitor.take();
}

void update(bool picking, Targets& list, bool viewingNetwork) {
    if (!scan) {
        if (picking) list.status = Text::BleError;
        return;
    }
    if (rx && !client->isConnected()) {
        closeLink();
        Serial.println("[BLE] Link lost, searching again");
    }
    // An old "on" notification can arrive after the button is released.
    // Read back once if the requested state was never reported.
    if (connected() && requestedMic != MicState::Unavailable) {
        if (micState() == requestedMic) requestedMic = MicState::Unavailable;
        else if (millis() - micRequestAt >= 1000) {
            readMic();
            requestedMic = MicState::Unavailable;
        }
    }
    if (viewingNetwork && connected()) networkMonitor.refresh();
    if (picking && !picker.open) picker.start(list);
    if (!picking) {
        picker.open = false;
        picker.pending = -1;
    }
    // Consume the current frame's selection before appending any new rows.
    if (picking) {
        picker.refresh(list);
        if (list.requested >= 0) {
            picker.choose(list, list.requested);
            list.requested = -1;
        }
    }
    static bool scanPending = false;
    static uint32_t lastStart = 0;
    if (scanPending && events.done.load()) {
        scanPending = false;
        if (picking) picker.results(list);
        const auto address = !picking && !connected() ? pickCandidate() : NimBLEAddress{};
        scan->clearResults();
        if (!address.isNull()) connectRobot(address);
    }
    if (picking) {
        if (picker.pending >= 0) picker.switchRobot(list);
        picker.refresh(list);
    }
    if (scanPending || picker.pending >= 0 || (!picking && connected())) return;
    if (millis() - lastStart < 400) return;
    lastStart = millis();
    events.done.store(false);
    scanPending = scan->start(900);
    if (!scanPending) {
        events.done.store(true);
        if (picking && list.status == Text::None) picker.finish(list, Text::BleError);
    }
}

bool send(const char* command) {
    if (!connected() || !command || !*command) return false;
    const size_t size = std::strlen(command);
    if (size > 20) return false;  // One write even with the default ATT MTU.
    const bool acknowledge = std::strncmp(command, "M ", 2) != 0;
    if (std::strncmp(command, "TRIM ", 5) == 0 || std::strcmp(command, "TRIM") == 0) {
        if (!txNotifications) return false;
        txMonitor.discardTrim();
    }
    // A read-only TX snapshot becomes stale when another pattern is sent.
    if (!txNotifications && std::strncmp(command, "PIX ", 4) == 0) appliedLed.store(-1);
    const bool endPtt = std::strcmp(command, "PTT 0") == 0;
    if (endPtt || std::strcmp(command, "PTT 1") == 0) {
        requestedMic = endPtt ? MicState::Muted : MicState::On;
        micRequestAt = millis();
        appliedMic.store(MicState::Pending);
    }
    return rx->writeValue(command, size, acknowledge);
}
}  // namespace robotlink
