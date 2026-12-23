#pragma once

#include "Defaults.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

namespace yadokaribot {

enum class MicrophoneMode : uint8_t { Muted, Continuous, PushToTalk };

class MicrophoneInput {
public:
    static constexpr size_t kQueueDepth = 8;

    MicrophoneInput() = default;
    ~MicrophoneInput();

    // One owner controls the microphone. Stop frame consumers before reconfiguration
    // or teardown. Changing the frame size requires a fresh queue and begin().
    void configure(uint32_t sampleRate, uint8_t magnification, size_t frameSamples);

    // Standalone users can startCapture() directly. The bot passes its mute setting.
    bool begin(bool initiallyMuted = false);
    void end();

    // Mode describes the input policy. isCapturing() tracks actual I2S use.
    MicrophoneMode mode() const { return mode_.load(); }
    void setMuted(bool muted);
    // This reports the continuous stream's mute setting, including during PTT.
    bool isMuted() const { return mode() != MicrophoneMode::Continuous; }

    // Start/stop active I2S capture (for half-duplex sharing with SpeakerOutput)
    bool startCapture();
    void stopCapture();

    // PTT has its own capture destination. The streaming permission stays muted.
    static constexpr uint32_t kMaxPttSeconds = 30;
    struct Recording {
        std::unique_ptr<int16_t, decltype(&std::free)> pcm{nullptr, &std::free};
        size_t samples = 0;
    };
    bool startPushToTalk();
    bool isPushToTalkActive() const { return mode() == MicrophoneMode::PushToTalk; }
    bool isPushToTalkFull() const { return isPushToTalkActive() && !taskRunning_.load(); }
    Recording finishPushToTalk();

    bool isReady() const { return ready_.load(); }
    bool isCapturing() const { return capturing_.load(); }
    size_t frameSamples() const { return frameSamples_; }
    uint32_t sampleRate() const { return sampleRate_; }

    bool dequeueFrame(int16_t* dest);
    void clearQueue();

private:
    static void captureTaskTrampoline(void* param);
    void captureTaskLoop();
    bool startHardware();
    void stopHardware();

    std::atomic<bool> ready_{false};
    std::atomic<MicrophoneMode> mode_{MicrophoneMode::Muted};
    std::atomic<bool> capturing_{false};
    std::atomic<uint32_t> captureGeneration_{0};
    std::atomic<bool> taskRunning_{false};
    // Only the capture task writes samples until stopHardware() joins it.
    Recording recording_;
    size_t recordingCapacity_ = 0;

    uint32_t sampleRate_ = defaults::kMicSampleRate;
    uint8_t magnification_ = defaults::kMicMagnification;
    size_t frameSamples_ = defaults::kMicFrameSamples;

    QueueHandle_t queue_ = nullptr;
    int16_t* recordBuf_ = nullptr;
    int16_t* dropBuf_ = nullptr;
};

}  // namespace yadokaribot
