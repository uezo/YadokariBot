#pragma once

#include <freertos/FreeRTOS.h>
#include <atomic>
#include <chrono>
#include <string_view>
#include <thread>

namespace ws_test {
inline std::thread worker, captureWorker;
inline std::atomic<int> tasks{0};
inline bool failTask = false;
inline void join() {
    if (worker.joinable()) worker.join();
    if (captureWorker.joinable()) captureWorker.join();
}
}

inline int xTaskCreatePinnedToCore(void (*task)(void*), const char* name, int, void* arg, int, void**, int) {
    if (ws_test::failTask) return 0;
    // The microphone and the socket run concurrently. Only join the previous task of this kind.
    const bool capture = std::string_view(name) == "yadokari_mic";
    auto& worker = capture ? ws_test::captureWorker : ws_test::worker;
    if (worker.joinable()) worker.join();
    if (!capture) ++ws_test::tasks;
    worker = std::thread(task, arg);
    return pdPASS;
}
inline TaskHandle_t xTaskGetCurrentTaskHandle() {
    static thread_local int id;
    return &id;
}
inline void vTaskDelay(int ticks) { std::this_thread::sleep_for(std::chrono::milliseconds(ticks)); }
inline void vTaskDelete(void*) {}
