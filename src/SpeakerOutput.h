#pragma once

#include "Defaults.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace yadokaribot {

class SpeakerOutput {
public:
    static constexpr size_t kPsramRingCapacitySamples = 98304;  // Initial 192 KiB
    static constexpr size_t kMaxPsramRingCapacitySamples = 8 * kPsramRingCapacitySamples;  // 1.5 MiB
    static constexpr size_t kHeapRingCapacitySamples = 8192;    // ~0.5s @ 16kHz fallback
    static constexpr size_t kPlayChunkSamples = 1024;
    static constexpr size_t kStartThresholdSamples = 4096;      // ~256ms pre-buffer
    static constexpr uint8_t kPlayBufCount = 3;                 // Triple buffer

    SpeakerOutput() = default;
    ~SpeakerOutput();

    // The owning task manages the lifetime. end() waits for both the
    // playback worker and M5's mixer to release their buffers.
    bool begin(uint8_t volume = defaults::kSpeakerVolume);
    void end();
    void setVolume(uint8_t volume);
    uint8_t volume() const { return volume_.load(); }
    void setGain(float gain) { gain_ = gain > 0.0f ? gain : 1.0f; }

    bool isReady() const { return ready_; }
    bool isPlaying() const;
    // Includes prebuffering, pending submissions, and an estimate of the I2S
    // output tail. Local tones do not keep a speech response open.
    bool hasPendingPcm() const;
    float currentAmplitude() const { return currentAmplitude_; }
    size_t bufferedSamples() const;

    // Accept the entire packet or leave existing audio unchanged. Never wait
    // for the speaker to drain. PSRAM grows on demand until the queue empties.
    bool enqueuePcm(const int16_t* samples, size_t sampleCount, uint32_t sampleRate = 16000);
    // Allow a short final buffer to play immediately. Does not wait for playback.
    void finishPcm();
    void stopPcm();  // Interrupt only the PCM stream, preserving local tones.
    void stop();
    void playTone(float freqHz, uint32_t durationMs);

    // Half-duplex I2S handoff with MicrophoneInput
    void suspendHardware();
    void resumeHardware();
    bool isHardwareActive() const { return hwActive_; }

    // No-op when dedicated FreeRTOS task is running
    void update() {}

private:
    static void playbackTaskTrampoline(void* param);
    void playbackTaskLoop();
    void pumpPlayback();
    bool reservePcmLocked(size_t additional);
    void clearRingLocked();
    void stopPcmLocked();

    // Serialize the ring, M5 submissions, and half-duplex hardware switches.
    mutable std::mutex playbackMutex_;
    std::atomic<bool> ready_{false};
    std::atomic<bool> running_{false};
    std::atomic<bool> taskRunning_{false};
    std::atomic<bool> hwActive_{false};
    std::atomic<bool> pcmPending_{false};
    bool playbackActive_ = false;
    bool flushPending_ = false;
    uint32_t lastProgressMs_ = 0;
    std::optional<uint32_t> rejectedSinceMs_;
    uint32_t drainStartedMs_ = 0;
    uint32_t drainMs_ = 0;
    std::atomic<uint8_t> volume_{defaults::kSpeakerVolume};
    std::atomic<float> gain_{1.0f};
    uint32_t sampleRate_ = 16000;
    uint32_t lastEnqueueMs_ = 0;

    int16_t* ring_ = nullptr;
    int16_t* originalRing_ = nullptr;  // Kept during a burst so shrinking cannot fail.
    size_t ringCapacity_ = 0;
    size_t head_ = 0;
    size_t tail_ = 0;
    size_t count_ = 0;

    int16_t playBuf_[kPlayBufCount][kPlayChunkSamples] = {};
    uint8_t playBufIdx_ = 0;
    std::atomic<float> currentAmplitude_{0.0f};
};

}  // namespace yadokaribot
