#include "LedStrip.h"
#include "LedPattern.h"

#include <Arduino.h>
#include <BleController.h>
#include <Wire.h>
#include <atomic>
#include <freertos/queue.h>

namespace ledstrip {
namespace {

// Unit 8Servos2-I2C (U222). CH0..3 are reserved for the legs.
// The two Grove sockets share the I2C bus, so DIN must go to a channel pin.
constexpr uint8_t kChannel = 4;
static_assert(kChannel >= 4 && kChannel <= 7);
constexpr uint32_t kFrameMs = 25;
constexpr uint32_t kRetryMs = 500;
uint8_t address;
bool ready = false;
// BLE can already be advertising when begin() creates the queue.
std::atomic<QueueHandle_t> requests{nullptr};
std::atomic<bool> acceptedPending{false};
yadokaribot::BleController* controller = nullptr;
Pattern current;
uint32_t startedMs = 0, lastFrameMs = 0;

// Blend over the running pattern without changing its timing or BLE state.
struct AcceptedPulse {
    static constexpr uint32_t kRiseMs = 250, kFadeMs = 650;
    bool active = false;
    uint32_t startMs = 0;
    float level = 0;

    void trigger(uint32_t now) {
        // A second acceptance during the fade rises from the current brightness.
        startMs = now - static_cast<uint32_t>(level * kRiseMs);
        active = true;
    }

    void apply(Frame& frame, uint32_t now) {
        const uint32_t elapsed = now - startMs;
        if (elapsed >= kRiseMs + kFadeMs) {
            active = false;
            level = 0;
            return;
        }
        level = elapsed < kRiseMs ? float(elapsed) / kRiseMs
                                  : float(kRiseMs + kFadeMs - elapsed) / kFadeMs;
        const float mix = level * level * (3 - 2 * level);
        const auto blend = [mix](uint8_t from, uint8_t to) {
            return static_cast<uint8_t>(from + (to - from) * mix + 0.5f);
        };
        for (auto& pixel : frame) {
            pixel = {blend(pixel.r, 0), blend(pixel.g, 32), blend(pixel.b, 0)};
        }
    }
};
AcceptedPulse pulse;

bool writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool sendFrame(const Frame& frame) {
    // Match M5Stack's U222 firmware and Arduino driver. The shared buffer
    // contains 16 little-endian 0x00RRGGBB slots, refresh is per channel.
    constexpr uint8_t kRgbBuffer = 0x80;
    constexpr uint8_t kRgbConfig = 0x60 + kChannel;
    constexpr uint8_t kRefresh = 0x20;
    static_assert(kCount <= 16);

    Wire.beginTransmission(address);
    Wire.write(kRgbBuffer);
    for (const Color& pixel : frame) {
        Wire.write(pixel.b);
        Wire.write(pixel.g);
        Wire.write(pixel.r);
        Wire.write(uint8_t{0});
    }
    if (Wire.endTransmission() != 0) return false;
    return writeRegister(kRgbConfig, kRefresh | kCount);
}

bool configureStrip() {
    constexpr uint8_t kModeRegister = 0x00 + kChannel;
    constexpr uint8_t kRgbMode = 4;
    return writeRegister(kModeRegister, kRgbMode);
}

void publishState() {
    if (controller) controller->publish(ready ? current.bleCommand() : "PIX ERROR");
}

}  // namespace

void handleAccepted() {
    acceptedPending.store(true);
}

void handleCommand(std::string_view arguments) {
    const auto queue = requests.load();
    Pattern requested;
    if (queue && requested.parse(arguments)) xQueueOverwrite(queue, &requested);
}

void handleTag(JsonObjectConst attributes) {
    const auto queue = requests.load();
    if (!queue || attributes.size() != 1) return;
    const JsonPairConst attribute = *attributes.begin();
    const JsonString key = attribute.key();
    Pattern requested;
    if (requested.parseTag({key.c_str(), key.size()}, attribute.value().as<std::string_view>())) {
        xQueueOverwrite(queue, &requested);
    }
}

void begin(uint8_t servoAddress, yadokaribot::BleController* ble) {
    if (requests.load()) return;
    address = servoAddress;
    ready = configureStrip() && sendFrame(Frame{});
    lastFrameMs = millis();
    Serial.printf("[LED] CH%u boot OFF: %s\n", kChannel, ready ? "sent" : "retry");

    // Both receivers publish by value to the same queue, even without a BLE client.
    controller = ble;
    const auto queue = xQueueCreate(1, sizeof(Pattern));
    if (!queue) ready = false;
    requests.store(queue);
    publishState();
}

void update() {
    const auto queue = requests.load();
    if (!queue) return;
    const uint32_t now = millis();
    if (acceptedPending.exchange(false)) pulse.trigger(now);
    const bool changed = xQueueReceive(queue, &current, 0) == pdTRUE;
    if (changed) {
        startedMs = now;
        pulse = {};  // Explicit LED commands take precedence, including OFF.
    }
    const bool animated = pulse.active ||
        (current.mode != Pattern::Mode::Off && current.mode != Pattern::Mode::Manual);
    if (!ready) {
        if (now - lastFrameMs < kRetryMs) return;
    } else if (!changed && (!animated || now - lastFrameMs < kFrameMs)) {
        return;
    }

    lastFrameMs = now;
    auto frame = current.render(now - startedMs);
    if (pulse.active) pulse.apply(frame, now);
    const bool ok = (ready || configureStrip()) && sendFrame(frame);
    if (changed || ok != ready) {
        ready = ok;
        publishState();
        Serial.printf("[LED] mode=%u frame=%s\n", static_cast<unsigned>(current.mode), ok ? "sent" : "failed");
    }
}

}  // namespace ledstrip
