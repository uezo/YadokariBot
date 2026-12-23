#pragma once

#include "../Psram.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <thread>

// record() accepts a buffer. Only the test can complete that request.
struct TestMicrophone {
    struct Settings { uint32_t sample_rate; uint8_t magnification; } settings{};
    bool enabled = true;
    bool running = false;
    bool failBegin = false;
    std::atomic<bool> failNextRecord{false};
    std::atomic<int16_t*> pending{nullptr};
    size_t samples = 0;

    bool isEnabled() const { return enabled; }
    Settings config() const { return settings; }
    void config(Settings value) { settings = value; }
    bool begin() { return running = !failBegin; }
    void end() { pending = nullptr; running = false; }
    bool record(int16_t* data, size_t count, uint32_t rate) {
        assert(running && rate == settings.sample_rate && !pending.load());
        if (failNextRecord.exchange(false)) return false;
        samples = count;
        pending = data;
        return true;
    }
    int isRecording() const { return pending.load() ? 1 : 0; }

    void waitForRequest() const {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!isRecording()) {
            assert(std::chrono::steady_clock::now() < limit);
            std::this_thread::yield();
        }
    }
    void finish(int16_t value) {
        std::fill_n(pending.load(), samples, value);
        pending = nullptr;
        waitForRequest();
    }
};

constexpr int I2C_NUM_1 = 1;
struct TestInternalBus {
    void begin(int, int, int) {}
};

struct TestImu {
    enum { sensor_mask_accel = 1, sensor_mask_gyro = 2, sensor_mask_mag = 4 };
    struct Sample {
        struct { float x, y, z; } accel{0, 0, 1};
        struct { float x, y, z; } gyro{};
    } data;
    uint8_t mask = sensor_mask_accel | sensor_mask_gyro;
    bool enabled = true;
    void begin(TestInternalBus*, int) {}
    bool isEnabled() const { return enabled; }
    uint8_t update() const { return enabled ? mask : 0; }
    Sample getImuData() const { return data; }
};

struct TestM5 {
    TestMicrophone Mic;
    TestImu Imu;
    TestInternalBus In_I2C;
    int getBoard() const { return 0; }
};
inline TestM5 M5;
