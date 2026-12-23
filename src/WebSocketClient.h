#pragma once

#include "DisplayPresentation.h"
#include "MicrophoneInput.h"
#include "ResponseStreamReader.h"

#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mutex>
#include <optional>

namespace yadokaribot {

using ConnectionCallback = void (*)(bool connected);
using FinalTextCallback = void (*)(const char* responseText, const char* voiceText);
using ToolCallCallback = void (*)(const char* toolName);
// Frames, text and the full semantic object are borrowed for the duration of the callback.
using DisplayPresentationCallback = void (*)(const DisplayPresentation& presentation);
using DisplayRequestCallback = void (*)(const DisplayRequest& request, JsonObjectConst semantic);
using SimpleCallback = void (*)();

class WebSocketClient {
public:
    WebSocketClient() = default;
    ~WebSocketClient();

    // One application callback per event. It runs on the receiver task after
    // internal handling. nullptr removes it. Copy borrowed data before returning.
    void onConnectionChange(ConnectionCallback cb) { connectionCb_ = cb; }
    // Includes silent start and chunk messages. Data is valid only during the callback.
    void onResponseChunk(ResponseChunkCallback cb) { responseChunkCb_ = cb; }
    // One notification per open response, before onFinalText or onStop.
    void onResponseEnd(ResponseEndCallback cb) { responseEndCb_ = cb; }
    void onFinalText(FinalTextCallback cb) { finalTextCb_ = cb; }
    void onToolCall(ToolCallCallback cb) { toolCallCb_ = cb; }
    void onDisplayPresentation(DisplayPresentationCallback cb) { displayPresentationCb_ = cb; }
    void onDisplayRequest(DisplayRequestCallback cb) { displayRequestCb_ = cb; }
    void onAccepted(SimpleCallback cb) { acceptedCb_ = cb; }
    void onStop(SimpleCallback cb) { stopCb_ = cb; }

    void setAudioSource(MicrophoneInput* mic) { mic_ = mic; }
    // Optional link check, registered before begin(). The transport can also run standalone.
    void setNetworkCheck(bool (*available)()) { networkAvailable_ = available; }

    // Only one client may own the transport. Success means the task was started.
    bool begin(const char* host,
               uint16_t port,
               const char* path,
               const char* userId,
               bool useSsl = true,
               uint32_t reconnectIntervalMs = 5000);
    void requestStop();  // Nonblocking, including during a blocking TCP connect.
    void end();          // Waits for the worker, except when called from its own callbacks.
    void disconnect() { end(); }
    // No-op when dedicated FreeRTOS task is running
    void loop() {}

    // Accept up to 255 bytes into the slot shared with PTT. Success only means queued.
    bool sendInvoke(const char* text);
    // A successful send interrupts local playback without waiting for an echo.
    void sendStop();

    // The worker retains ownership while connecting, retrying and stopping.
    bool isRunning() const { return owner_.load() == this; }
    bool isConnected() const { return connected_.load() && !stopRequested_.load(); }
    const char* sessionId() const { return sessionId_; }

private:
    friend class YadokariBot;
    // Fixed before the receiver starts. Public on... registrations only change
    // the application's listener, including when called through the bot.
    struct InternalCallbacks {
        ConnectionCallback connection = nullptr;
        ResponseChunkCallback responseChunk = nullptr;
        ResponseEndCallback responseEnd = nullptr;
        FinalTextCallback finalText = nullptr;
        ToolCallCallback toolCall = nullptr;
        DisplayRequestCallback displayRequest = nullptr;
        SimpleCallback stop = nullptr;
    } internal_;

    static void wsTaskTrampoline(void* param);
    void wsTaskLoop();
    void onEvent(WStype_t type, uint8_t* payload, size_t length);
    void handleDisconnect();
    std::optional<ResponseChunk> readResponse(JsonObjectConst message);
    void decodeAudio(const char* base64, ResponseChunk& chunk);
    void handleDisplayMessage(JsonObjectConst message, bool legacy);
    DisplayBitmap decodeDisplayBitmap(JsonObjectConst bitmap, uint32_t durationMs, DisplayFrame* frames);
    void generateSessionId();
    bool sendStart();
    void sendInvokeImmediate(const char* text);
    struct RecordingTicket { uint32_t id; };
    std::optional<RecordingTicket> reserveRecording();
    bool isRecordingReserved(RecordingTicket ticket);
    bool ownsReservationLocked(RecordingTicket ticket) const;
    void cancelRecording(RecordingTicket ticket);
    bool queueRecording(RecordingTicket ticket, MicrophoneInput::Recording&& audio);
    bool sendRecording(MicrophoneInput::Recording& audio);
    void sendStopImmediate();
    void pumpPendingCommands();
    void pumpPing();
    void pumpAudioUpload();
    bool sendAudioData(size_t sampleCount, bool silence);
    void logAudioInput(const char* event);
    bool ensureRxBuf(size_t bytes);
    float computeAmplitude(const int16_t* pcm, size_t samples) const;

    static std::atomic<WebSocketClient*> owner_;

    WebSocketsClient ws_;
    std::atomic<TaskHandle_t> taskHandle_{nullptr};
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> connected_{false};
    std::atomic<bool> retrying_{false};
    bool (*networkAvailable_)() = nullptr;
    char host_[128] = "";
    uint16_t port_ = 443;
    char path_[128] = "/ws";
    bool useSsl_ = true;
    uint32_t reconnectIntervalMs_ = 5000;
    char sessionId_[40] = "";
    char userId_[64] = "";

    // One invoke slot. Disconnect clears it but never reuses the previous ticket.
    enum class InvokeState { Empty, RecordingReserved, TextReady, RecordingReady };
    std::mutex txMutex_;
    InvokeState invokeState_ = InvokeState::Empty;
    uint32_t recordingId_ = 0;
    char pendingInvokeText_[256] = "";
    MicrophoneInput::Recording pendingRecording_;
    bool hasPendingStop_ = false;

    uint8_t* rxRawBuf_ = nullptr;
    size_t rxRawCapacity_ = 0;
    ResponseStreamReader responseReader_;

    // WS worker only. Incoming chunks extend the fast period without deferring a ping.
    struct PingState {
        uint32_t lastSentMs = 0;
        std::optional<uint32_t> responseActivityMs;
        uint32_t reportedIntervalMs = 0;
    } ping_;

    MicrophoneInput* mic_ = nullptr;
    // Owned by the WS worker. Never carry audio or a pending end of turn
    // across connections. No samples are collected for the silence frames.
    enum class UploadPhase { Idle, Streaming, SendingSilence };
    struct AudioUpload {
        UploadPhase phase = UploadPhase::Idle;
        uint32_t lastLog = 0, mutedAt = 0, lastSilence = 0;
        uint32_t sent = 0, failed = 0, zeros = 0;
        int peak = 0;
        uint64_t energy = 0, samples = 0;
    } upload_;
    bool audioDebug_ = false;
    int16_t* txPcmBuf_ = nullptr;
    size_t txPcmCapacity_ = 0;
    char* txB64Buf_ = nullptr;
    size_t txB64Capacity_ = 0;

    std::atomic<ConnectionCallback> connectionCb_{nullptr};
    std::atomic<ResponseChunkCallback> responseChunkCb_{nullptr};
    std::atomic<ResponseEndCallback> responseEndCb_{nullptr};
    std::atomic<FinalTextCallback> finalTextCb_{nullptr};
    std::atomic<ToolCallCallback> toolCallCb_{nullptr};
    std::atomic<DisplayPresentationCallback> displayPresentationCb_{nullptr};
    std::atomic<DisplayRequestCallback> displayRequestCb_{nullptr};
    std::atomic<SimpleCallback> acceptedCb_{nullptr};
    std::atomic<SimpleCallback> stopCb_{nullptr};
};

}  // namespace yadokaribot
