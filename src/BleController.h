#pragma once

#include "InputAdapter.h"
#include "NetworkStatus.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class NimBLECharacteristic;

namespace yadokaribot {

class MicrophoneInput;
class SpeakerOutput;

// Offline-capable BLE GATT controller powered by NimBLE-Arduino (v2.x).
// Accepts short UTF-8 commands over the RX characteristic:
//   "F" / "B" / "L" / "R"  : move forward / backward / turn left / turn right
//   "N"                    : neutral / stop
//   "C"                    : crouch
//   "D"                    : dance
//   "W"                    : wiggle
//   "POSE <name>"          : prone, wave_hand, tilt_right/left/forward/backward
//   "FACE <name>"          : happy, surprised, struggling, sleepy, walking, angry, neutral
//   "M <vx> <omega>"       : analog move (-1.0..1.0, -1.0..1.0)
//   "VOL <percent>"        : speaker volume (0..100, 0 mutes)
//   "MIC 0" / "MIC 1"      : mute / allow microphone input
//   "PTT 1" / "PTT 0"      : record one utterance / submit it while muted
//   "WIFI <ssid>|<pass>"   : pass can be empty
//   "WS <host>|<port>|<path>" : optional ws:// or wss:// prefix, default path /ws
class BleController : public InputAdapter {
public:
    static constexpr const char* kServiceUuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
    static constexpr const char* kRxCharUuid  = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
    static constexpr const char* kTxCharUuid  = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";
    static constexpr const char* kVolumeCharUuid = "6E400004-B5A3-F393-E0A9-E50E24DCCA9E";
    static constexpr const char* kMicrophoneCharUuid = "6E400005-B5A3-F393-E0A9-E50E24DCCA9E";
    static constexpr const char* kNetworkCharUuid = "6E400006-B5A3-F393-E0A9-E50E24DCCA9E";

    explicit BleController(const char* deviceName = "YadokariBot");

    // Set before begin(). The GAP name holds 31 UTF-8 bytes and the scan response holds 29.
    void setDeviceName(const char* deviceName);
    // Register before begin(). The audio devices must outlive this controller.
    void setVolumeSource(const SpeakerOutput* speaker) { speaker_ = speaker; }
    void setMicrophoneSource(const MicrophoneInput* mic) { microphone_ = mic; }

    // Register before begin(). Runs on the BLE task, with arguments valid only during the call.
    using CommandHandler = void (*)(std::string_view arguments);
    bool onCommand(std::string_view name, CommandHandler handler);
    // From the main loop, publish the application's latest value for TX reads and notifications.
    void publish(std::string_view value);
    // Reply to a command without replacing the value retained for TX reads.
    void notify(std::string_view value);
    // Call after bot.update(). The characteristic is empty until the first snapshot.
    void publishNetworkStatus(const NetworkStatus& status);

    bool begin() override;
    void update() override;
    const char* name() const override { return "BleController"; }
    bool isConnected() const override { return connected_.load(); }
    bool pollCommand(ControlCommand& out) override;

    // Internal hooks called by NimBLE callbacks
    void handleConnect();
    void handleDisconnect();
    void handleCommandText(const char* text, size_t len);

private:
    bool setupService();
    struct CommandEntry {
        std::string name;
        CommandHandler handler;
    };
    std::vector<CommandEntry> commands_;
    NimBLECharacteristic* txChar_ = nullptr;
    NimBLECharacteristic* networkChar_ = nullptr;
    std::array<uint8_t, 7> lastNetworkFrame_{};
    char deviceName_[32] = "YadokariBot";
    const SpeakerOutput* speaker_ = nullptr;
    const MicrophoneInput* microphone_ = nullptr;
    NimBLECharacteristic* microphoneChar_ = nullptr;
    std::optional<bool> lastMicEnabled_;
    bool reportMic_ = true;
    enum class Startup { Initial, ServiceReady, Started };
    Startup startup_ = Startup::Initial;
    std::atomic<bool> connected_{false};
    std::mutex pendingMutex_;
    bool stopPending_ = false;
    ControlAction pendingMic_ = ControlAction::None;
    ControlAction pendingPtt_ = ControlAction::None;
    bool pttHeld_ = false;
    std::optional<uint8_t> pendingVolume_;
    static constexpr size_t kMaxCommandBytes = sizeof("WS wss://|65535|") - 1 + 2 * ControlCommand::kMaxWsFieldBytes;
    using Frame = std::array<char, kMaxCommandBytes + 1>;
    static constexpr size_t kFrameCount = 4;
    Frame pending_[kFrameCount]{};
    size_t writeIndex_ = 0;
    size_t pendingCount_ = 0;
};

}  // namespace yadokaribot
