#pragma once

#include "FreeRTOS.h"
#include <chrono>
#include <thread>

namespace mic_test {
inline std::thread worker;
inline bool failTask = false;
}

inline int xTaskCreatePinnedToCore(void (*task)(void*), const char*, int, void* arg, int, void**, int) {
    if (mic_test::failTask) return 0;
    if (mic_test::worker.joinable()) mic_test::worker.join();
    mic_test::worker = std::thread(task, arg);
    return pdPASS;
}
inline void vTaskDelay(int ticks) { std::this_thread::sleep_for(std::chrono::milliseconds(ticks)); }
inline void vTaskDelete(void*) {}
