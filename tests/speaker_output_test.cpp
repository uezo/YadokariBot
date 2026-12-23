// c++ -std=c++17 -pthread -Itests/host/speaker -Itests/host/microphone -Itests/host -Isrc tests/speaker_output_test.cpp src/SpeakerOutput.cpp -o /tmp/speaker_output_test
#include "SpeakerOutput.h"
#include <M5Unified.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <future>
#include <vector>

using namespace std::chrono_literals;
using yadokaribot::SpeakerOutput;

static std::atomic<uint32_t> nowMs{UINT32_MAX - 40};
unsigned long millis() { return nowMs.load(); }

template<class Predicate>
void waitFor(Predicate ready) {
    const auto limit = std::chrono::steady_clock::now() + 2s;
    while (!ready()) {
        assert(std::chrono::steady_clock::now() < limit);
        std::this_thread::sleep_for(1ms);
    }
}

static void checkQueueCapacity() {
    SpeakerOutput speaker;
    auto& device = M5.Speaker;
    device.played.clear();
    const int16_t pair[] = {21, 22};
    const auto drainRing = [&] {
        speaker.finishPcm();
        waitFor([&] {
            device.slots[0] = 0;
            return speaker.bufferedSamples() == 0;
        });
    };

    // Without PSRAM, a rejected packet cannot leave a partial write or
    // change the playback rate of previously accepted samples.
    constexpr auto heap = SpeakerOutput::kHeapRingCapacitySamples;
    std::vector<int16_t> prefix(heap - 1, 12);
    assert(speaker.begin());
    speaker.suspendHardware();
    assert(speaker.enqueuePcm(prefix.data(), prefix.size(), 24000));
    assert(!speaker.enqueuePcm(pair, 2, 16000));
    assert(speaker.bufferedSamples() == prefix.size());
    assert(speaker.enqueuePcm(pair, 1, 24000));
    assert(!speaker.enqueuePcm(pair, 1, 16000));
    speaker.resumeHardware();
    drainRing();
    speaker.end();
    prefix.push_back(21);
    assert(device.played == prefix && device.lastRate == 24000);
    device.played.clear();

    // A 12-second TTS burst. Let two slots play so the ring wraps before
    // the next 512-byte packet needs more PSRAM.
    ESP.freePsram = 8 * 1024 * 1024;
    constexpr auto initial = SpeakerOutput::kPsramRingCapacitySamples;
    constexpr auto consumed = 2 * SpeakerOutput::kPlayChunkSamples;
    std::vector<int16_t> speech(12 * 24000);
    for (size_t i = 0; i < speech.size(); ++i) speech[i] = static_cast<int16_t>(i % 31013);
    assert(speaker.begin() && ESP.allocations == 1);
    assert(speaker.enqueuePcm(speech.data(), initial, 24000));
    waitFor([&] { return device.slots[0] == 2; });
    assert(speaker.bufferedSamples() == initial - consumed);
    assert(speaker.enqueuePcm(speech.data() + initial, consumed - 1, 24000));
    const size_t next = initial + consumed - 1;
    ESP.failAllocation = true;
    assert(!speaker.enqueuePcm(speech.data() + next, 256, 16000));
    assert(speaker.bufferedSamples() == initial - 1);
    ESP.failAllocation = false;
    for (size_t i = next; i < speech.size(); i += 256) {
        assert(speaker.enqueuePcm(speech.data() + i, std::min<size_t>(256, speech.size() - i), 24000));
    }
    assert(speaker.bufferedSamples() == speech.size() - consumed);
    assert(ESP.allocations > 1);
    drainRing();
    ESP.failAllocation = true;
    assert(!speaker.enqueuePcm(speech.data(), initial + 1, 24000));
    ESP.failAllocation = false;
    speaker.end();
    assert(device.played == speech);
    device.played.clear();

    // A stop discards an expanded queue and releases the extra storage.
    assert(speaker.begin());
    speaker.suspendHardware();
    const unsigned before = ESP.allocations;
    std::vector<int16_t> limit(SpeakerOutput::kMaxPsramRingCapacitySamples, 11);
    assert(speaker.enqueuePcm(limit.data(), limit.size(), 24000));
    assert(!speaker.enqueuePcm(pair, 1, 24000));
    assert(!speaker.enqueuePcm(speech.data(), SIZE_MAX, 24000));
    assert(speaker.bufferedSamples() == limit.size());
    speaker.stopPcm();
    assert(!speaker.hasPendingPcm() && !speaker.bufferedSamples());
    ESP.failAllocation = true;
    assert(!speaker.enqueuePcm(speech.data(), initial + 1, 24000));
    const unsigned after = ESP.allocations;
    assert(after > before && speaker.enqueuePcm(pair, 2));
    assert(ESP.allocations == after);
    speaker.resumeHardware();
    drainRing();
    speaker.end();
    assert(device.played == std::vector<int16_t>({21, 22}));
    ESP.freePsram = 0;
    ESP.failAllocation = false;
    mic_test::worker.join();
}

int main() {
    SpeakerOutput speaker;
    auto& device = M5.Speaker;
    assert(!speaker.hasPendingPcm() && speaker.begin());
    speaker.finishPcm();  // An empty final must not bypass the next prebuffer.
    speaker.playTone(440, 1000);
    assert(speaker.isPlaying() && !speaker.hasPendingPcm());

    const int16_t shortPcm[] = {4096, -4096};
    assert(speaker.enqueuePcm(shortPcm, 2));
    assert(speaker.hasPendingPcm());
    std::this_thread::sleep_for(20ms);
    assert(!device.attempts);
    device.reject = true;
    speaker.finishPcm();
    waitFor([&] { return device.attempts > 0; });
    assert(speaker.hasPendingPcm() && speaker.bufferedSamples() == 2);
    device.reject = false;
    waitFor([&] { return speaker.currentAmplitude() == 0.5f; });
    assert(!speaker.bufferedSamples() && speaker.hasPendingPcm());
    assert(device.slots[0] == 1 && device.slots[1] == 1);

    // The final device slot has been released. Account for output still in
    // DMA across millis() wrap, independently of the overlapping tone.
    device.slots[0] = 0;
    waitFor([&] { return speaker.currentAmplitude() == 0; });
    assert(!speaker.bufferedSamples() && speaker.hasPendingPcm());
    nowMs += 80;
    std::this_thread::sleep_for(15ms);
    assert(speaker.hasPendingPcm());
    nowMs += 20;
    waitFor([&] { return !speaker.hasPendingPcm(); });
    assert(speaker.isPlaying());

    assert(speaker.enqueuePcm(shortPcm, 2));
    speaker.finishPcm();
    waitFor([&] { return device.slots[0] == 1; });
    speaker.stopPcm();
    assert(!speaker.hasPendingPcm() && speaker.isPlaying());
    assert(!device.slots[0] && device.slots[1] == 1);

    // Neither permanent rejections nor stuck PCM slots may hold the mic forever.
    const unsigned attempts = device.attempts;
    device.reject = true;
    assert(speaker.enqueuePcm(shortPcm, 2));
    speaker.finishPcm();
    waitFor([&] { return device.attempts > attempts; });
    nowMs += 220;
    waitFor([&] { return !speaker.hasPendingPcm(); });
    assert(!speaker.bufferedSamples() && speaker.isPlaying());
    device.reject = false;
    assert(speaker.enqueuePcm(shortPcm, 2));
    speaker.finishPcm();
    waitFor([&] { return device.slots[0] == 1; });
    nowMs += 5000;
    waitFor([&] { return !speaker.hasPendingPcm(); });
    assert(!device.slots[0] && speaker.isPlaying());
    speaker.stop();
    assert(!speaker.isPlaying());

    std::array<int16_t, SpeakerOutput::kStartThresholdSamples + 17> audio{};
    audio.fill(4096);
    assert(speaker.enqueuePcm(audio.data(), audio.size()));
    waitFor([&] { return device.slots[0] == 2; });
    device.slots[0] = 0;
    waitFor([&] { return device.slots[0] == 2; });
    assert(speaker.bufferedSamples() == 17 && speaker.hasPendingPcm());
    assert(speaker.currentAmplitude() == 0.5f);
    device.slots[0] = 0;
    waitFor([&] { return speaker.currentAmplitude() == 0.0f; });
    assert(speaker.bufferedSamples() == 17 && speaker.hasPendingPcm());
    speaker.finishPcm();
    waitFor([&] { return device.lastLength == 17; });
    assert(!speaker.bufferedSamples() && speaker.hasPendingPcm());
    speaker.stop();

    // No final event: the inactivity timeout still flushes a tiny message.
    // Hold playRaw open to observe pending status while stop() races submission.
    device.block = true;
    assert(speaker.enqueuePcm(shortPcm, 2));
    nowMs += 220;
    waitFor([&] { return device.submitting.load(); });
    auto stopped = std::async(std::launch::async, [&] { speaker.stopPcm(); });
    assert(stopped.wait_for(10ms) == std::future_status::timeout);
    assert(speaker.hasPendingPcm());
    device.block = false;
    stopped.get();
    assert(!speaker.isPlaying() && !speaker.hasPendingPcm());

    speaker.suspendHardware();
    assert(speaker.enqueuePcm(shortPcm, 2));
    speaker.finishPcm();
    assert(speaker.hasPendingPcm() && !speaker.isHardwareActive());
    speaker.resumeHardware();
    waitFor([&] { return device.slots[0] == 1; });
    speaker.suspendHardware();
    assert(speaker.enqueuePcm(shortPcm, 2));
    device.failBegin = true;
    speaker.resumeHardware();
    assert(!speaker.isReady() && !speaker.hasPendingPcm());
    speaker.end();

    // end() cannot release hardware or buffers while playRaw is still
    // borrowing them, even when it takes longer than the former 200 ms wait.
    device.failBegin = false;
    assert(speaker.begin());
    device.block = true;
    assert(speaker.enqueuePcm(shortPcm, 2));
    speaker.finishPcm();
    waitFor([&] { return device.submitting.load(); });
    auto ending = std::async(std::launch::async, [&] { speaker.end(); });
    waitFor([&] { return !speaker.isReady(); });
    assert(ending.wait_for(250ms) == std::future_status::timeout);
    assert(speaker.isHardwareActive() && device.submitting);
    device.block = false;
    ending.get();
    assert(!device.active && !device.slots[0] && !speaker.bufferedSamples());
    assert(!speaker.enqueuePcm(shortPcm, 2));

    // Task creation failure must leave a clean, restartable output.
    mic_test::failTask = true;
    assert(!speaker.begin());
    assert(!speaker.isReady() && !speaker.isHardwareActive() && !device.active);
    mic_test::failTask = false;
    assert(speaker.begin() && !speaker.hasPendingPcm() && !speaker.bufferedSamples());
    assert(speaker.enqueuePcm(shortPcm, 2));
    speaker.finishPcm();
    waitFor([&] { return device.slots[0] == 1; });
    speaker.end();
    assert(!device.active && !device.slots[0] && !speaker.isPlaying());
    mic_test::worker.join();  // Reuse the host microphone's FreeRTOS task mock.
    checkQueueCapacity();
}
