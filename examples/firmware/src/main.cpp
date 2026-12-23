#include <M5Unified.h>
#include <YadokariBot.h>
#include <freertos/queue.h>
#include <renderers/WeatherRenderer.h>
#include "HeldIdleBehavior.h"
#include "LegCalibration.h"
#include "LedStrip.h"
#include "SerialCommands.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif

static yadokaribot::Unit8Servos4LegAdapter body;
static yadokaribot::Glass2DisplayAdapter glass2;
static yadokaribot::PostureMonitor posture;
static yadokaribot::SpeakerOutput speaker;
static yadokaribot::MicrophoneInput mic;
static yadokaribot::BleController ble;
static yadokaribot::YadokariBot bot;
static HeldIdleBehavior heldIdle;
static calibration::LegCalibration legCalibration;
static QueueHandle_t trimQueue = nullptr;
static bool botStarted = false;

static void printHelp() {
    Serial.println("=== YadokariBot Firmware Example ===");
    Serial.println("  t <message> : send text invoke to AIAvatarKit server");
    if (bot.isMicReady()) {
        Serial.println("  m           : toggle microphone ON/OFF (default OFF)");
    }
    Serial.println("  w/s/a/d     : walk forward / backward / turn left / turn right");
    Serial.println("  c/x/u/n     : crouch / dance / wiggle / neutral");
    Serial.println("  HELD ON / HELD OFF : enable / disable automatic gestures in hand");
    Serial.println("  HELD SLEEP <seconds> : set the in-hand sleep delay until restart (default 60)");
    Serial.println("  GESTURE <name> : try twitch, fidget, stretch, tuck, breathe once at idle");
    Serial.println("  TRIM        : show leg trim in degrees (FL FR RL RR)");
    Serial.println("  TRIM FL +1  : set absolute trim at neutral (-15..15, positive opens)");
    Serial.println("  TRIM SAVE / UNDO / RESET : save / restore saved / preview all zeros");
    Serial.println("  POSE <name> : prone, wave_hand, tilt_right, tilt_left, tilt_forward, tilt_backward");
    Serial.println("  FACE <name> : happy, surprised, struggling, sleepy, walking, angry, neutral");
    Serial.println("  f/r         : simulate flip / upright");
    Serial.println("  i           : print status");
}

static void handleTrim(calibration::Command cmd, calibration::Source source) {
    const auto reply = legCalibration.handle(cmd, body, bot.motion());
    const auto& trim = body.legTrim();
    Serial.printf("[Trim] FL=%+d FR=%+d RL=%+d RR=%+d  %s\n",
                  trim[0], trim[1], trim[2], trim[3], reply.message);
    calibration::Frame frame;
    reply.format(frame, trim, source);
    ble.notify(frame);
}

static void printStatus() {
    Serial.printf("[Status] wifi=%s ws=%s body=%s display=%s spk=%s mic=%s(%s) ble=%s prio=%u action=%u face=%u accel=(%.3f,%.3f,%.3f) gyro_z_deg=%.2f cycle_ms=%lu spk_volume=%d\n",
                  bot.isWifiConnected() ? "OK" : "NO",
                  bot.isServerConnected() ? "OK" : "NO",
                  bot.isBodyReady() ? "OK" : "NO",
                  bot.isDisplayReady() ? "OK" : "NO",
                  bot.isSpeakerReady() ? "OK" : "NO",
                  bot.isMicReady() ? "OK" : "NO",
                  mic.isPushToTalkActive() ? "PTT" : bot.isMicMuted() ? "MUTED" : "ON",
                  ble.isConnected() ? "YES" : "NO",
                  static_cast<unsigned>(bot.motion().activePriority()),
                  static_cast<unsigned>(bot.motion().activeAction()),
                  static_cast<unsigned>(bot.face().expression()),
                  posture.ax(), posture.ay(), posture.az(), posture.gyroZDeg(),
                  static_cast<unsigned long>(bot.motion().lastCycleMs()),
                  bot.isSpeakerReady() ? speaker.volume() : -1);
    Serial.printf("[Hand] imu=%s held=%d recent=%d auto=%s gesture=%d sleepy=%d sleep_s=%lu\n",
                  posture.isEnabled() ? "OK" : "OFF", posture.isHeld(), posture.hasRecentHandMotion(),
                  heldIdle.enabled ? "ON" : "OFF", bot.motion().isSmallGestureActive(),
                  heldIdle.isSleepy(), static_cast<unsigned long>(heldIdle.sleepDelayMs / 1000));
}

static bool canPlayGesture() {
    return body.legTrimApplied() && !mic.isPushToTalkActive() && !speaker.isPlaying() && !bot.isResponding();
}

static void handleLine(const char* line) {
    using serialcommands::Action;
    yadokaribot::ControlCommand cmd;
    switch (const auto action = serialcommands::parse(line, cmd); action) {
        case Action::Control: bot.handleControlCommand(cmd); break;
        case Action::Invoke: {
            const bool ok = bot.invokeText(line + 2);
            Serial.printf("[Invoke] queued=%s\n", ok ? "YES" : "NO");
            break;
        }
        case Action::Flip: posture.simulateEvent(yadokaribot::PostureEvent::Flipped); break;
        case Action::Upright: posture.simulateEvent(yadokaribot::PostureEvent::Upright); break;
        case Action::Status: printStatus(); break;
        case Action::Help: printHelp(); break;
        case Action::Trim:
            handleTrim(calibration::parse(line[4] ? line + 5 : ""), calibration::Source::Usb);
            break;
        case Action::HeldOn:
        case Action::HeldOff:
            heldIdle.enabled = action == Action::HeldOn;
            Serial.printf("[Hand] auto=%s\n", heldIdle.enabled ? "ON" : "OFF");
            break;
        case Action::HeldSleep:
            if (const auto delayMs = serialcommands::parseSleepDelayMs(line)) {
                heldIdle.sleepDelayMs = *delayMs;
                Serial.printf("[Hand] sleep_s=%lu\n", static_cast<unsigned long>(*delayMs / 1000));
            } else {
                Serial.println("[Hand] Use HELD SLEEP <seconds>, e.g. HELD SLEEP 10");
            }
            break;
        case Action::Gesture: {
            const auto gesture = serialcommands::parseGesture(line + 8);
            if (!gesture) Serial.println("[Hand] Unknown gesture. Try twitch, fidget, stretch, tuck or breathe.");
            else if (!canPlayGesture() || !bot.motion().startSmallGesture(*gesture)) Serial.println("[Hand] busy");
            else Serial.printf("[Hand] %s\n", line + 8);
            break;
        }
        case Action::Ignore: break;
    }
}

static void pollSerial() {
    static serialcommands::LineReader reader;
    while (Serial.available() > 0) {
        const int byte = Serial.read();
        if (byte < 0) break;
        if (const char* line = reader.push(static_cast<char>(byte))) handleLine(line);
    }
}

void setup() {
    Serial.begin(115200);
    delay(400);
    Serial.println("\n[YadokariBot] Booting firmware example...");

    yadokaribot::Config config;
    strlcpy(config.wifiSsid, WIFI_SSID, sizeof(config.wifiSsid));
    strlcpy(config.wifiPass, WIFI_PASS, sizeof(config.wifiPass));
    strlcpy(config.wsHost, WS_HOST, sizeof(config.wsHost));
    config.wsPort = WS_PORT;
    strlcpy(config.wsPath, WS_PATH, sizeof(config.wsPath));
    config.wsUseSsl = WS_USE_SSL;
    strlcpy(config.userId, USER_ID, sizeof(config.userId));

    // Restore network settings and leg trim before the first servo command.
    yadokaribot::ConfigStore::load(config);

    // A configured server opts this example into voice, even while offline.
    const bool useAudio = config.wsHost[0] != '\0';
    auto m5cfg = M5.config();
    m5cfg.internal_mic = useAudio;
    m5cfg.internal_spk = useAudio;
    m5cfg.external_speaker.atomic_echo = useAudio;
    M5.begin(m5cfg);

    // bot.begin() starts Wire once for both adapters and the LED strip.
    body.configureSharedBus(config.servoI2cAddr, config.servoInvert, config.servoNeutralDeg, config.legTrimDeg);
    legCalibration.begin(config.legTrimDeg);
    glass2.configureSharedBus(config.i2cSdaPin, config.i2cSclPin, config.i2cFreqHz,
                              config.glass2I2cAddr, config.glass2Rotation);

    bot.useBody(&body);
    bot.useDisplay(&glass2);
    bot.onDisplayContent("weather", yadokaribot::renderers::renderWeather);
    bot.usePostureMonitor(&posture);
    if (useAudio) {
        bot.useSpeaker(&speaker);
        bot.useMicrophone(&mic);
    }
    if (config.bleEnabled) {
        ble.setDeviceName(config.bleDeviceName);
        if (useAudio) {
            ble.setVolumeSource(&speaker);
            ble.setMicrophoneSource(&mic);
        }
        ble.onCommand("PIX", ledstrip::handleCommand);
        trimQueue = xQueueCreate(4, sizeof(calibration::Command));
        if (trimQueue) {
            ble.onCommand("TRIM", [](std::string_view args) {
                const auto cmd = calibration::parse(args);
                xQueueSend(trimQueue, &cmd, 0);
            });
        }
        bot.addInput(&ble);
    }
    bot.onControlTag("led", ledstrip::handleTag);
    bot.websocket().onAccepted(ledstrip::handleAccepted);
    if (config.debugLog) {
        bot.onResponseChunk([](const yadokaribot::ResponseChunk& chunk) {
            if (chunk.recognizedText && *chunk.recognizedText) Serial.printf("[User] %s\n", chunk.recognizedText);
        });
    }

    // Names shared with the bot (e.g. angry, forward) need no registration.
    bot.mapFace("joy", "happy");
    bot.mapFace("fun", "happy");
    bot.mapFace("sorrow", "struggling");
    bot.mapFace("relaxed", "sleepy");
    bot.mapMotion("sit", "crouch");
    bot.mapMotion("wave_hands", "wave_hand");

    botStarted = bot.begin(config);
    if (!botStarted) {
        Serial.println("[YadokariBot] Startup failed. Bot and LED controls are disabled.");
        return;
    }
    ledstrip::begin(config.servoI2cAddr, config.bleEnabled ? &ble : nullptr);
    printHelp();
    if (!useAudio && config.bleEnabled) {
        Serial.println("[Audio] No server configured. After setting the server over BLE, restart to enable voice.");
    }
}

void loop() {
    if (!botStarted) {
        delay(100);
        return;
    }
    M5.update();
    pollSerial();
    bot.update();
    calibration::Command trim;
    if (trimQueue && xQueueReceive(trimQueue, &trim, 0) == pdTRUE && ble.isConnected()) {
        handleTrim(trim, calibration::Source::Ble);
    }
    static bool wasHeld = false;
    const bool held = posture.isHeld();
    if (held != wasHeld) {
        wasHeld = held;
        if (bot.config().debugLog) Serial.printf("[Hand] held=%d\n", held);
    }
    const auto gesture = heldIdle.update(millis(), posture, canPlayGesture(), bot.motion(), bot.face());
    if (bot.config().debugLog) {
        if (posture.justLifted()) Serial.println("[Hand] lift=1");
        if (posture.impactDetected()) Serial.printf("[Hand] impact=1 held=%d\n", held);
        if (gesture) Serial.printf("[Hand] start=%s\n", serialcommands::kGestureNames[static_cast<size_t>(*gesture)]);
    }
    ble.publishNetworkStatus(bot.networkStatus());
    ledstrip::update();
    delay(1);
}
