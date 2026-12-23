#include "WebSocketClient.h"

#include <Arduino.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>
#include "mbedtls/base64.h"

namespace yadokaribot {

namespace {
constexpr uint32_t kIdlePingMs = 5000;
constexpr uint32_t kResponsePingMs = 1000;
constexpr uint32_t kResponsePingExpiryMs = 60000;

// The peer echoes these bytes in its Pong. No application message is involved.
struct PingPayload {
    uint32_t sentMs;
    uint32_t intervalMs;
};

template <typename Callback, typename... Args>
void notify(Callback internal, const std::atomic<Callback>& listener, const Args&... args) {
    if (internal) internal(args...);
    if (auto cb = listener.load()) cb(args...);
}
}  // namespace

std::atomic<WebSocketClient*> WebSocketClient::owner_{nullptr};

WebSocketClient::~WebSocketClient() {
    end();
    free(rxRawBuf_);
    free(txPcmBuf_);
    free(txB64Buf_);
}

bool WebSocketClient::begin(const char* host,
                            uint16_t port,
                            const char* path,
                            const char* userId,
                            bool useSsl,
                            uint32_t reconnectIntervalMs) {
    if (!host || !*host || !port || strnlen(host, sizeof(host_)) == sizeof(host_) ||
        (path && strnlen(path, sizeof(path_)) == sizeof(path_)) ||
        (userId && strnlen(userId, sizeof(userId_)) == sizeof(userId_))) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(txMutex_);
        WebSocketClient* idle = nullptr;
        if (!owner_.compare_exchange_strong(idle, this)) return false;
        stopRequested_ = false;
        retrying_ = false;
    }

    strlcpy(host_, host, sizeof(host_));
    port_ = port;
    strlcpy(path_, (path && *path) ? path : "/ws", sizeof(path_));
    strlcpy(userId_, userId ? userId : "yadokari", sizeof(userId_));
    useSsl_ = useSsl;
    reconnectIntervalMs_ = reconnectIntervalMs;

    Serial.printf("[WS] begin %s://%s:%u (Core 0 task)\n", useSsl_ ? "wss" : "ws", host_, port_);
    if (xTaskCreatePinnedToCore(wsTaskTrampoline, "yadokari_ws", 10240, this, 2, nullptr, 0) != pdPASS) {
        Serial.println("[WS] failed to create WS task");
        owner_.store(nullptr);
        return false;
    }
    return true;
}

void WebSocketClient::requestStop() {
    std::lock_guard<std::mutex> lock(txMutex_);
    stopRequested_ = true;
}

void WebSocketClient::end() {
    if (!isRunning()) return;
    requestStop();
    if (taskHandle_.load() == xTaskGetCurrentTaskHandle()) return;
    while (isRunning()) vTaskDelay(1);
}

void WebSocketClient::wsTaskTrampoline(void* param) {
    auto* self = static_cast<WebSocketClient*>(param);
    self->taskHandle_.store(xTaskGetCurrentTaskHandle());
    self->wsTaskLoop();
    self->taskHandle_.store(nullptr);
    // Releasing ownership allows another begin() or destruction. Never touch self afterwards.
    owner_.store(nullptr);
    vTaskDelete(nullptr);
}

void WebSocketClient::wsTaskLoop() {
    if (useSsl_) {
        ws_.beginSSL(host_, port_, path_);
    } else {
        ws_.begin(host_, port_, path_);
    }
    ws_.onEvent([this](WStype_t type, uint8_t* payload, size_t length) {
        onEvent(type, payload, length);
    });
    ws_.setReconnectInterval(reconnectIntervalMs_);

    while (!stopRequested_.load()) {
        if (networkAvailable_ && !networkAvailable_()) {
            // Drop a stale socket once, then let the same client retry when the link returns.
            ws_.disconnect();
            handleDisconnect();
            do {
                vTaskDelay(pdMS_TO_TICKS(50));
            } while (!stopRequested_.load() && !networkAvailable_());
            continue;
        }
        ws_.loop();
        if (isConnected()) {
            pumpPendingCommands();
            pumpAudioUpload();
            pumpPing();
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    ws_.disconnect();
    handleDisconnect();
    ws_.onEvent(nullptr);
}

void WebSocketClient::pumpPing() {
    if (!isConnected()) return;
    const uint32_t now = millis();
    // A lost final must not keep the link in fast mode indefinitely.
    if (ping_.responseActivityMs && now - *ping_.responseActivityMs >= kResponsePingExpiryMs) {
        ping_.responseActivityMs.reset();
    }
    const uint32_t interval = ping_.responseActivityMs ? kResponsePingMs : kIdlePingMs;
    if (now - ping_.lastSentMs < interval) return;

    PingPayload ping{now, interval};
    if (!ws_.sendPing(reinterpret_cast<uint8_t*>(&ping), sizeof(ping))) {
        // As with a short recording write, the peer may have only part of a frame.
        ws_.disconnect();
        handleDisconnect();
        return;
    }
    // Network writes can block. Never catch up by sending a burst of pings.
    ping_.lastSentMs = millis();
}

void WebSocketClient::pumpPendingCommands() {
    bool hasText, hasStop;
    char text[sizeof(pendingInvokeText_)];
    MicrophoneInput::Recording recording;
    {
        std::lock_guard<std::mutex> lock(txMutex_);
        hasStop = std::exchange(hasPendingStop_, false);
        hasText = invokeState_ == InvokeState::TextReady;
        if (hasText) {
            strlcpy(text, pendingInvokeText_, sizeof(text));
            invokeState_ = InvokeState::Empty;
        } else if (invokeState_ == InvokeState::RecordingReady) {
            // Keep the slot occupied through the previous stream's silence tail,
            // including a mute that pumpAudioUpload hasn't seen yet.
            const bool finishingStream = upload_.phase != UploadPhase::Idle &&
                                         mic_ && mic_->mode() != MicrophoneMode::Continuous;
            if (!finishingStream) {
                recording = std::move(pendingRecording_);
                invokeState_ = InvokeState::Empty;
            }
        }
    }
    // All network I/O runs after releasing the slot and mutex.
    if (hasText && isConnected()) sendInvokeImmediate(text);
    if (hasStop && isConnected()) sendStopImmediate();
    if (!recording.pcm || !isConnected()) return;
    upload_ = {};
    const uint32_t start = millis();
    const bool sent = sendRecording(recording);
    if (sent) ping_.responseActivityMs = millis();
    if (audioDebug_) {
        Serial.printf("[PTT] invoke=%s samples=%u send_ms=%u\n", sent ? "sent" : "failed",
                      unsigned(recording.samples), unsigned(millis() - start));
    }
}

void WebSocketClient::handleDisconnect() {
    upload_ = {};
    ping_ = {};
    // Also record failed handshakes, which never reached connected_.
    retrying_ = true;
    {
        std::lock_guard<std::mutex> lock(txMutex_);
        if (!connected_.exchange(false)) return;
        invokeState_ = InvokeState::Empty;
        hasPendingStop_ = false;
        pendingRecording_ = {};
    }
    responseReader_.reset();
    Serial.println("[WS] disconnected");
    notify(internal_.stop, stopCb_);
    notify(internal_.connection, connectionCb_, false);
}

void WebSocketClient::generateSessionId() {
    uint8_t rnd[16];
    for (int i = 0; i < 16; ++i) rnd[i] = static_cast<uint8_t>(esp_random() & 0xFF);
    rnd[6] = (rnd[6] & 0x0F) | 0x40;
    rnd[8] = (rnd[8] & 0x3F) | 0x80;
    snprintf(sessionId_, sizeof(sessionId_),
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             rnd[0], rnd[1], rnd[2], rnd[3], rnd[4], rnd[5], rnd[6], rnd[7],
             rnd[8], rnd[9], rnd[10], rnd[11], rnd[12], rnd[13], rnd[14], rnd[15]);
}

bool WebSocketClient::sendStart() {
    JsonDocument doc;
    doc["type"] = "start";
    doc["session_id"] = sessionId_;
    doc["user_id"] = userId_;
    String out;
    serializeJson(doc, out);
    return !stopRequested_.load() && ws_.sendTXT(out);
}

bool WebSocketClient::sendInvoke(const char* text) {
    std::lock_guard<std::mutex> lock(txMutex_);
    if (!isConnected() || invokeState_ != InvokeState::Empty || !text) return false;
    const size_t length = strnlen(text, sizeof(pendingInvokeText_));
    if (length == sizeof(pendingInvokeText_)) return false;
    std::memcpy(pendingInvokeText_, text, length + 1);
    invokeState_ = InvokeState::TextReady;
    return true;
}

void WebSocketClient::sendInvokeImmediate(const char* text) {
    JsonDocument doc;
    doc["type"] = "invoke";
    doc["session_id"] = sessionId_;
    doc["user_id"] = userId_;
    doc["text"] = text ? text : "";
    doc["allow_merge"] = false;
    doc["wait_in_queue"] = true;
    String out;
    serializeJson(doc, out);
    if (isConnected() && ws_.sendTXT(out)) ping_.responseActivityMs = millis();
}

std::optional<WebSocketClient::RecordingTicket> WebSocketClient::reserveRecording() {
    std::lock_guard<std::mutex> lock(txMutex_);
    if (!isConnected() || invokeState_ != InvokeState::Empty) return std::nullopt;
    invokeState_ = InvokeState::RecordingReserved;
    return RecordingTicket{++recordingId_};
}

bool WebSocketClient::ownsReservationLocked(RecordingTicket ticket) const {
    return invokeState_ == InvokeState::RecordingReserved && ticket.id == recordingId_;
}

bool WebSocketClient::isRecordingReserved(RecordingTicket ticket) {
    std::lock_guard<std::mutex> lock(txMutex_);
    return isConnected() && ownsReservationLocked(ticket);
}

void WebSocketClient::cancelRecording(RecordingTicket ticket) {
    std::lock_guard<std::mutex> lock(txMutex_);
    if (ownsReservationLocked(ticket)) invokeState_ = InvokeState::Empty;
}

bool WebSocketClient::queueRecording(RecordingTicket ticket, MicrophoneInput::Recording&& audio) {
    std::lock_guard<std::mutex> lock(txMutex_);
    if (!audio.pcm || !audio.samples || !isConnected() || !ownsReservationLocked(ticket)) return false;
    pendingRecording_ = std::move(audio);
    invokeState_ = InvokeState::RecordingReady;
    return true;
}

bool WebSocketClient::sendRecording(MicrophoneInput::Recording& audio) {
    // Serialize only the small envelope with ArduinoJson (including escaped IDs).
    // A normal PTT clip exceeds its 65535-byte string limit. Encode the complete
    // PCM into one PSRAM message with a single Base64 padding at the end.
    JsonDocument doc;
    doc["type"] = "invoke";
    doc["session_id"] = sessionId_;
    doc["user_id"] = userId_;
    doc["text"] = "";
    doc["allow_merge"] = false;
    doc["wait_in_queue"] = true;
    if (doc.overflowed()) return false;
    constexpr char field[] = ",\"audio_data\":\"";
    const size_t header = measureJson(doc);
    const size_t pos = header - 1 + sizeof(field) - 1;
    const size_t raw = audio.samples * sizeof(int16_t);
    if (raw > SIZE_MAX / 2) return false;
    const size_t encoded = ((raw + 2) / 3) * 4;
    const size_t length = pos + encoded + 2;
    std::unique_ptr<char, decltype(&std::free)> msg(
        static_cast<char*>(ps_malloc(length + 1)), &std::free);
    if (!msg || serializeJson(doc, msg.get(), header + 1) != header) return false;
    std::memcpy(msg.get() + header - 1, field, sizeof(field) - 1);
    size_t written = 0;
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char*>(msg.get() + pos), encoded + 1, &written,
                              reinterpret_cast<const unsigned char*>(audio.pcm.get()), raw) != 0 ||
        written != encoded) return false;
    audio.pcm.reset();
    std::memcpy(msg.get() + pos + encoded, "\"}", 3);
    if (!isConnected()) return false;
    if (ws_.sendTXT(msg.get(), length)) return true;
    // A short write may have left the peer inside this frame. Never retry the utterance.
    ws_.disconnect();
    handleDisconnect();
    return false;
}

void WebSocketClient::sendStop() {
    std::lock_guard<std::mutex> lock(txMutex_);
    if (!isConnected()) return;
    hasPendingStop_ = true;
}

void WebSocketClient::sendStopImmediate() {
    upload_ = {};
    JsonDocument doc;
    doc["type"] = "stop";
    doc["session_id"] = sessionId_;
    String out;
    serializeJson(doc, out);
    if (!isConnected() || !ws_.sendTXT(out)) return;
    // A server echo is optional. Process this stop just like an inbound one.
    readResponse(doc.as<JsonObjectConst>());
    notify(internal_.stop, stopCb_);
}

std::optional<ResponseChunk> WebSocketClient::readResponse(JsonObjectConst message) {
    std::optional<ResponseEnd> end;
    auto chunk = responseReader_.read(message, end);
    const auto type = message["type"];
    // Acceptance can interrupt the previous response and start a new wait.
    // Cancellation can also arrive before the first start (e.g. no speech).
    if (type == "accepted" || (chunk && !chunk->staleResponse)) {
        ping_.responseActivityMs = millis();
    } else if (end || type == "stop" || type == "canceled" || type == "cancelled" || type == "error") {
        ping_.responseActivityMs.reset();
    }
    if (end) notify(internal_.responseEnd, responseEndCb_, *end);
    return chunk;
}

void WebSocketClient::logAudioInput(const char* event) {
    if (!audioDebug_) return;
    const int rms = upload_.samples ? static_cast<int>(std::sqrt(
        static_cast<double>(upload_.energy) / upload_.samples)) : 0;
    Serial.printf("[AudioIn] %s sent=%u failed=%u peak=%d rms=%d silence=%u\n",
                  event, unsigned(upload_.sent), unsigned(upload_.failed), upload_.peak,
                  rms, unsigned(upload_.zeros));
    upload_.energy = upload_.samples = 0;
    upload_.peak = 0;
}

void WebSocketClient::pumpAudioUpload() {
    if (!isConnected() || !mic_) return;
    // PTT never unmutes the stream or enters its queue. Only a previous
    // continuous stream can have an outstanding end-of-speech tail here.
    const uint32_t now = millis();
    const size_t samples = mic_->frameSamples();
    if (!samples || !mic_->sampleRate()) return;
    // setMuted(true) publishes the mute before stopping capture. Observe
    // capture first so a concurrent release isn't mistaken for a playback pause.
    const bool capturing = mic_->isCapturing();
    const bool continuous = mic_->mode() == MicrophoneMode::Continuous;
    if (!continuous || !capturing) {
        if (upload_.phase == UploadPhase::Streaming) {
            logAudioInput(continuous ? "paused" : "muted");
            upload_.phase = !continuous && upload_.sent ? UploadPhase::SendingSilence : UploadPhase::Idle;
            upload_.mutedAt = upload_.lastSilence = now;
        }
        if (upload_.phase != UploadPhase::SendingSilence) return;
        // AIAvatarKit measures end-of-speech silence in PCM samples, and
        // checks pending recognition on later frames. Keep its clock running
        // briefly after a mute, without keeping the microphone open.
        if (continuous || now - upload_.mutedAt >= 4000) {
            logAudioInput("end");
            upload_ = {};
            return;
        }
        const uint32_t interval = (samples * 1000ULL + mic_->sampleRate() - 1) / mic_->sampleRate();
        if (now - upload_.lastSilence >= interval) {
            upload_.lastSilence = now;
            if (sendAudioData(samples, true)) ++upload_.zeros;
            else ++upload_.failed;
        }
        return;
    }

    if (upload_.phase != UploadPhase::Streaming) {
        upload_ = {};
        upload_.phase = UploadPhase::Streaming;
        upload_.lastLog = now;
        logAudioInput("capture");
    }
    if (now - upload_.lastLog >= 1000) {
        logAudioInput("upload");
        upload_.lastLog = now;
    }

    if (txPcmCapacity_ < samples) {
        free(txPcmBuf_);
        txPcmBuf_ = static_cast<int16_t*>(malloc(samples * sizeof(int16_t)));
        txPcmCapacity_ = txPcmBuf_ ? samples : 0;
    }
    if (!txPcmBuf_) {
        ++upload_.failed;
        return;
    }

    if (mic_->dequeueFrame(txPcmBuf_)) {
        if (audioDebug_) {
            for (size_t i = 0; i < samples; ++i) {
                const int value = std::abs(int(txPcmBuf_[i]));
                if (value > upload_.peak) upload_.peak = value;
                upload_.energy += value * value;
            }
            upload_.samples += samples;
        }
        if (sendAudioData(samples, false)) ++upload_.sent;
        else ++upload_.failed;
    }
}

bool WebSocketClient::sendAudioData(size_t sampleCount, bool silence) {
    if (!isConnected() || !txPcmBuf_ || !sampleCount || sampleCount > txPcmCapacity_) return false;

    size_t rawBytes = sampleCount * sizeof(int16_t);
    if (silence) std::memset(txPcmBuf_, 0, rawBytes);
    size_t b64Need = ((rawBytes + 2) / 3) * 4 + 1;
    if (txB64Capacity_ < b64Need) {
        free(txB64Buf_);
        txB64Buf_ = static_cast<char*>(malloc(b64Need));
        txB64Capacity_ = txB64Buf_ ? b64Need : 0;
    }
    if (!txB64Buf_) return false;

    size_t b64Len = 0;
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char*>(txB64Buf_), txB64Capacity_, &b64Len,
                              reinterpret_cast<const unsigned char*>(txPcmBuf_), rawBytes) != 0) {
        return false;
    }
    txB64Buf_[b64Len] = '\0';

    constexpr char prefix[] = "{\"type\":\"data\",\"session_id\":\"";
    constexpr char field[] = "\",\"audio_data\":\"";
    const size_t expected = sizeof(prefix) - 1 + std::strlen(sessionId_) + sizeof(field) - 1 + b64Len + 2;
    String msg;
    msg.reserve(expected);
    msg = prefix;
    msg += sessionId_;
    msg += field;
    msg += txB64Buf_;
    msg += "\"}";
    if (msg.length() != expected || !isConnected()) return false;
    const bool capturing = mic_->isCapturing();
    const bool continuous = mic_->mode() == MicrophoneMode::Continuous;
    if (silence ? continuous : (!capturing || !continuous)) return false;
    return ws_.sendTXT(msg);
}

bool WebSocketClient::ensureRxBuf(size_t bytes) {
    if (rxRawCapacity_ >= bytes) return true;
    free(rxRawBuf_);
    rxRawBuf_ = static_cast<uint8_t*>(ps_malloc(bytes));
    if (!rxRawBuf_) rxRawBuf_ = static_cast<uint8_t*>(malloc(bytes));
    rxRawCapacity_ = rxRawBuf_ ? bytes : 0;
    return rxRawBuf_ != nullptr;
}

void WebSocketClient::decodeAudio(const char* base64, ResponseChunk& chunk) {
    if (!base64 || !*base64) return;
    const size_t length = std::strlen(base64);
    if (!ensureRxBuf(((length + 3) / 4) * 3)) return;
    size_t bytes = 0;
    if (mbedtls_base64_decode(rxRawBuf_, rxRawCapacity_, &bytes,
                              reinterpret_cast<const unsigned char*>(base64), length) != 0) return;
    chunk.pcmData = reinterpret_cast<const int16_t*>(rxRawBuf_);
    chunk.pcmSamples = bytes / sizeof(int16_t);
    chunk.amplitude = computeAmplitude(chunk.pcmData, chunk.pcmSamples);
}

float WebSocketClient::computeAmplitude(const int16_t* pcm, size_t samples) const {
    if (!pcm || samples == 0) return 0.0f;
    size_t start = 0;
    if (samples > 22 && pcm[0] == 0x4952 && pcm[1] == 0x4646) {
        start = 22;
    }
    double sumSq = 0.0;
    size_t count = 0;
    size_t step = samples > 512 ? samples / 256 : 1;
    for (size_t i = start; i < samples; i += step) {
        double v = static_cast<double>(pcm[i]) / 32768.0;
        sumSq += v * v;
        ++count;
    }
    if (count == 0) return 0.0f;
    float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(count)));
    float scaled = rms * 4.0f;
    return scaled > 1.0f ? 1.0f : scaled;
}

DisplayBitmap WebSocketClient::decodeDisplayBitmap(JsonObjectConst bitmap, uint32_t durationMs,
                                                    DisplayFrame* frames) {
    const uint16_t width = bitmap["width"] | uint16_t{0};
    const uint16_t height = bitmap["height"] | uint16_t{0};
    const JsonArrayConst inputFrames = bitmap["frames"].as<JsonArrayConst>();
    const size_t frameCount = inputFrames.size();
    if (!width || !height || !frameCount || frameCount > kMaxDisplayFrames) return {};

    const size_t frameBytes = ((static_cast<size_t>(width) + 7) / 8) * height;
    if (frameBytes > kMaxDisplayBytes / frameCount || !ensureRxBuf(frameBytes * frameCount)) return {};

    const size_t encodedBytes = ((frameBytes + 2) / 3) * 4;
    size_t index = 0;
    for (JsonObjectConst frame : inputFrames) {
        const JsonVariantConst hold = frame["duration_ms"];
        const uint32_t frameMs = frameCount == 1 && hold.isUnbound() ? durationMs : (hold | uint32_t{0});
        const JsonString data = frame["data"].as<JsonString>();
        if (!frameMs || data.size() != encodedBytes) return {};

        size_t decodedBytes = 0;
        uint8_t* pixels = rxRawBuf_ + index * frameBytes;
        if (mbedtls_base64_decode(pixels, frameBytes, &decodedBytes,
                                  reinterpret_cast<const unsigned char*>(data.c_str()), data.size()) != 0 ||
            decodedBytes != frameBytes) return {};
        frames[index++] = {pixels, frameBytes, frameMs};
    }
    return {width, height, frames, frameCount};
}

void WebSocketClient::handleDisplayMessage(JsonObjectConst message, bool legacy) {
    if (!internal_.displayRequest && !displayRequestCb_.load() && !(legacy && displayPresentationCb_.load())) return;
    DisplayRequest request{};
    request.durationMs = message["duration_ms"] | uint32_t{0};
    if (!request.durationMs) return;
    const JsonVariantConst priority = message["priority"];
    if (priority == "warning") {
        request.priority = DisplayPriority::Warning;
    } else if (!priority.isUnbound() && priority != "normal") {
        return;
    }

    const JsonObjectConst content = message["content"].as<JsonObjectConst>();
    const JsonObjectConst bitmap = legacy ? message : content["bitmap"].as<JsonObjectConst>();
    DisplayFrame frames[kMaxDisplayFrames];
    request.bitmap = decodeDisplayBitmap(bitmap, request.durationMs, frames);
    JsonObjectConst semantic;
    if (legacy) {
        if (!request.bitmap.frames) return;
    } else {
        semantic = content["semantic"].as<JsonObjectConst>();
        request.semantic.text = semantic["text"].as<const char*>();
        if (!request.bitmap.frames && !semantic["kind"].is<const char*>() && !request.semantic.text) return;
    }
    notify(internal_.displayRequest, displayRequestCb_, request, semantic);
    if (legacy) {
        if (auto cb = displayPresentationCb_.load()) {
            cb({request.bitmap.width, request.bitmap.height, frames,
                request.bitmap.frameCount, request.durationMs, request.priority});
        }
    }
}

void WebSocketClient::onEvent(WStype_t type, uint8_t* payload, size_t length) {
    switch (type) {
        case WStype_CONNECTED:
            if (stopRequested_.load() || connected_.load()) return;
            responseReader_.reset();
            generateSessionId();
            if ((networkAvailable_ && !networkAvailable_()) || !sendStart()) {
                ws_.disconnect();
                return;
            }
            if (mic_) mic_->clearQueue();
            ping_.lastSentMs = millis();
            {
                // Publish only if a stop didn't win while the start message was in flight.
                std::lock_guard<std::mutex> lock(txMutex_);
                if (stopRequested_.load()) return;
                connected_.store(true);
                retrying_ = false;
            }
            Serial.printf("[WS] connected session=%s\n", sessionId_);
            notify(internal_.connection, connectionCb_, true);
            break;

        case WStype_DISCONNECTED:
            handleDisconnect();
            break;

        case WStype_PONG: {
            if (!audioDebug_ || !payload || length != sizeof(PingPayload)) return;
            PingPayload echo;
            std::memcpy(&echo, payload, sizeof(echo));
            const uint32_t elapsed = uint32_t(millis()) - echo.sentMs;
            // Report interval changes and slow replies without logging every idle ping.
            if (echo.intervalMs != ping_.reportedIntervalMs || elapsed >= echo.intervalMs) {
                Serial.printf("[WS] pong interval_ms=%u rtt_ms=%u\n", unsigned(echo.intervalMs), unsigned(elapsed));
                ping_.reportedIntervalMs = echo.intervalMs;
            }
            break;
        }

        case WStype_TEXT: {
            if (!isConnected()) return;
            JsonDocument doc;
            DeserializationError err = deserializeJson(doc, payload, length);
            if (err) {
                Serial.printf("[WS] JSON parse error: %s\n", err.c_str());
                return;
            }

            const char* msgType = doc["type"] | "";
            if (audioDebug_ && (!strcmp(msgType, "accepted") || !strcmp(msgType, "error") ||
                                !strcmp(msgType, "start") || !strcmp(msgType, "final") ||
                                !strcmp(msgType, "info") || !strcmp(msgType, "canceled") ||
                                !strcmp(msgType, "cancelled"))) {
                Serial.printf("[AudioIn] server=%s\n", msgType);
            }
            // A server "stop" interrupts playback. Only acceptance ends the streaming tail.
            if (!strcmp(msgType, "accepted")) {
                if (upload_.phase == UploadPhase::SendingSilence) logAudioInput("end");
                upload_ = {};
            }
            auto chunk = readResponse(doc.as<JsonObjectConst>());
            if (!isConnected()) return;
            const JsonVariantConst display = doc["metadata"]["display"];
            if (!display.isUnbound()) {
                handleDisplayMessage(display.as<JsonObjectConst>(), false);
            } else if (strcmp(msgType, "display") == 0) {
                handleDisplayMessage(doc.as<JsonObjectConst>(), true);
            }
            if (!isConnected() || strcmp(msgType, "connected") == 0) return;
            if (strcmp(msgType, "accepted") == 0) {
                if (auto cb = acceptedCb_.load()) cb();
                return;
            }
            if (strcmp(msgType, "final") == 0) {
                const char* voiceText =
                    doc["metadata"]["voice_text"] | doc["voice_text"] |
                    static_cast<const char*>(nullptr);
                const char* responseText =
                    doc["metadata"]["text"] | doc["text"] |
                    static_cast<const char*>(nullptr);
                notify(internal_.finalText, finalTextCb_, responseText, voiceText);
                return;
            }
            if (strcmp(msgType, "stop") == 0) {
                notify(internal_.stop, stopCb_);
                return;
            }
            if (strcmp(msgType, "tool_call") == 0) {
                const char* toolName =
                    doc["metadata"]["tool_call"]["name"] | static_cast<const char*>(nullptr);
                if (toolName) notify(internal_.toolCall, toolCallCb_, toolName);
                return;
            }

            if (chunk && (internal_.responseChunk || responseChunkCb_.load())) {
                // Display and PCM reuse rxRawBuf_. Finish display callbacks first.
                decodeAudio(doc["audio_data"].as<const char*>(), *chunk);
                if (isConnected()) notify(internal_.responseChunk, responseChunkCb_, *chunk);
            }
            break;
        }

        default:
            break;
    }
}

}  // namespace yadokaribot
