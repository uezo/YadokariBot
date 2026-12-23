#pragma once

#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <vector>

struct TestEsp {
    size_t freePsram = 0;
    bool failAllocation = false;
    unsigned allocations = 0;
    size_t getFreePsram() const { return freePsram; }
};
inline TestEsp ESP;
inline void* ps_malloc(size_t n) {
    ++ESP.allocations;
    return ESP.failAllocation ? nullptr : std::malloc(n);
}

// Simulate two M5 request slots per channel. Only the test drains the slots.
struct TestSpeaker {
    struct Settings {
        uint32_t sample_rate = 48000, dma_buf_count = 0, dma_buf_len = 0, task_priority = 0;
    } settings;
    bool active = false, failBegin = false;
    std::atomic<bool> reject{false}, block{false}, submitting{false};
    std::atomic<unsigned> slots[2]{};
    std::atomic<unsigned> attempts{0};
    std::atomic<size_t> lastLength{0};
    std::atomic<uint32_t> lastRate{0};
    std::vector<int16_t> played;

    Settings config() const { return settings; }
    void config(Settings value) { settings = value; }
    bool isEnabled() const { return true; }
    bool begin() { return active = !failBegin; }
    void end() { active = false; slots[0] = slots[1] = 0; }
    void setVolume(uint8_t) {}
    unsigned isPlaying(int channel) const { return slots[channel].load(); }
    void stop(int channel) { slots[channel] = 0; }
    void tone(float, uint32_t, int channel) { assert(active); slots[channel] = 1; }
    bool playRaw(const int16_t* samples, size_t length, uint32_t rate, bool, int, int channel) {
        assert(active && slots[channel] < 2);
        ++attempts;
        submitting = true;
        while (block) std::this_thread::yield();
        submitting = false;
        if (reject) return false;
        played.insert(played.end(), samples, samples + length);
        lastRate = rate;
        lastLength = length;
        ++slots[channel];
        return true;
    }
};

struct TestM5 { TestSpeaker Speaker; };
inline TestM5 M5;
