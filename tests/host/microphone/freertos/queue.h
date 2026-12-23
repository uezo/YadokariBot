#pragma once

#include "FreeRTOS.h"
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

namespace mic_test {
struct Queue {
    size_t depth, bytes;
    std::mutex mutex;
    std::deque<std::vector<char>> frames;
};
inline bool failQueue = false;
// Deterministic interleavings with the other task, after releasing the queue lock.
inline std::function<void()> afterFull;
inline std::function<void()> afterReceive;
}
using QueueHandle_t = mic_test::Queue*;

inline QueueHandle_t xQueueCreate(size_t depth, size_t bytes) {
    return mic_test::failQueue ? nullptr : new mic_test::Queue{depth, bytes, {}, {}};
}
inline void vQueueDelete(QueueHandle_t q) { delete q; }
inline void xQueueReset(QueueHandle_t q) {
    std::lock_guard<std::mutex> lock(q->mutex);
    q->frames.clear();
}
inline int xQueueSend(QueueHandle_t q, const void* data, int) {
    {
        std::lock_guard<std::mutex> lock(q->mutex);
        if (q->frames.size() < q->depth) {
            q->frames.emplace_back(q->bytes);
            std::memcpy(q->frames.back().data(), data, q->bytes);
            return pdTRUE;
        }
    }
    if (mic_test::afterFull) mic_test::afterFull();
    return 0;
}
inline int xQueueReceive(QueueHandle_t q, void* data, int) {
    {
        std::lock_guard<std::mutex> lock(q->mutex);
        if (q->frames.empty()) return 0;
        std::memcpy(data, q->frames.front().data(), q->bytes);
        q->frames.pop_front();
    }
    if (mic_test::afterReceive) mic_test::afterReceive();
    return pdTRUE;
}
