#include "SpeakerOutput.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace yadokaribot {
namespace {
constexpr uint8_t kPcmChannel = 0;
constexpr uint8_t kToneChannel = 1;
constexpr uint32_t kSubmitRetryMs = 220;
constexpr uint32_t kDeviceStallMs = 5000;

int16_t* allocatePsramRing(size_t samples) {
    const size_t bytes = samples * sizeof(int16_t);
    if (ESP.getFreePsram() <= bytes + 65536) return nullptr;
    return static_cast<int16_t*>(ps_malloc(bytes));
}
}

SpeakerOutput::~SpeakerOutput() {
    end();
}

void SpeakerOutput::playbackTaskTrampoline(void* param) {
    auto* self = static_cast<SpeakerOutput*>(param);
    if (self) {
        self->playbackTaskLoop();
        self->taskRunning_ = false;
    }
    vTaskDelete(nullptr);
}

void SpeakerOutput::playbackTaskLoop() {
    while (running_) {
        pumpPlayback();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

bool SpeakerOutput::begin(uint8_t volume) {
    end();
    volume_ = volume;
    if (!M5.Speaker.isEnabled()) {
        ready_ = false;
        return false;
    }

    ring_ = allocatePsramRing(kPsramRingCapacitySamples);
    ringCapacity_ = ring_ ? kPsramRingCapacitySamples : 0;
    if (!ring_) {
        ring_ = static_cast<int16_t*>(malloc(kHeapRingCapacitySamples * sizeof(int16_t)));
        ringCapacity_ = ring_ ? kHeapRingCapacitySamples : 0;
    }
    if (!ring_ || ringCapacity_ == 0) {
        ready_ = false;
        return false;
    }

    auto spkCfg = M5.Speaker.config();
    spkCfg.dma_buf_count = 16;
    spkCfg.dma_buf_len = 256;
    spkCfg.task_priority = 4;
    // M5 releases the PCM slot before its final samples leave I2S. Allow
    // one mixer block plus the configured DMA depth at the output rate.
    const uint32_t frames = (spkCfg.dma_buf_count + 1) * spkCfg.dma_buf_len;
    const uint32_t rate = spkCfg.sample_rate ? spkCfg.sample_rate : 48000;
    drainMs_ = (frames * 1000 + rate - 1) / rate;
    M5.Speaker.config(spkCfg);
    if (!M5.Speaker.begin()) {
        end();
        return false;
    }
    M5.Speaker.setVolume(volume_);
    hwActive_ = true;

    ready_ = true;
    running_ = true;
    taskRunning_ = true;

    BaseType_t ok = xTaskCreatePinnedToCore(
        playbackTaskTrampoline,
        "yadokari_spk",
        4096,
        this,
        3,
        nullptr,
        1);
    if (ok != pdPASS) {
        taskRunning_ = false;
        end();
        return false;
    }
    return true;
}

void SpeakerOutput::end() {
    ready_ = false;
    running_ = false;
    while (taskRunning_) vTaskDelay(1);
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (hwActive_.exchange(false)) M5.Speaker.end();
    stopPcmLocked();
    free(ring_);
    ring_ = nullptr;
    ringCapacity_ = 0;
}

void SpeakerOutput::setVolume(uint8_t volume) {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    volume_ = volume;
    if (ready_) {
        M5.Speaker.setVolume(volume_);
    }
}

bool SpeakerOutput::isPlaying() const {
    return ready_ && (pcmPending_ || M5.Speaker.isPlaying(kToneChannel));
}

bool SpeakerOutput::hasPendingPcm() const {
    return ready_ && pcmPending_;
}

size_t SpeakerOutput::bufferedSamples() const {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    return count_;
}

bool SpeakerOutput::reservePcmLocked(size_t additional) {
    if (additional <= ringCapacity_ - count_) return true;
    if (ringCapacity_ == kHeapRingCapacitySamples || additional > kMaxPsramRingCapacitySamples - count_) {
        return false;
    }

    // Rebuild the unread span in playback order, including a wrapped tail.
    size_t capacity = ringCapacity_;
    while (capacity < count_ + additional) capacity *= 2;
    int16_t* expanded = allocatePsramRing(capacity);
    if (!expanded) return false;
    const size_t first = std::min(count_, ringCapacity_ - tail_);
    std::memcpy(expanded, ring_ + tail_, first * sizeof(int16_t));
    std::memcpy(expanded + first, ring_, (count_ - first) * sizeof(int16_t));
    if (originalRing_) free(ring_);
    else originalRing_ = ring_;
    ring_ = expanded;
    ringCapacity_ = capacity;
    tail_ = 0;
    head_ = count_;
    return true;
}

void SpeakerOutput::clearRingLocked() {
    if (originalRing_) {
        free(ring_);
        ring_ = originalRing_;
        ringCapacity_ = kPsramRingCapacitySamples;
        originalRing_ = nullptr;
    }
    head_ = tail_ = count_ = 0;
}

bool SpeakerOutput::enqueuePcm(const int16_t* samples, size_t sampleCount, uint32_t sampleRate) {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!ready_ || !ring_ || !samples || sampleCount == 0) return false;

    // Skip 44-byte RIFF/WAV header if present
    size_t offset = 0;
    if (sampleCount > 22 && samples[0] == 0x4952 && samples[1] == 0x4646) {
        offset = 22;
    }

    const size_t n = sampleCount - offset;
    if (!reservePcmLocked(n)) return false;
    const size_t first = std::min(n, ringCapacity_ - head_);
    std::memcpy(ring_ + head_, samples + offset, first * sizeof(int16_t));
    std::memcpy(ring_, samples + offset + first, (n - first) * sizeof(int16_t));
    head_ = (head_ + n) % ringCapacity_;
    count_ += n;
    if (sampleRate > 0) sampleRate_ = sampleRate;
    lastEnqueueMs_ = millis();
    pcmPending_ = true;
    return true;
}

void SpeakerOutput::finishPcm() {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    flushPending_ = count_ != 0;
}

void SpeakerOutput::stopPcmLocked() {
    if (hwActive_) M5.Speaker.stop(kPcmChannel);
    clearRingLocked();
    playbackActive_ = false;
    flushPending_ = false;
    rejectedSinceMs_.reset();
    currentAmplitude_ = 0.0f;
    pcmPending_ = false;
}

void SpeakerOutput::stopPcm() {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    stopPcmLocked();
}

void SpeakerOutput::stop() {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    stopPcmLocked();
    if (hwActive_) M5.Speaker.stop(kToneChannel);
}

void SpeakerOutput::playTone(float freqHz, uint32_t durationMs) {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!ready_ || !hwActive_) return;
    M5.Speaker.tone(freqHz, durationMs, kToneChannel);
}

void SpeakerOutput::suspendHardware() {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!ready_ || !hwActive_) return;
    hwActive_ = false;
    M5.Speaker.end();
    if (!count_) stopPcmLocked();
}

void SpeakerOutput::resumeHardware() {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!ready_ || hwActive_) return;
    if (!M5.Speaker.begin()) {
        ready_ = false;
        stopPcmLocked();
        return;
    }
    M5.Speaker.setVolume(volume_);
    hwActive_ = true;
}

void SpeakerOutput::pumpPlayback() {
    std::lock_guard<std::mutex> lock(playbackMutex_);
    if (!ready_ || !hwActive_ || !pcmPending_) return;

    const uint32_t nowMs = millis();
    if (!count_ && !playbackActive_) {
        if (nowMs - drainStartedMs_ >= drainMs_) pcmPending_ = false;
        return;
    }
    const bool flush = flushPending_ || nowMs - lastEnqueueMs_ >= 220;

    if (!playbackActive_) {
        size_t threshold = kStartThresholdSamples;
        if (threshold > ringCapacity_ / 2) {
            threshold = ringCapacity_ / 2;
        }
        if (count_ >= threshold || flush) {
            playbackActive_ = true;
            lastProgressMs_ = nowMs;
        } else {
            return;
        }
    }

    // A wedged device must not keep the response open and the mic suspended.
    if (nowMs - lastProgressMs_ >= kDeviceStallMs && M5.Speaker.isPlaying(kPcmChannel)) {
        stopPcmLocked();
        return;
    }

    while (count_ && M5.Speaker.isPlaying(kPcmChannel) < 2) {
        if (count_ < kPlayChunkSamples && !flush) {
            // A partial buffer can wait for more data after the last slot ran out.
            if (!M5.Speaker.isPlaying(kPcmChannel)) currentAmplitude_ = 0.0f;
            break;
        }

        const size_t n = count_ < kPlayChunkSamples ? count_ : kPlayChunkSamples;
        int16_t* dst = playBuf_[playBufIdx_];
        size_t next = tail_;
        const float gain = gain_.load();
        for (size_t i = 0; i < n; ++i) {
            float v = static_cast<float>(ring_[next]) * gain;
            if (v > 32767.0f) v = 32767.0f;
            if (v < -32768.0f) v = -32768.0f;
            dst[i] = static_cast<int16_t>(v);
            next = (next + 1) % ringCapacity_;
        }
        // A rejected submission still belongs to the ring. Retry on the next tick.
        if (!M5.Speaker.playRaw(dst, n, sampleRate_, false, 1, kPcmChannel)) {
            if (!rejectedSinceMs_) rejectedSinceMs_ = nowMs;
            if (nowMs - *rejectedSinceMs_ >= kSubmitRetryMs) stopPcmLocked();
            return;
        }
        rejectedSinceMs_.reset();
        lastProgressMs_ = nowMs;
        playBufIdx_ = (playBufIdx_ + 1) % kPlayBufCount;
        tail_ = next;
        count_ -= n;

        double sumSq = 0.0;
        for (size_t i = 0; i < n; ++i) {
            double norm = static_cast<double>(dst[i]) / 32768.0;
            sumSq += norm * norm;
        }
        float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(n))) * 4.0f;
        currentAmplitude_ = rms > 1.0f ? 1.0f : rms;
    }

    if (!count_) {
        // M5 borrows playBuf_, so the larger input ring can be released now.
        if (originalRing_) clearRingLocked();
        flushPending_ = false;
        if (M5.Speaker.isPlaying(kPcmChannel)) return;
        playbackActive_ = false;
        currentAmplitude_ = 0.0f;
        drainStartedMs_ = millis();
    }
}

}  // namespace yadokaribot
