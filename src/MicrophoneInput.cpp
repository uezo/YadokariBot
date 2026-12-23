#include "MicrophoneInput.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace yadokaribot {

MicrophoneInput::~MicrophoneInput() {
    end();
}

void MicrophoneInput::configure(uint32_t sampleRate, uint8_t magnification, size_t frameSamples) {
    if (isReady()) end();
    sampleRate_ = sampleRate > 0 ? sampleRate : defaults::kMicSampleRate;
    magnification_ = magnification > 0 ? magnification : defaults::kMicMagnification;
    frameSamples_ = frameSamples > 0 ? frameSamples : defaults::kMicFrameSamples;
}

bool MicrophoneInput::begin(bool initiallyMuted) {
    end();
    if (!M5.Mic.isEnabled() || frameSamples_ > SIZE_MAX / sizeof(int16_t) / kQueueDepth) return false;

    const size_t bytes = frameSamples_ * sizeof(int16_t);
    recordBuf_ = static_cast<int16_t*>(malloc(bytes));
    dropBuf_ = static_cast<int16_t*>(malloc(bytes));
    if (recordBuf_ && dropBuf_) queue_ = xQueueCreate(kQueueDepth, bytes);
    if (!queue_) {
        end();
        return false;
    }

    mode_.store(initiallyMuted ? MicrophoneMode::Muted : MicrophoneMode::Continuous);
    ready_.store(true);
    return true;
}

void MicrophoneInput::end() {
    ready_.store(false);
    mode_.store(MicrophoneMode::Muted);
    stopCapture();
    if (queue_) {
        vQueueDelete(queue_);
        queue_ = nullptr;
    }
    free(recordBuf_);
    recordBuf_ = nullptr;
    free(dropBuf_);
    dropBuf_ = nullptr;
}

void MicrophoneInput::setMuted(bool muted) {
    if (!isReady()) return;
    if (isPushToTalkActive()) stopCapture();
    mode_.store(muted ? MicrophoneMode::Muted : MicrophoneMode::Continuous);
    if (muted && isCapturing()) stopCapture();
}

void MicrophoneInput::captureTaskTrampoline(void* param) {
    auto* self = static_cast<MicrophoneInput*>(param);
    if (self) {
        self->captureTaskLoop();
        self->taskRunning_.store(false);
    }
    vTaskDelete(nullptr);
}

void MicrophoneInput::captureTaskLoop() {
    while (isCapturing()) {
        if (!M5.Mic.record(recordBuf_, frameSamples_, sampleRate_)) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        // record() only submits the buffer. Keep one request outstanding so
        // canceled or partially filled frames never survive a mute/unmute cycle.
        while (isCapturing() && M5.Mic.isRecording()) vTaskDelay(1);
        if (!isCapturing()) break;
        if (recording_.pcm) {
            const size_t remaining = recordingCapacity_ - recording_.samples;
            const size_t count = frameSamples_ < remaining ? frameSamples_ : remaining;
            std::memcpy(recording_.pcm.get() + recording_.samples, recordBuf_, count * sizeof(int16_t));
            recording_.samples += count;
            if (recording_.samples == recordingCapacity_) break;
            continue;
        }
        if (xQueueSend(queue_, recordBuf_, 0) != pdTRUE) {
            // Retry even if the consumer already drained the full queue.
            xQueueReceive(queue_, dropBuf_, 0);
            xQueueSend(queue_, recordBuf_, 0);
        }
    }
}

bool MicrophoneInput::startCapture() {
    if (!isReady() || isMuted()) return false;
    if (isCapturing()) return true;
    return startHardware();
}

bool MicrophoneInput::startPushToTalk() {
    if (!isReady() || mode() != MicrophoneMode::Muted || isCapturing() ||
        size_t(sampleRate_) > SIZE_MAX / sizeof(int16_t) / kMaxPttSeconds) return false;
    recordingCapacity_ = size_t(sampleRate_) * kMaxPttSeconds;
    recording_.pcm.reset(static_cast<int16_t*>(ps_malloc(recordingCapacity_ * sizeof(int16_t))));
    recording_.samples = 0;
    if (!recording_.pcm || !startHardware()) {
        recording_ = {};
        return false;
    }
    mode_.store(MicrophoneMode::PushToTalk);
    return true;
}

MicrophoneInput::Recording MicrophoneInput::finishPushToTalk() {
    if (!isPushToTalkActive()) return {};
    stopHardware();
    return std::move(recording_);
}

bool MicrophoneInput::startHardware() {
    clearQueue();
    auto cfg = M5.Mic.config();
    cfg.sample_rate = sampleRate_;
    cfg.magnification = magnification_;
    M5.Mic.config(cfg);

    if (!M5.Mic.begin()) {
        return false;
    }

    capturing_.store(true);
    taskRunning_.store(true);
    BaseType_t ok = xTaskCreatePinnedToCore(
        captureTaskTrampoline,
        "yadokari_mic",
        4096,
        this,
        2,
        nullptr,
        1);
    if (ok != pdPASS) {
        taskRunning_.store(false);
        capturing_.store(false);
        M5.Mic.end();
        return false;
    }
    return true;
}

void MicrophoneInput::stopCapture() {
    stopHardware();
    recording_ = {};
}

void MicrophoneInput::stopHardware() {
    if (!capturing_.exchange(false)) return;
    ++captureGeneration_;
    while (taskRunning_.load()) vTaskDelay(1);
    M5.Mic.end();
    clearQueue();
    if (isPushToTalkActive()) mode_.store(MicrophoneMode::Muted);
}

bool MicrophoneInput::dequeueFrame(int16_t* dest) {
    // A full stop and restart can occur while the consumer is copying a frame.
    const uint32_t generation = captureGeneration_.load();
    if (!dest || isMuted() || !isCapturing()) return false;
    return xQueueReceive(queue_, dest, 0) == pdTRUE && !isMuted() && isCapturing() &&
           generation == captureGeneration_.load();
}

void MicrophoneInput::clearQueue() {
    if (queue_) {
        xQueueReset(queue_);
    }
}

}  // namespace yadokaribot
