#include "BleController.h"
#include "BleVolume.h"
#include "ControlCommandParser.h"
#include "MicrophoneInput.h"
#include "SpeakerOutput.h"
#include "WsHost.h"

#include <NimBLEDevice.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <strings.h>

namespace yadokaribot {

namespace {

size_t namePrefixBytes(const char* name, size_t limit) {
    size_t size = strnlen(name, limit);
    // Back up to the start of a character that crosses the byte limit.
    while (size && (static_cast<uint8_t>(name[size]) & 0xc0) == 0x80) --size;
    return size;
}

class ServerCallbacks : public NimBLEServerCallbacks {
public:
    explicit ServerCallbacks(BleController* owner) : owner_(owner) {}

    void onConnect(NimBLEServer* /*pServer*/, NimBLEConnInfo& /*connInfo*/) override {
        if (owner_) owner_->handleConnect();
    }

    void onDisconnect(NimBLEServer* /*pServer*/, NimBLEConnInfo& /*connInfo*/, int /*reason*/) override {
        if (owner_) owner_->handleDisconnect();
        NimBLEDevice::startAdvertising();
    }

private:
    BleController* owner_;
};

class VolumeCallbacks : public NimBLECharacteristicCallbacks {
public:
    explicit VolumeCallbacks(const SpeakerOutput* speaker) : speaker_(speaker) {}

    void onRead(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
        // An empty value means unavailable. A single zero byte means muted.
        if (speaker_ && speaker_->isReady()) {
            characteristic->setValue(blevolume::percent(speaker_->volume()));
        } else {
            characteristic->setValue("");
        }
    }

private:
    const SpeakerOutput* speaker_;
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
public:
    explicit RxCallbacks(BleController* owner) : owner_(owner) {}

    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& /*connInfo*/) override {
        if (!owner_ || !pCharacteristic) return;
        std::string val = pCharacteristic->getValue();
        if (!val.empty()) {
            owner_->handleCommandText(val.data(), val.size());
        }
    }

private:
    BleController* owner_;
};

bool decodeSettings(std::string_view args, ControlAction action, ControlCommand& cmd) {
    const auto separator = args.find('|');
    if (separator == args.npos || separator == 0) return false;
    auto first = args.substr(0, separator);
    auto second = args.substr(separator + 1);
    if (action == ControlAction::SetWifiConfig) {
        if (first.size() > ControlCommand::kMaxSsidBytes ||
            second.size() > ControlCommand::kMaxPasswordBytes) return false;
    } else {
        const auto host = parseWsHost(first);
        if (host.name.empty()) return false;
        first = host.name;
        cmd.wsUseSsl = host.useSsl;
        const auto pathSeparator = second.find('|');
        const auto portText = second.substr(0, pathSeparator);
        if (portText.size() > 5) return false;
        uint32_t port = 0;
        for (char digit : portText) {
            if (digit < '0' || digit > '9') return false;
            port = port * 10 + (digit - '0');
            if (port > UINT16_MAX) return false;
        }
        if (!port) return false;
        second = pathSeparator == second.npos ? std::string_view("/ws") : second.substr(pathSeparator + 1);
        if (first.size() > ControlCommand::kMaxWsFieldBytes ||
            second.size() > ControlCommand::kMaxWsFieldBytes) return false;
        cmd.port = static_cast<uint16_t>(port);
    }

    std::memcpy(cmd.arg1, first.data(), first.size());
    cmd.arg1[first.size()] = '\0';
    std::memcpy(cmd.arg2, second.data(), second.size());
    cmd.arg2[second.size()] = '\0';
    cmd.action = action;
    return true;
}

// Called on the Arduino loop task. Decimal conversion in newlib can exhaust
// the much smaller NimBLE host stack if performed inside the write callback.
bool decodeCommand(const char* buf, ControlCommand& cmd) {
    if (parseNamedCommand(buf, cmd)) return true;
    if (std::strncmp(buf, "WIFI ", 5) == 0) {
        return decodeSettings(buf + 5, ControlAction::SetWifiConfig, cmd);
    } else if (std::strncmp(buf, "WS ", 3) == 0) {
        return decodeSettings(buf + 3, ControlAction::SetWsConfig, cmd);
    } else if ((buf[0] == 'M' || buf[0] == 'm') && buf[1] == ' ') {
        char* second = nullptr;
        char* end = nullptr;
        const float vx = std::strtof(buf + 2, &second);
        if (second == buf + 2 || *second != ' ') return false;
        const float omega = std::strtof(second, &end);
        if (end != second && !*end && std::isfinite(vx) && std::isfinite(omega)) {
            cmd.action = ControlAction::Move;
            cmd.vx = vx;
            cmd.omega = omega;
        }
    } else if (buf[1] == '\0') {
        // An incomplete FACE or WIFI command must never move the robot.
        char c = buf[0];
        if (c == 'F' || c == 'f') {
            cmd.action = ControlAction::Move;
            cmd.vx = 1.0f;
        } else if (c == 'B' || c == 'b') {
            cmd.action = ControlAction::Move;
            cmd.vx = -1.0f;
        } else if (c == 'L' || c == 'l') {
            cmd.action = ControlAction::Move;
            cmd.omega = -1.0f;
        } else if (c == 'R' || c == 'r') {
            cmd.action = ControlAction::Move;
            cmd.omega = 1.0f;
        } else if (c == 'C' || c == 'c') {
            cmd.action = ControlAction::Crouch;
            cmd.intensity = 1.0f;
        } else if (c == 'D' || c == 'd') {
            cmd.action = ControlAction::Dance;
            cmd.intensity = 1.0f;
        } else if (c == 'W' || c == 'w') {
            cmd.action = ControlAction::Wiggle;
            cmd.intensity = 0.7f;
        }
    }

    return cmd.action != ControlAction::None;
}

}  // namespace

BleController::BleController(const char* deviceName) {
    setDeviceName(deviceName);
}

void BleController::setDeviceName(const char* deviceName) {
    if (!deviceName || deviceName[0] == '\0') return;
    const size_t size = namePrefixBytes(deviceName, sizeof(deviceName_) - 1);
    std::memcpy(deviceName_, deviceName, size);
    deviceName_[size] = '\0';
}

bool BleController::onCommand(std::string_view name, CommandHandler handler) {
    // Single-letter commands and built-in words always retain their standard meaning.
    if (startup_ != Startup::Initial || !handler || name.size() < 2 || name.size() >= pending_[0].size() ||
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != name.npos) {
        return false;
    }
    for (const char* reserved : {"STOP", "POSE", "FACE", "MIC", "PTT", "VOL", "WIFI", "WS"}) {
        if (name.size() == std::strlen(reserved) && strncasecmp(name.data(), reserved, name.size()) == 0) return false;
    }
    for (auto& entry : commands_) {
        if (entry.name == name) {
            entry.handler = handler;
            return true;
        }
    }
    commands_.push_back({std::string(name), handler});
    return true;
}

void BleController::publish(std::string_view value) {
    if (!txChar_) return;
    txChar_->setValue(reinterpret_cast<const uint8_t*>(value.data()), value.size());
    if (isConnected()) txChar_->notify();
}

void BleController::notify(std::string_view value) {
    if (txChar_ && isConnected() && !value.empty()) {
        txChar_->notify(reinterpret_cast<const uint8_t*>(value.data()), value.size());
    }
}

void BleController::publishNetworkStatus(const NetworkStatus& status) {
    if (!networkChar_) return;
    const std::array<uint8_t, 7> frame{
        1, static_cast<uint8_t>(status.wifi), static_cast<uint8_t>(status.ws),
        status.wifiSave.sequence, static_cast<uint8_t>(status.wifiSave.result),
        status.wsSave.sequence, static_cast<uint8_t>(status.wsSave.result)
    };
    if (frame == lastNetworkFrame_) return;
    lastNetworkFrame_ = frame;
    networkChar_->setValue(frame.data(), frame.size());
    if (isConnected()) networkChar_->notify();
}

bool BleController::begin() {
    if (startup_ == Startup::Started) return true;
    // Advertising can fail after the GATT service has been registered.
    // Retry without creating duplicate characteristics or callbacks.
    if (startup_ == Startup::Initial) {
        if (!setupService()) return false;
        startup_ = Startup::ServiceReady;
    }
    update();  // Publish the initial mute state before advertising.
    if (!NimBLEDevice::getAdvertising()->start()) return false;
    startup_ = Startup::Started;
    return true;
}

bool BleController::setupService() {
    if (!NimBLEDevice::init(deviceName_)) return false;
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    if (!adv) return false;

    // Passive scans need the UUID in the primary advertisement. The scan response
    // has 31 bytes of its own, including the two-byte local name header.
    constexpr size_t maxScanNameBytes = 31 - 2;
    const size_t size = namePrefixBytes(deviceName_, maxScanNameBytes);
    NimBLEAdvertisementData response;
    if (!response.setName(std::string(deviceName_, size), deviceName_[size] == '\0')) return false;
    adv->enableScanResponse(true);
    if (!adv->setScanResponseData(response) || !adv->addServiceUUID(kServiceUuid)) return false;

    NimBLEServer* server = NimBLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks(this));

    NimBLEService* service = server->createService(kServiceUuid);
    NimBLECharacteristic* rxChar = service->createCharacteristic(
        kRxCharUuid,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rxChar->setCallbacks(new RxCallbacks(this));

    txChar_ = service->createCharacteristic(
        kTxCharUuid,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ);
    auto* volumeChar = service->createCharacteristic(kVolumeCharUuid, NIMBLE_PROPERTY::READ, 1);
    volumeChar->setCallbacks(new VolumeCallbacks(speaker_));
    microphoneChar_ = service->createCharacteristic(
        kMicrophoneCharUuid, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY, 1);
    networkChar_ = service->createCharacteristic(
        kNetworkCharUuid, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY, lastNetworkFrame_.size());
    return true;
}

void BleController::update() {
    if (!microphoneChar_) return;
    // Both PTT and continuous input report enabled, even when I2S is busy.
    std::optional<bool> enabled;
    if (microphone_ && microphone_->isReady()) {
        enabled = microphone_->mode() != MicrophoneMode::Muted;
    }
    if (enabled == lastMicEnabled_ && !reportMic_) return;
    lastMicEnabled_ = enabled;
    reportMic_ = false;
    if (enabled.has_value()) microphoneChar_->setValue(static_cast<uint8_t>(*enabled));
    else microphoneChar_->setValue("");  // Unavailable, distinct from muted.
    if (isConnected()) microphoneChar_->notify();
}

void BleController::handleConnect() {
    connected_.store(true);
}

void BleController::handleDisconnect() {
    connected_.store(false);
    std::lock_guard<std::mutex> lock(pendingMutex_);
    pendingCount_ = 0;
    if (pendingMic_ != ControlAction::MuteMic) pendingMic_ = ControlAction::None;
    // A lost controller must never submit a partial recording or leave it running.
    pendingPtt_ = pttHeld_ ? ControlAction::CancelPushToTalk : ControlAction::None;
    // The shared manual-control timeout handles a lost link. An unsolicited
    // neutral here would also stop a command from another input.
}

void BleController::handleCommandText(const char* text, size_t len) {
    if (!text || len == 0 || len > kMaxCommandBytes + 2) return;  // Allow a trailing CRLF.

    while (len && (text[len - 1] == '\r' || text[len - 1] == '\n')) --len;
    if (!len || len > kMaxCommandBytes || std::memchr(text, '\0', len)) return;
    const std::string_view line(text, len);
    const auto space = line.find(' ');
    const auto name = line.substr(0, space);
    for (const auto& entry : commands_) {
        if (entry.name == name) {
            entry.handler(space == line.npos ? std::string_view{} : line.substr(space + 1));
            return;
        }
    }
    const auto matches = [text, len](std::string_view command) {
        return len == command.size() && strncasecmp(text, command.data(), len) == 0;
    };

    std::lock_guard<std::mutex> lock(pendingMutex_);
    // Audio settings must survive a stop or a burst of joystick commands.
    if (matches("PTT 1")) {
        if (!pttHeld_ && pendingPtt_ == ControlAction::None) {
            pendingPtt_ = ControlAction::StartPushToTalk;
        }
        return;
    }
    if (matches("PTT 0")) {
        // A release overtaking an unprocessed press must never open the mic.
        if (pendingPtt_ != ControlAction::CancelPushToTalk) {
            pendingPtt_ = ControlAction::EndPushToTalk;
        }
        return;
    }
    if (len >= 4 && strncasecmp(text, "MIC ", 4) == 0) {
        if (matches("MIC 0") || matches("MIC OFF")) {
            pendingMic_ = ControlAction::MuteMic;
        } else if (matches("MIC 1") || matches("MIC ON")) {
            pendingMic_ = ControlAction::UnmuteMic;
        } else if (matches("MIC TOGGLE")) {
            switch (pendingMic_) {
                case ControlAction::UnmuteMic: pendingMic_ = ControlAction::MuteMic; break;
                case ControlAction::MuteMic: pendingMic_ = ControlAction::UnmuteMic; break;
                case ControlAction::ToggleMicMute: pendingMic_ = ControlAction::None; break;
                default: pendingMic_ = ControlAction::ToggleMicMute; break;
            }
        } else {
            return;
        }
        // A later explicit mute must also cancel a not-yet-applied press.
        if (pendingPtt_ == ControlAction::StartPushToTalk) pendingPtt_ = ControlAction::None;
        return;
    }
    // A slider drag should neither fill the motion queue nor lose its last value on stop.
    if (text[0] == 'V' || text[0] == 'v') {
        if (auto volume = blevolume::parse({text, len})) pendingVolume_ = *volume;
        return;
    }
    if (matches("N") || matches("S") || matches("STOP")) {
        pendingCount_ = 0;
        stopPending_ = true;  // A later face or mic command must not swallow a stop.
        return;
    }

    Frame& frame = pending_[writeIndex_];
    std::memcpy(frame.data(), text, len);
    frame[len] = '\0';
    writeIndex_ = (writeIndex_ + 1) % kFrameCount;
    pendingCount_ = std::min(pendingCount_ + 1, kFrameCount);
}

bool BleController::pollCommand(ControlCommand& out) {
    // The loop drains the queue before the next servo tick. Preserve the order
    // of face and body commands so that selecting both applies both.
    for (;;) {
        Frame frame;
        {
            std::lock_guard<std::mutex> lock(pendingMutex_);
            if (stopPending_) {
                stopPending_ = false;
                out = ControlCommand{};
                out.action = ControlAction::StandNeutral;
                return true;
            }
            if (pendingMic_ != ControlAction::None) {
                out = ControlCommand{};
                out.action = pendingMic_;
                pendingMic_ = ControlAction::None;
                reportMic_ = true;  // Next update confirms the applied state, even if unchanged.
                return true;
            }
            if (pendingPtt_ != ControlAction::None) {
                out = ControlCommand{};
                out.action = pendingPtt_;
                pttHeld_ = pendingPtt_ == ControlAction::StartPushToTalk;
                pendingPtt_ = ControlAction::None;
                reportMic_ = true;
                return true;
            }
            if (pendingVolume_) {
                out = ControlCommand{};
                out.action = ControlAction::SetVolume;
                out.speakerVolume = *pendingVolume_;
                pendingVolume_.reset();
                return true;
            }
            if (!pendingCount_) return false;
            frame = pending_[(writeIndex_ + kFrameCount - pendingCount_) % kFrameCount];
            --pendingCount_;
        }
        ControlCommand cmd;
        if (decodeCommand(frame.data(), cmd)) {
            out = cmd;
            return true;
        }
    }
}

}  // namespace yadokaribot
