// c++ -std=c++17 -pthread -Itests/host/ble -Itests/host/microphone -Itests/host -Isrc tests/ble_controller_test.cpp src/BleController.cpp src/ControlCommandParser.cpp src/MicrophoneInput.cpp -o /tmp/ble_controller_test
#include "BleController.h"
#include "Config.h"
#include "MicrophoneInput.h"
#include <NimBLEDevice.h>

#include <cassert>

using namespace yadokaribot;

static_assert(ControlCommand::kMaxSsidBytes == 32 && ControlCommand::kMaxSsidBytes < sizeof(Config::wifiSsid));
static_assert(ControlCommand::kMaxPasswordBytes + 1 == sizeof(Config::wifiPass));
static_assert(sizeof(ControlCommand::arg1) == sizeof(Config::wsHost));
static_assert(sizeof(ControlCommand::arg2) == sizeof(Config::wsPath));

static void testDiscoveryNames() {
    auto& adv = NimBLEDevice::advertising;
    auto check = [&](const std::string& name, const std::string& gap, const std::string& scan) {
        adv = {};
        BleController device(name.c_str());
        assert(device.begin());
        assert(adv.services == 1 && adv.serviceUuid == BleController::kServiceUuid);
        assert(NimBLEDevice::deviceName == gap);
        assert(adv.scanEnabled && adv.response.name == scan);
        assert(adv.response.complete == (gap == scan));
    };
    for (auto name : {"YadokariBot", "Crab1", "12345678", "123456789", "やどかり"}) {
        check(name, name, name);
    }
    const std::string full = std::string(26, 'a') + "蟹"; // 29 UTF-8 bytes
    check(full, full, full);
    check(full + "X", full + "X", full);
    check(full + "XY", full + "XY", full);
    const std::string prefix(28, 'b');
    check(prefix + "蟹", prefix + "蟹", prefix);
    check(prefix + "🦀", prefix, prefix);
    adv = {};
    NimBLEDevice::server = {};
}

int main() {
    testDiscoveryNames();
    MicrophoneInput microphone;
    assert(microphone.begin(true));
    BleController ble;
    ble.setMicrophoneSource(&microphone);
    static std::string pixels;
    auto handlePixels = [](std::string_view value) { pixels = value; };
    assert(!ble.onCommand("mic", handlePixels) && !ble.onCommand("N", handlePixels));
    assert(!ble.onCommand("ptt", handlePixels));
    assert(ble.onCommand("PIX", handlePixels));
    NimBLEDevice::initOk = false;
    assert(!ble.begin() && NimBLEDevice::advertising.services == 0);
    NimBLEDevice::initOk = true;
    NimBLEDevice::advertising.responseOk = false;
    assert(!ble.begin() && NimBLEDevice::advertising.services == 0);
    NimBLEDevice::advertising.responseOk = true;
    NimBLEDevice::advertising.startOk = false;
    assert(!ble.begin() && NimBLEDevice::advertising.services == 1);
    NimBLEDevice::advertising.startOk = true;
    assert(ble.begin());
    assert(NimBLEDevice::advertising.services == 1);
    assert(NimBLEDevice::advertising.response.name == "YadokariBot");
    assert(!ble.onCommand("LATE", handlePixels));

    auto& chars = NimBLEDevice::server.service.characteristics;
    auto& rx = chars.at(BleController::kRxCharUuid);
    auto& tx = chars.at(BleController::kTxCharUuid);
    auto& mic = chars.at(BleController::kMicrophoneCharUuid);
    auto& network = chars.at(BleController::kNetworkCharUuid);
    assert(network.properties == (NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY));
    assert(network.value.empty());
    NetworkStatus status;
    ble.publishNetworkStatus(status);
    assert(network.value == std::string({1, 0, 0, 0, 0, 0, 0}) && !network.notifications);
    assert(mic.properties == (NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY));
    assert(mic.value == std::string(1, 0) && !mic.notifications);
    NimBLEConnInfo info;
    auto write = [&](std::string value) {
        rx.value = value;
        rx.callbacks->onWrite(&rx, info);
    };
    ControlCommand cmd;
    auto expect = [&](ControlAction action) {
        assert(ble.pollCommand(cmd) && cmd.action == action);
    };
    ble.handleConnect();

    status.wifi = NetworkStatus::Wifi::NoSsid;
    status.ws = NetworkStatus::WebSocket::WaitingForWifi;
    status.wifiSave.record(true);
    status.wsSave.record(false);
    ble.publishNetworkStatus(status);
    ble.publishNetworkStatus(status);
    assert(network.value == std::string({1, 3, 1, 1, 1, 1, 2}) && network.notifications == 1);
    status.wifiSave.record(true);
    ble.publishNetworkStatus(status);
    assert(network.value == std::string({1, 3, 1, 2, 1, 1, 2}) && network.notifications == 2);
    status.wifi = NetworkStatus::Wifi::Connected;
    status.ws = NetworkStatus::WebSocket::Connected;
    status.wsSave.sequence = 255;
    status.wsSave.record(true);
    ble.publishNetworkStatus(status);
    assert(network.value == std::string({1, 2, 3, 2, 1, 0, 1}) && network.notifications == 3);
    assert(!tx.notifications && !mic.notifications);

    // Accept exact byte limits, including a full WS frame followed by CRLF.
    const std::string ssid = std::string(29, 's') + "あ";
    const std::string password(sizeof(Config::wifiPass) - 1, 'p');
    const std::string host(sizeof(Config::wsHost) - 1, 'h');
    const std::string path = "/" + std::string(sizeof(Config::wsPath) - 2, 'x');
    write("WIFI " + ssid + "|" + password);
    expect(ControlAction::SetWifiConfig);
    assert(cmd.arg1 == ssid && cmd.arg2 == password);
    write("WIFI open|");
    expect(ControlAction::SetWifiConfig);
    assert(std::string_view(cmd.arg1) == "open" && !cmd.arg2[0]);
    write("WS " + host + "|65535|" + path + "\r\n");
    expect(ControlAction::SetWsConfig);
    assert(cmd.arg1 == host && cmd.port == 65535 && cmd.arg2 == path && !cmd.wsUseSsl.has_value());
    write("WS wss://" + host + "|65535|" + path + "\r\n");
    expect(ControlAction::SetWsConfig);
    assert(cmd.arg1 == host && cmd.arg2 == path && cmd.wsUseSsl == true);
    write("WS ws://test|443|/ws?a=b|c");
    expect(ControlAction::SetWsConfig);
    assert(std::string_view(cmd.arg1) == "test" && cmd.wsUseSsl == false);
    assert(std::string_view(cmd.arg2) == "/ws?a=b|c");
    write("WS test|1");
    expect(ControlAction::SetWsConfig);
    assert(cmd.port == 1 && std::string_view(cmd.arg2) == "/ws" && !cmd.wsUseSsl.has_value());

    auto reject = [&](const std::string& value) {
        write(value);
        assert(!ble.pollCommand(cmd));
    };
    reject("WIFI " + ssid + "s|");
    reject("WIFI test|" + password + "p");
    reject("WIFI |pass");
    reject("WIFI test");
    reject("WS " + host + "h|443|/ws");
    reject("WS test|443|" + path + "x");
    reject("WS |443|/ws");
    reject("WS wss://|8443|/ws");
    reject("WS https://test|443|/ws");
    reject("WS ws://test/path|443|/ws");
    reject("WS test");
    reject("WS " + host + "|065535|" + path);  // At most five port digits.
    reject(std::string("WIFI test|ok") + '\0' + "x");
    reject(std::string("WS test|443") + '\0' + "x");
    for (auto port : {"", "0", "-1", "+1", "65536", "443abc", " 443", "443 ", "18446744073709551617"}) {
        reject(std::string("WS test|") + port + "|/ws");
    }

    write("POSE wave_hand\r\n");
    write("face happy");
    expect(ControlAction::SetPose);
    assert(std::string_view(cmd.arg1) == "wave_hand");
    expect(ControlAction::SetFace);
    assert(std::string_view(cmd.arg1) == "happy");
    reject("FACE ");
    reject("pose   ");
    reject("FACE " + std::string(sizeof(cmd.arg1), 'x'));
    reject(std::string("POSE prone") + '\0' + "x");

    // The serial command parser intentionally assigns different actions to these keys.
    write("w");
    expect(ControlAction::Wiggle);
    write("d");
    expect(ControlAction::Dance);
    write("s");
    expect(ControlAction::StandNeutral);
    write("stop");
    expect(ControlAction::StandNeutral);
    write("MIC TOGGLE");
    expect(ControlAction::ToggleMicMute);

    write("MIC 1");
    expect(ControlAction::UnmuteMic);
    assert(mic.value == std::string(1, 0));  // Request received, not applied yet.
    microphone.setMuted(false);
    ble.update();
    ble.update();
    assert(!microphone.isCapturing() && mic.value == std::string(1, 1) && mic.notifications == 1);

    // Stop cancels pending motion, while audio settings survive even a full queue.
    write("MIC OFF\r\n");
    write("VOL 0");
    for (int i = 0; i < 8; ++i) write("M 1 0");
    write("N");
    write("PIX GAMING\n");
    assert(pixels == "GAMING");
    expect(ControlAction::StandNeutral);
    expect(ControlAction::MuteMic);
    expect(ControlAction::SetVolume);
    assert(cmd.speakerVolume == 0 && !ble.pollCommand(cmd));
    microphone.setMuted(true);
    ble.update();
    assert(mic.value == std::string(1, 0) && mic.notifications == 2);
    ble.publish("PIX GAMING");
    assert(tx.value == "PIX GAMING" && tx.notifications == 1);
    ble.notify("TRIM D-01+00+01+00");
    assert(tx.lastNotification == "TRIM D-01+00+01+00" && tx.notifications == 2);
    assert(tx.value == "PIX GAMING"); // A reconnect must still read the LED state.

    write("MIC 0");
    expect(ControlAction::MuteMic);
    ble.update();  // Reconfirm an already-muted mic.
    assert(mic.notifications == 3);
    microphone.setMuted(false);  // An input other than BLE.
    ble.update();
    assert(mic.notifications == 4 && mic.value == std::string(1, 1));
    write("mic off");
    ble.handleDisconnect();
    ble.notify("TRIM S+00+00+00+00");
    assert(tx.notifications == 2);
    expect(ControlAction::MuteMic);
    microphone.end();
    ble.update();
    assert(mic.value.empty() && mic.notifications == 4);

    ble.handleConnect();
    assert(microphone.begin(true));
    ble.update();
    assert(mic.value == std::string(1, 0) && mic.notifications == 5);
    write("PTT 1");
    write("MIC OFF");
    expect(ControlAction::MuteMic);
    assert(!ble.pollCommand(cmd));
    write("PTT 1");
    write("PTT 0");
    expect(ControlAction::EndPushToTalk);
    assert(!ble.pollCommand(cmd));
    write("ptt 1\r\n");
    for (int i = 0; i < 8; ++i) write("F");
    write("N");
    expect(ControlAction::StandNeutral);
    expect(ControlAction::StartPushToTalk);
    ble.update();  // A refused press reconfirms mute even while the button is held.
    assert(mic.value == std::string(1, 0) && mic.notifications == 6);
    write("PTT 1");
    assert(!ble.pollCommand(cmd));  // Duplicate press.
    ble.handleDisconnect();
    ble.handleConnect();
    expect(ControlAction::CancelPushToTalk);
    assert(!ble.pollCommand(cmd));
    write("PTT 1");
    ble.handleDisconnect();
    assert(!ble.pollCommand(cmd));  // Disconnect before the loop sees the press.

    for (auto invalid : {"PTT", "PTT 10", "PTT ON", "MIC ", "MIC O", "MIC OFF!", "MIC 10", "MIC typo", "Face happy", "FACE",
                         "WIFI", "WS", "STOPPED", "M 1 0foo", "M 1-1", "M nan 0"}) {
        write(invalid);
        assert(!ble.pollCommand(cmd));
    }
    write(std::string("MIC 1\0x", 7));
    write("M 0.25 -0.50");
    expect(ControlAction::Move);
    assert(cmd.vx == 0.25f && cmd.omega == -0.50f && !ble.pollCommand(cmd));
}
