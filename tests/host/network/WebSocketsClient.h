#pragma once

#include <Arduino.h>
#include <freertos/task.h>
#include <cassert>
#include <deque>
#include <functional>
#include <future>
#include <mutex>

enum WStype_t { WStype_CONNECTED, WStype_DISCONNECTED, WStype_TEXT, WStype_PONG };

namespace ws_test {
inline std::atomic<int> begins{0}, loops{0}, disconnects{0}, starts{0}, commands{0};
inline std::atomic<bool> blockLoop{false}, online{true}, paused{false};
inline std::atomic<bool> blockStart{false};
inline std::atomic<bool> failNextCommand{false};
inline std::atomic<int> pings{0};
inline std::atomic<bool> failNextPing{false};
inline std::atomic<bool> useSsl{false};
inline std::string host;
inline std::string lastCommand;
inline std::mutex inboxMutex;
inline std::deque<std::pair<std::string, std::promise<void>>> inbox;

inline std::future<void> queueText(std::string text) {
    std::lock_guard<std::mutex> lock(inboxMutex);
    return inbox.emplace_back(std::move(text), std::promise<void>{}).second.get_future();
}

// Wait for this frame's callbacks before observing bot state on the test thread.
inline void receiveText(std::string text) {
    auto done = queueText(std::move(text));
    assert(done.wait_for(std::chrono::seconds(2)) == std::future_status::ready);
    done.get();
}
}

class WebSocketsClient {
    std::function<void(WStype_t, uint8_t*, size_t)> event_;
    bool connected_ = false;

public:
    void begin(const char* name, uint16_t, const char*, bool ssl = false) {
        ws_test::host = name;
        ws_test::useSsl = ssl;
        ++ws_test::begins;
    }
    void beginSSL(const char* host, uint16_t port, const char* path) { begin(host, port, path, true); }
    void onEvent(decltype(event_) callback) { event_ = callback; }
    void setReconnectInterval(uint32_t) {}
    void loop() {
        ++ws_test::loops;
        if (ws_test::blockLoop) {
            ws_test::paused = true;
            while (ws_test::blockLoop) vTaskDelay(1);
            ws_test::paused = false;
        }
        if (!ws_test::online) {
            disconnect();
            return;
        }
        if (!connected_) {
            connected_ = true;
            event_(WStype_CONNECTED, nullptr, 0);
        }
        std::unique_lock<std::mutex> lock(ws_test::inboxMutex);
        if (ws_test::inbox.empty()) return;
        auto [text, done] = std::move(ws_test::inbox.front());
        ws_test::inbox.pop_front();
        lock.unlock();
        event_(WStype_TEXT, reinterpret_cast<uint8_t*>(text.data()), text.size());
        done.set_value();
    }
    void disconnect() {
        if (!connected_) return;
        connected_ = false;
        ++ws_test::disconnects;
        event_(WStype_DISCONNECTED, nullptr, 0);
    }
    bool sendPing(uint8_t* payload, size_t length) {
        assert(connected_ && length <= 125);
        ++ws_test::pings;
        if (ws_test::failNextPing.exchange(false)) return false;
        event_(WStype_PONG, payload, length);
        return true;
    }
    bool sendTXT(const char* text, size_t length) {
        return sendTXT(String(text, length));
    }
    bool sendTXT(const String& text) {
        if (text.find("\"type\":\"start\"") != String::npos) {
            ++ws_test::starts;
            while (ws_test::blockStart) vTaskDelay(1);
        } else {
            ws_test::lastCommand = text;
            ++ws_test::commands;
            if (ws_test::failNextCommand.exchange(false)) return false;
        }
        return connected_;
    }
};
