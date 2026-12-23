#pragma once

#define YADOKARIBOT_VERSION "0.1.0"

#include "BodyAdapter.h"
#include "BleController.h"
#include "Config.h"
#include "ConfigStore.h"
#include "ControlCommand.h"
#include "ControlCommandParser.h"
#include "ControlTagRouter.h"
#include "DisplayAdapter.h"
#include "DisplayContentRouter.h"
#include "DisplayController.h"
#include "FaceController.h"
#include "Glass2DisplayAdapter.h"
#include "InputAdapter.h"
#include "InputManager.h"
#include "MicrophoneInput.h"
#include "MotionController.h"
#include "NameMap.h"
#include "NetworkStatus.h"
#include "PostureMonitor.h"
#include "ResponseChunk.h"
#include "SpeakerOutput.h"
#include "Unit8Servos4LegAdapter.h"
#include "WebSocketClient.h"

#include <atomic>
#include <mutex>
#include <optional>

namespace yadokaribot {

class YadokariBot {
public:
    YadokariBot() = default;
    ~YadokariBot();

    // Optional hardware/module registration (unregistered modules are safely no-op)
    void useBody(BodyAdapter* body) { body_ = body; }
    void useDisplay(DisplayAdapter* display) { display_ = display; }
    void usePostureMonitor(PostureMonitor* posture);
    void useSpeaker(SpeakerOutput* speaker) { speaker_ = speaker; }
    void useMicrophone(MicrophoneInput* mic) { mic_ = mic; }
    bool addInput(InputAdapter* input) { return inputs_.addAdapter(input); }

    // Register server-specific aliases before begin(). Other names use the bot's vocabulary.
    bool mapFace(const char* serverName, const char* botName) { return faceNames_.add(serverName, botName); }
    bool mapMotion(const char* serverName, const char* botName) { return motionNames_.add(serverName, botName); }

    // User registrations through the bot and the underlying module share one
    // listener per event. The last registration wins. nullptr removes it.
    void onPostureEvent(PostureCallback cb);
    // Rejected network settings (including a failed save) do not trigger this callback.
    void onControlCommand(ControlCallback cb) { userControlCb_ = cb; }
    // WebSocket callbacks run on the receiver task. Copy borrowed data before returning.
    void onConnectionChange(ConnectionCallback cb) { ws_.onConnectionChange(cb); }
    // Includes silent start and chunk messages.
    void onResponseChunk(ResponseChunkCallback cb) { ws_.onResponseChunk(cb); }
    void onFinalText(FinalTextCallback cb) { ws_.onFinalText(cb); }
    void onToolCall(ToolCallCallback cb) { ws_.onToolCall(cb); }
    // Register before begin(). Runs on the receiver task; copy any data needed later.
    bool onControlTag(const char* name, ControlTagHandler handler) {
        return controlTags_.onControlTag(name, handler);
    }
    // Register before begin(). The handler runs on the receiver task with an offscreen canvas.
    bool onDisplayContent(const char* kind, DisplayContentHandler handler) {
        return displayContent_.onDisplayContent(kind, handler);
    }

    // Initialize one bot from the application task. Keep registered modules alive until teardown.
    bool begin(const Config& config);
    void update();

    // Direct subsystem access
    MotionController& motion() { return motion_; }
    FaceController& face() { return face_; }
    DisplayController& display() { return displayController_; }
    InputManager& inputs() { return inputs_; }
    WebSocketClient& websocket() { return ws_; }
    const Config& config() const { return config_; }

    // Apply a normalized control command (usable from custom inputs or serial debug)
    void handleControlCommand(const ControlCommand& cmd);

    // Online AI conversation & audio API
    // True means queued. Rejects disconnected, busy, null or over-255-byte requests.
    bool invokeText(const char* text);
    void setMicMuted(bool muted);
    void toggleMicMuted() { setMicMuted(!isMicMuted()); }
    // Matches BLE input status. PTT counts as enabled even with streaming muted.
    bool isMicMuted() const { return !isMicReady() || mic_->mode() == MicrophoneMode::Muted; }
    bool isWifiConnected() const;
    bool isServerConnected() const { return ws_.isConnected(); }
    // Includes silent gaps between chunks and the tail of speech playback.
    bool isResponding() const;
    // Latest link and save results, sampled on the application task by update().
    const NetworkStatus& networkStatus() const { return networkStatus_; }

    bool isBodyReady() const { return body_ && body_->isReady(); }
    bool isDisplayReady() const { return display_ && display_->isReady(); }
    bool isPostureReady() const { return posture_ && posture_->isEnabled(); }
    bool isSpeakerReady() const { return speaker_ && speaker_->isReady(); }
    bool isMicReady() const { return mic_ && mic_->isReady(); }

private:
    static void postureTrampoline(PostureEvent event);
    static void wsConnectionTrampoline(bool connected);
    static void wsResponseChunkTrampoline(const ResponseChunk& chunk);
    static void wsResponseEndTrampoline(ResponseEnd end);
    static void wsDisplayTrampoline(const DisplayRequest& request, JsonObjectConst semantic);
    static void wsFinalTextTrampoline(const char* responseText, const char* voiceText);
    static void wsToolCallTrampoline(const char* toolName);

    void handlePostureEvent(PostureEvent event);
    void handleWsConnection(bool connected);
    void handleWsResponseChunk(const ResponseChunk& chunk);
    void handleWsResponseEnd(ResponseEnd end);
    void interruptSpeech();
    void interruptResponse();
    void handleSpeech(const ResponseChunk& chunk);
    void handleMotion(const ResponseChunk& chunk);
    void handleFace(const ResponseChunk& chunk);
    void handleCustomTags(const ResponseChunk& chunk);
    void handleWsFinalText(const char* responseText, const char* voiceText);
    void handleWsToolCall(const char* toolName);
    void updateConversation();
    void updateNetwork();
    void updateNetworkStatus();
    void updateAudioDuplex(uint32_t nowMs);
    void startPushToTalk();
    void finishPushToTalk(bool submit);

    static std::atomic<YadokariBot*> activeInstance_;

    Config config_{};
    BodyAdapter* body_ = nullptr;
    DisplayAdapter* display_ = nullptr;
    PostureMonitor* posture_ = nullptr;
    SpeakerOutput* speaker_ = nullptr;
    MicrophoneInput* mic_ = nullptr;

    MotionController motion_;
    FaceController face_;
    NameMap<Expression> faceNames_{FaceController::resolveExpression};
    NameMap<ConversationMotion> motionNames_{MotionController::resolveMotion};
    DisplayController displayController_;
    DisplayContentRouter displayContent_;
    ControlTagRouter controlTags_;
    InputManager inputs_;
    WebSocketClient ws_;

    std::optional<PostureCallback> pendingPostureCb_;  // Registered before usePostureMonitor().
    std::atomic<ControlCallback> userControlCb_{nullptr};

    bool autonomousEnabled_ = true;
    std::atomic<bool> pendingSpeakerWake_{false};
    uint32_t lastSpeakerBusyMs_ = 0;
    struct PushToTalk {
        WebSocketClient::RecordingTicket ticket;
        uint32_t startedMs;
    };
    std::optional<PushToTalk> ptt_;
    // Pending setup only. WiFi and WebSocketClient own their live connection state.
    enum class NetworkSetup { None, SwitchWifi, Wifi, Server };
    NetworkSetup networkSetup_ = NetworkSetup::None;
    NetworkStatus networkStatus_;
    uint32_t retryAtMs_ = 0;

    // The receiver and update() share one response. Only update() writes motion requests.
    mutable std::mutex conversationMutex_;
    enum class ResponsePhase { Idle, Receiving, Draining };
    struct {
        ResponsePhase phase = ResponsePhase::Idle;
        uint32_t lastChunkMs = 0;
        bool hasSpeech = false;
        bool speechTruncated = false;  // Never splice later audio onto a missing packet.
        bool motionSelected = false;  // First resolved motion, even if execution is busy.
        bool suppressGestures = false;
        float chunkAmplitude = 0;
    } response_;
    ConversationMotion pendingMotion_{};
    bool cancelConversation_ = false;
    bool endSpeechGesturePending_ = false;
};

}  // namespace yadokaribot
