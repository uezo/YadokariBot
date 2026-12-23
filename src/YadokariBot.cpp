#include "YadokariBot.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_idf_version.h>
#include <cstring>
#include <utility>

namespace yadokaribot {

std::atomic<YadokariBot*> YadokariBot::activeInstance_{nullptr};

YadokariBot::~YadokariBot() {
    // Receiver callbacks use the conversation mutex and the registered modules.
    ws_.end();
    finishPushToTalk(false);
    if (activeInstance_.load() == this && posture_) posture_->setInternalEventHandler(nullptr);
    YadokariBot* self = this;
    activeInstance_.compare_exchange_strong(self, nullptr);
}

void YadokariBot::usePostureMonitor(PostureMonitor* posture) {
    posture_ = posture;
    if (posture_ && pendingPostureCb_) {
        posture_->onEvent(*pendingPostureCb_);
        pendingPostureCb_.reset();
    }
}

void YadokariBot::onPostureEvent(PostureCallback cb) {
    if (posture_) posture_->onEvent(cb);
    else pendingPostureCb_ = cb;
}

void YadokariBot::postureTrampoline(PostureEvent event) {
    if (auto* bot = activeInstance_.load()) bot->handlePostureEvent(event);
}

void YadokariBot::wsConnectionTrampoline(bool connected) {
    if (auto* bot = activeInstance_.load()) bot->handleWsConnection(connected);
}

void YadokariBot::wsResponseChunkTrampoline(const ResponseChunk& chunk) {
    if (auto* bot = activeInstance_.load()) bot->handleWsResponseChunk(chunk);
}

void YadokariBot::wsResponseEndTrampoline(ResponseEnd end) {
    if (auto* bot = activeInstance_.load()) bot->handleWsResponseEnd(end);
}

void YadokariBot::wsDisplayTrampoline(const DisplayRequest& request, JsonObjectConst semantic) {
    if (auto* bot = activeInstance_.load()) {
        bot->displayContent_.show(bot->displayController_, request, semantic);
    }
}

void YadokariBot::wsFinalTextTrampoline(const char* responseText, const char* voiceText) {
    if (auto* bot = activeInstance_.load()) bot->handleWsFinalText(responseText, voiceText);
}

void YadokariBot::wsToolCallTrampoline(const char* toolName) {
    if (auto* bot = activeInstance_.load()) bot->handleWsToolCall(toolName);
}

bool YadokariBot::begin(const Config& config) {
    if (!BodyAdapter::validAngleLimits(config.servoMinDeg, config.servoMaxDeg, config.servoNeutralDeg)) {
        if (config.debugLog) Serial.println("[YadokariBot] Invalid servo limits or neutral angle");
        return false;
    }
    YadokariBot* idle = nullptr;
    if (ws_.isRunning() || !activeInstance_.compare_exchange_strong(idle, this)) return false;

    config_ = config;
    autonomousEnabled_ = config_.autonomousEnabled;

    // Shared Grove I2C bus initialization
    Wire.begin(config_.i2cSdaPin, config_.i2cSclPin, config_.i2cFreqHz);

    motion_.configure(config_.manualTimeoutMs, config_.motionUpdateIntervalMs, config_.servoNeutralDeg,
                      config_.conversationMoveTimeoutMs);
    motion_.setMinCycleMs(config_.minWalkCycleMs, config_.minTurnCycleMs);
    if (body_) {
        body_->setAngleLimits(config_.servoMinDeg, config_.servoMaxDeg);
        bool ok = body_->begin();
        motion_.attachBody(body_);
        if (config_.debugLog) {
            Serial.printf("[YadokariBot] Body(%s): %s\n", body_->name(), ok ? "READY" : "NOT FOUND");
        }
    }

    if (display_) {
        bool ok = display_->begin();
        face_.attachDisplay(display_);
        displayController_.attachDisplay(display_);
        if (config_.debugLog) {
            Serial.printf("[YadokariBot] Display: %s\n", ok ? "READY" : "NOT FOUND");
        }
    }

    if (posture_) {
        posture_->configure(config_.postureFlippedZThreshold,
                            config_.postureUprightZThreshold,
                            config_.postureFlipHoldMs,
                            config_.postureShakeThresholdG);
        posture_->setInternalEventHandler(postureTrampoline);
        bool ok = posture_->begin();
        if (config_.debugLog) {
            Serial.printf("[YadokariBot] PostureMonitor(IMU): %s\n", ok ? "READY" : "UNAVAILABLE");
        }
    }

    if (speaker_) {
        bool ok = speaker_->begin(config_.speakerVolume);
        if (config_.debugLog) {
            Serial.printf("[YadokariBot] Speaker: %s\n", ok ? "READY" : "UNAVAILABLE");
        }
    }

    ws_.setAudioSource(nullptr);
    ws_.audioDebug_ = config_.debugLog;
    if (mic_) {
        mic_->configure(config_.micSampleRate, config_.micMagnification, config_.micFrameSamples);
        bool ok = mic_->begin(config_.micDefaultMuted);
        if (ok) ws_.setAudioSource(mic_);
        if (config_.debugLog) {
            Serial.printf("[YadokariBot] Microphone: %s (muted=%s)\n",
                          ok ? "READY" : "UNAVAILABLE",
                          isMicMuted() ? "YES" : "NO");
        }
    }

    if (!inputs_.beginAll() && config_.debugLog) {
        Serial.println("[YadokariBot] One or more inputs failed to initialize and were disabled.");
    }

    // Wi-Fi and the server can also be configured over BLE after boot.
    auto& internal = ws_.internal_;
    internal.connection = wsConnectionTrampoline;
    internal.responseChunk = wsResponseChunkTrampoline;
    internal.responseEnd = wsResponseEndTrampoline;
    // A stop can arrive after final while the device still has buffered audio.
    internal.stop = [] { wsResponseEndTrampoline(ResponseEnd::Interrupted); };
    internal.displayRequest = isDisplayReady() ? wsDisplayTrampoline : nullptr;
    internal.finalText = wsFinalTextTrampoline;
    internal.toolCall = wsToolCallTrampoline;

    ws_.setNetworkCheck([] { return WiFi.status() == WL_CONNECTED; });
    if (config_.wifiSsid[0]) networkSetup_ = NetworkSetup::Wifi;

    if (autonomousEnabled_) {
        motion_.wiggle(0.35f, MotionPriority::Autonomous);
    } else {
        motion_.standNeutral(MotionPriority::Autonomous);
    }
    face_.setExpression(Expression::Neutral);

    return true;
}

bool YadokariBot::isWifiConnected() const {
    return config_.wifiSsid[0] && networkSetup_ != NetworkSetup::SwitchWifi &&
           networkSetup_ != NetworkSetup::Wifi && WiFi.status() == WL_CONNECTED;
}

bool YadokariBot::invokeText(const char* text) {
    return ws_.sendInvoke(text);
}

void YadokariBot::setMicMuted(bool muted) {
    finishPushToTalk(false);
    if (!isMicReady()) {
        if (config_.debugLog) Serial.println("[YadokariBot] Microphone: UNAVAILABLE");
        return;
    }
    mic_->setMuted(muted);
    if (config_.debugLog) {
        Serial.printf("[YadokariBot] Mic %s\n", muted ? "MUTED (OFF)" : "UNMUTED (ON)");
    }
    if (muted && speaker_) speaker_->resumeHardware();
}

void YadokariBot::startPushToTalk() {
    if (ptt_ || !isMicReady() || mic_->mode() != MicrophoneMode::Muted) return;

    // Reserve before disturbing playback. Keep incoming PCM out of the I2S handoff.
    std::lock_guard<std::mutex> lock(conversationMutex_);
    const auto ticket = ws_.reserveRecording();
    if (!ticket) {
        if (config_.debugLog) Serial.println(ws_.isConnected() ? "[PTT] busy" : "[PTT] offline");
        return;
    }
    interruptSpeech();
    if (isSpeakerReady()) speaker_->suspendHardware();
    if (!mic_->startPushToTalk()) {
        ws_.cancelRecording(*ticket);
        if (isSpeakerReady()) speaker_->resumeHardware();
        if (config_.debugLog) Serial.println("[PTT] capture unavailable");
        return;
    }
    ptt_ = PushToTalk{*ticket, static_cast<uint32_t>(millis())};
    if (config_.debugLog) Serial.println("[PTT] recording");
}

void YadokariBot::finishPushToTalk(bool submit) {
    if (!ptt_) return;
    const auto session = *ptt_;
    ptt_.reset();
    auto audio = isMicReady() ? mic_->finishPushToTalk() : MicrophoneInput::Recording{};
    if (isSpeakerReady()) speaker_->resumeHardware();
    const size_t count = audio.samples;
    const bool tooShort = !count || count * 5ULL < mic_->sampleRate();  // 200 ms of complete PCM
    const bool queued = submit && !tooShort && ws_.queueRecording(session.ticket, std::move(audio));
    if (!queued) ws_.cancelRecording(session.ticket);
    if (config_.debugLog) {
        const char* result = !submit ? "canceled" : tooShort ? "too short" : queued ? "queued" : "rejected";
        Serial.printf("[PTT] %s samples=%u elapsed_ms=%u\n", result, unsigned(count),
                      unsigned(millis() - session.startedMs));
    }
}

void YadokariBot::handleWsConnection(bool connected) {
    if (config_.debugLog) {
        Serial.printf("[YadokariBot] Server %s\n", connected ? "CONNECTED" : "DISCONNECTED");
    }
    if (connected) {
        face_.setExpression(Expression::Happy, ExpressionSource::Connection, 1200);
    } else {
        std::lock_guard<std::mutex> lock(conversationMutex_);
        interruptResponse();
        face_.clearExpression(ExpressionSource::Connection);
        pendingMotion_ = {};
        cancelConversation_ = true;
    }
}

void YadokariBot::handleWsResponseChunk(const ResponseChunk& chunk) {
    if (!chunk.staleResponse) {
        {
            std::lock_guard<std::mutex> lock(conversationMutex_);
            // A replacement preserves any pending explicit move or stop.
            if (chunk.startsResponse) interruptResponse();
            response_.phase = ResponsePhase::Receiving;
            response_.lastChunkMs = millis();
            handleMotion(chunk);
            handleSpeech(chunk);
            handleFace(chunk);
        }
        handleCustomTags(chunk);
    }
}

void YadokariBot::handleWsResponseEnd(ResponseEnd end) {
    std::lock_guard<std::mutex> lock(conversationMutex_);
    if (end == ResponseEnd::Interrupted) {
        interruptResponse();
        return;
    }
    // A final arriving after the watchdog still closes an ID-less response.
    response_.speechTruncated = false;
    if (response_.phase != ResponsePhase::Receiving) return;
    response_.phase = ResponsePhase::Draining;
    if (response_.hasSpeech && isSpeakerReady()) speaker_->finishPcm();
}

// Called under conversationMutex_. PTT cuts speech without reopening motion selection.
void YadokariBot::interruptSpeech() {
    pendingSpeakerWake_ = false;
    if (response_.phase == ResponsePhase::Idle) return;
    if (response_.hasSpeech && isSpeakerReady() && speaker_->hasPendingPcm()) {
        speaker_->stopPcm();
    }
    response_.hasSpeech = false;
    response_.chunkAmplitude = 0.0f;
    response_.speechTruncated = response_.phase == ResponsePhase::Receiving;
    endSpeechGesturePending_ = true;
    face_.clearExpression(ExpressionSource::Conversation);
}

void YadokariBot::interruptResponse() {
    interruptSpeech();
    response_ = {};
}

void YadokariBot::handleSpeech(const ResponseChunk& chunk) {
    if (mic_ && mic_->isPushToTalkActive()) {
        response_.speechTruncated = true;
        return;
    }
    if (!chunk.pcmData || !chunk.pcmSamples || response_.speechTruncated) return;
    if (isSpeakerReady()) {
        if (!speaker_->enqueuePcm(chunk.pcmData, chunk.pcmSamples, chunk.sampleRate)) {
            response_.speechTruncated = true;
            if (config_.debugLog) {
                Serial.println("[YadokariBot] PCM queue rejected a packet. Skipping remaining response audio.");
            }
            return;
        }
        pendingSpeakerWake_ = true;
    }
    response_.hasSpeech = true;
    response_.chunkAmplitude = chunk.amplitude;
    // Keep the voice and face active while waiting for the answer's motion.
    if (!response_.motionSelected) {
        if (chunk.isAcknowledgement && !response_.suppressGestures) endSpeechGesturePending_ = true;
        response_.suppressGestures = chunk.isAcknowledgement;
    }
}

void YadokariBot::handleMotion(const ResponseChunk& chunk) {
    ConversationMotion motion;
    if (!response_.motionSelected && motionNames_.resolve(chunk.motion.name, motion) &&
        (chunk.motion.validDuration || motion.action == MotionAction::Neutral)) {
        motion.durationMs = chunk.motion.durationMs;
        pendingMotion_ = motion;
        response_.motionSelected = true;
        // Even a short or busy drive must not turn into a wave later in this response.
        response_.suppressGestures = motion.action == MotionAction::Neutral || motion.action == MotionAction::Move;
        if (response_.suppressGestures) endSpeechGesturePending_ = true;
    }
}

void YadokariBot::handleFace(const ResponseChunk& chunk) {
    Expression expression;
    if (faceNames_.resolve(chunk.faceName, expression)) {
        face_.setExpression(expression, ExpressionSource::Conversation);
    }
}

void YadokariBot::handleCustomTags(const ResponseChunk& chunk) {
    controlTags_.dispatch(chunk.controlTags);
}

void YadokariBot::handleWsFinalText(const char* responseText, const char* /*voiceText*/) {
    if (config_.debugLog) {
        Serial.printf("[YadokariBot] Final: %s\n", responseText ? responseText : "");
    }
}

void YadokariBot::handleWsToolCall(const char* toolName) {
    if (config_.debugLog) {
        Serial.printf("[YadokariBot] ToolCall: %s\n", toolName ? toolName : "");
    }
}

bool YadokariBot::isResponding() const {
    std::lock_guard<std::mutex> lock(conversationMutex_);
    return response_.phase != ResponsePhase::Idle;
}

void YadokariBot::updateConversation() {
    std::lock_guard<std::mutex> lock(conversationMutex_);
    if (cancelConversation_) {
        motion_.clearPriority(MotionPriority::Conversation);
        cancelConversation_ = false;
    }
    if (endSpeechGesturePending_) {
        motion_.endSpeechGesture();
        face_.setAudioAmplitude(0.0f);
        endSpeechGesturePending_ = false;
    }
    if (pendingMotion_.name) {
        const bool accepted = motion_.startConversationMotion(pendingMotion_);
        if (config_.debugLog) {
            Serial.printf("[YadokariBot] Motion: %s (%s)\n", pendingMotion_.name, accepted ? "accepted" : "busy");
        }
        pendingMotion_ = {};
    }
    if (response_.phase == ResponsePhase::Idle) return;

    // A quiet interval between utterances is normal. Only fall back to the
    // watchdog when the server has stopped sending chunks without a final.
    constexpr uint32_t kMissingFinalTimeoutMs = 10000;
    const uint32_t nowMs = millis();
    const bool timedOut = response_.phase == ResponsePhase::Receiving &&
                          nowMs - response_.lastChunkMs >= kMissingFinalTimeoutMs;
    const bool hasSpeaker = isSpeakerReady();
    const bool pending = response_.hasSpeech && hasSpeaker && speaker_->hasPendingPcm();
    if ((response_.phase == ResponsePhase::Draining || timedOut) && !pending) {
        if (timedOut && config_.debugLog) Serial.println("[YadokariBot] Response timed out waiting for final");
        // A slow server may resume this transaction after the watchdog.
        // Preserve the first motion and its gesture policy until the next start.
        response_.phase = ResponsePhase::Idle;
        response_.hasSpeech = false;
        motion_.endSpeechGesture();
        face_.setAudioAmplitude(0.0f);
        face_.clearExpression(ExpressionSource::Conversation);
        return;
    }
    if (!response_.hasSpeech) return;

    // Keep the gesture across gaps, without reusing the previous audio level.
    const float intensity = hasSpeaker ? (pending ? speaker_->currentAmplitude() : 0.0f)
                                       : response_.chunkAmplitude;
    response_.chunkAmplitude = 0.0f;
    if (!response_.suppressGestures) motion_.talk(intensity, MotionPriority::Conversation);
    face_.setAudioAmplitude(intensity);
}

void YadokariBot::updateNetwork() {
    if (networkSetup_ == NetworkSetup::None || ws_.isRunning()) return;
    const bool restartStation = networkSetup_ == NetworkSetup::SwitchWifi ||
                                (networkSetup_ == NetworkSetup::Wifi && retryAtMs_ != 0);
    if (networkSetup_ == NetworkSetup::SwitchWifi) {
        // Dropping an old AP is asynchronous. Wait for the station to leave
        // before joining the new one so its IP cannot start a stale socket.
        if (WiFi.status() == WL_CONNECTED) {
            if (!retryAtMs_ || static_cast<int32_t>(millis() - retryAtMs_) >= 0) {
                WiFi.setAutoReconnect(false);
                WiFi.disconnect();
                retryAtMs_ = millis() + 5000;
            }
            return;
        }
        networkSetup_ = NetworkSetup::Wifi;
        retryAtMs_ = 0;
    }
    if (retryAtMs_ && static_cast<int32_t>(millis() - retryAtMs_) < 0) return;
    retryAtMs_ = 0;

    // Only startup and explicit configuration changes reach this point. Normal
    // link loss is retried by WiFi and the existing WebSocketsClient loop.
    if (networkSetup_ == NetworkSetup::Wifi) {
        // The station may still be joining an AP even after reporting failure.
        // Stop it before reconfiguring so the old join cannot reject the new
        // credentials or leave a stale failure status for begin().
        if (restartStation) WiFi.setAutoReconnect(false);
        if ((restartStation && !WiFi.enableSTA(false)) || !WiFi.mode(WIFI_STA)) {
            retryAtMs_ = millis() + 5000;
            return;
        }
        // Keep audio packets moving between beacons, including during BLE control.
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
        constexpr bool canDisableSleep = true;
#else
        // Older SDKs can abort on WIFI_PS_NONE while Bluetooth is active.
        const bool canDisableSleep = !config_.bleEnabled && !btStarted();
#endif
        if (canDisableSleep && !WiFi.setSleep(false) && config_.debugLog) {
            Serial.println("[YadokariBot] Could not disable Wi-Fi modem sleep");
        }
        WiFi.setAutoReconnect(true);
        if (WiFi.begin(config_.wifiSsid, config_.wifiPass) == WL_CONNECT_FAILED) {
            retryAtMs_ = millis() + 5000;
            return;
        }
        if (config_.debugLog) Serial.println("[YadokariBot] Connecting Wi-Fi");
        networkSetup_ = NetworkSetup::Server;
        return;
    }

    if (!config_.wsHost[0] || !config_.wifiSsid[0]) {
        networkSetup_ = NetworkSetup::None;
        return;
    }
    if (!isWifiConnected()) return;
    if (ws_.begin(config_.wsHost, config_.wsPort, config_.wsPath, config_.userId, config_.wsUseSsl)) {
        networkSetup_ = NetworkSetup::None;
    } else {
        retryAtMs_ = millis() + 5000;
    }
}

void YadokariBot::updateNetworkStatus() {
    using Wifi = NetworkStatus::Wifi;
    using WebSocket = NetworkStatus::WebSocket;
    auto& wifi = networkStatus_.wifi;
    if (!config_.wifiSsid[0]) wifi = Wifi::Unconfigured;
    else if (networkSetup_ == NetworkSetup::SwitchWifi) wifi = Wifi::Connecting;
    else if (networkSetup_ == NetworkSetup::Wifi) wifi = retryAtMs_ ? Wifi::Failed : Wifi::Connecting;
    else {
        switch (WiFi.status()) {
            case WL_CONNECTED: wifi = Wifi::Connected; break;
            case WL_NO_SSID_AVAIL: wifi = Wifi::NoSsid; break;
            case WL_CONNECT_FAILED: wifi = Wifi::Failed; break;
            case WL_CONNECTION_LOST: wifi = Wifi::Disconnected; break;
            case WL_DISCONNECTED:
                // ESP32 also reports this while scanning for the first time.
                wifi = (wifi == Wifi::Connected || wifi == Wifi::Disconnected)
                           ? Wifi::Disconnected : Wifi::Connecting;
                break;
            default: wifi = Wifi::Connecting; break;
        }
    }

    auto& ws = networkStatus_.ws;
    if (!config_.wsHost[0]) ws = WebSocket::Unconfigured;
    else if (wifi != Wifi::Connected) ws = WebSocket::WaitingForWifi;
    else if (networkSetup_ == NetworkSetup::Server) ws = retryAtMs_ ? WebSocket::Disconnected : WebSocket::Connecting;
    else if (ws_.isConnected()) ws = WebSocket::Connected;
    else if (!ws_.isRunning() || ws_.retrying_) ws = WebSocket::Disconnected;
    else ws = WebSocket::Connecting;
}

void YadokariBot::handlePostureEvent(PostureEvent event) {
    if (config_.debugLog) {
        Serial.printf("[YadokariBot] PostureEvent: %u\n", static_cast<unsigned>(event));
    }

    switch (event) {
        case PostureEvent::Flipped:
            motion_.struggle(1.0f, MotionPriority::Reflex);
            face_.setExpression(Expression::Struggling, ExpressionSource::Posture);
            break;
        case PostureEvent::Upright:
        case PostureEvent::Landed:
            motion_.clearPriority(MotionPriority::Reflex);
            face_.clearExpression(ExpressionSource::Posture);
            break;
        case PostureEvent::Shaken:
            break;  // Notify the application without interrupting the current expression.
        case PostureEvent::PickedUp:
            motion_.wiggle(0.8f, MotionPriority::Reflex);
            face_.setExpression(Expression::Surprised, ExpressionSource::Posture);
            break;
    }
}

void YadokariBot::handleControlCommand(const ControlCommand& cmd) {
    // A reflex discards manual motion. Its associated face must be skipped too.
    auto showManualFace = [this](Expression expression) {
        if (motion_.hasManualRequest()) face_.setExpression(expression, ExpressionSource::ManualPose);
    };
    switch (cmd.action) {
        case ControlAction::Move:
            motion_.move(cmd.vx, cmd.omega, MotionPriority::ManualControl);
            showManualFace(Expression::Walking);
            break;
        case ControlAction::StandNeutral:
            motion_.standNeutral(MotionPriority::ManualControl);
            showManualFace(Expression::Neutral);
            break;
        case ControlAction::Crouch:
            motion_.crouch(cmd.intensity, MotionPriority::ManualControl);
            showManualFace(Expression::Sleepy);
            break;
        case ControlAction::Dance:
            motion_.dance(cmd.intensity, MotionPriority::ManualControl);
            showManualFace(Expression::Happy);
            break;
        case ControlAction::Wiggle:
            motion_.wiggle(cmd.intensity, MotionPriority::ManualControl);
            showManualFace(Expression::Happy);
            break;
        case ControlAction::SetPose:
            if (motion_.pose(cmd.arg1, MotionPriority::ManualControl)) {
                face_.clearExpression(ExpressionSource::ManualPose);
            }
            break;
        case ControlAction::ToggleAutonomous:
            autonomousEnabled_ = !autonomousEnabled_;
            if (autonomousEnabled_) {
                motion_.wiggle(0.35f, MotionPriority::Autonomous);
            } else {
                motion_.standNeutral(MotionPriority::Autonomous);
            }
            break;
        case ControlAction::UnmuteMic:
            setMicMuted(false);
            break;
        case ControlAction::MuteMic:
            setMicMuted(true);
            break;
        case ControlAction::ToggleMicMute:
            toggleMicMuted();
            break;
        case ControlAction::StartPushToTalk:
            startPushToTalk();
            break;
        case ControlAction::EndPushToTalk:
            finishPushToTalk(true);
            break;
        case ControlAction::CancelPushToTalk:
            finishPushToTalk(false);
            break;
        case ControlAction::SetVolume:
            if (isSpeakerReady()) speaker_->setVolume(cmd.speakerVolume);
            break;
        case ControlAction::SetFace: {
            Expression expression;
            if (FaceController::resolveExpression(cmd.arg1, expression)) {
                face_.setExpression(expression, 4000);
            }
            break;
        }
        case ControlAction::SetWifiConfig: {
            const bool saved = ConfigStore::saveWifi(cmd.arg1, cmd.arg2);
            networkStatus_.wifiSave.record(saved);
            if (!saved) {
                if (config_.debugLog) Serial.println("[YadokariBot] Wi-Fi settings not saved");
                return;
            }
            if (strcmp(config_.wifiSsid, cmd.arg1) || strcmp(config_.wifiPass, cmd.arg2) || !isWifiConnected()) {
                ws_.requestStop();
                strlcpy(config_.wifiSsid, cmd.arg1, sizeof(config_.wifiSsid));
                strlcpy(config_.wifiPass, cmd.arg2, sizeof(config_.wifiPass));
                networkSetup_ = NetworkSetup::SwitchWifi;
                retryAtMs_ = 0;
            }
            break;
        }
        case ControlAction::SetWsConfig: {
            const char* path = cmd.arg2[0] ? cmd.arg2 : "/ws";
            // Preserve explicit settings on the same port. Only a legacy
            // command changing ports needs the conventional default.
            const bool useSsl = cmd.wsUseSsl.value_or(cmd.port == config_.wsPort ? config_.wsUseSsl : cmd.port == 443);
            const bool saved = ConfigStore::saveWs(cmd.arg1, cmd.port, path, useSsl);
            networkStatus_.wsSave.record(saved);
            if (!saved) {
                if (config_.debugLog) Serial.println("[YadokariBot] WebSocket settings not saved");
                return;
            }
            if (strcmp(config_.wsHost, cmd.arg1) || config_.wsPort != cmd.port ||
                strcmp(config_.wsPath, path) || config_.wsUseSsl != useSsl) {
                ws_.requestStop();
                strlcpy(config_.wsHost, cmd.arg1, sizeof(config_.wsHost));
                config_.wsPort = cmd.port;
                strlcpy(config_.wsPath, path, sizeof(config_.wsPath));
                config_.wsUseSsl = useSsl;
                if (networkSetup_ != NetworkSetup::Wifi && networkSetup_ != NetworkSetup::SwitchWifi) {
                    networkSetup_ = NetworkSetup::Server;
                    retryAtMs_ = 0;
                }
            }
            break;
        }
        case ControlAction::None:
            break;
    }

    if (auto cb = userControlCb_.load()) cb(cmd);
}

void YadokariBot::updateAudioDuplex(uint32_t nowMs) {
    if (ptt_) {
        if (!isMicReady() || !mic_->isPushToTalkActive() || !ws_.isRecordingReserved(ptt_->ticket)) {
            finishPushToTalk(false);
        } else if (mic_->isPushToTalkFull() || nowMs - ptt_->startedMs >= MicrophoneInput::kMaxPttSeconds * 1000) {
            finishPushToTalk(true);
        }
        return;
    }
    if (!isMicReady()) return;

    const bool speakerNeedsBus = isSpeakerReady() &&
                                 (pendingSpeakerWake_.exchange(false) || speaker_->isPlaying());
    if (speakerNeedsBus) {
        lastSpeakerBusyMs_ = nowMs;
        if (mic_->isCapturing()) {
            mic_->stopCapture();
        }
        if (!speaker_->isHardwareActive()) {
            speaker_->resumeHardware();
        }
        return;
    }

    if (mic_->mode() != MicrophoneMode::Continuous || !ws_.isConnected()) {
        if (mic_->isCapturing()) {
            mic_->stopCapture();
        }
        if (speaker_ && !speaker_->isHardwareActive()) {
            speaker_->resumeHardware();
        }
        return;
    }

    // Mic is unmuted, WS is connected, and speaker has been idle -> hand I2S bus to mic
    if (!mic_->isCapturing() && (nowMs - lastSpeakerBusyMs_) >= 350) {
        if (speaker_ && speaker_->isHardwareActive()) {
            speaker_->suspendHardware();
        }
        if (!mic_->startCapture()) {
            if (config_.debugLog) Serial.println("[YadokariBot] Microphone capture failed");
            setMicMuted(true);
        }
    }
}

void YadokariBot::update() {
    updateNetwork();
    inputs_.updateAll();
    ControlCommand cmd;
    while (inputs_.pollCommand(cmd)) {
        handleControlCommand(cmd);
    }
    updateAudioDuplex(millis());
    updateNetworkStatus();

    if (posture_) {
        // Ignore vibration until the legs return to neutral. A manual stop
        // can still reserve the legs while the IMU detects a new pickup.
        posture_->update(millis(), isBodyReady() && !motion_.isAtNeutral());
    }

    if (body_) {
        body_->update();
    }

    if (speaker_) speaker_->update();
    updateConversation();

    // Inputs processed above may have stamped a new motion after this loop started.
    const uint32_t nowMs = millis();
    motion_.update(nowMs);
    const bool showingInfo = displayController_.update(nowMs);
    face_.update(nowMs, motion_.hasManualRequest(), !showingInfo);
}

}  // namespace yadokaribot
