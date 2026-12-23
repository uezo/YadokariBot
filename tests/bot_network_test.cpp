/*
c++ -std=c++17 -pthread -Itests/host/network -Itests/host/microphone -Itests/host -Isrc \
    -Iexamples/firmware/.pio/libdeps/atoms3r-cam/ArduinoJson/src -Itests/host/ble \
    tests/bot_network_test.cpp src/{YadokariBot,PostureMonitor,Unit8Servos4LegAdapter,WebSocketClient,ResponseStreamReader,MicrophoneInput,BleController,ControlCommandParser,ConfigStore,InputManager,MotionController,CrawlGait,FaceController,DisplayController}.cpp \
    -o /tmp/bot_network_test && /tmp/bot_network_test
*/
#include "YadokariBot.h"
#include <M5Unified.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_idf_version.h>

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstring>
#include <future>
#include <string>
#include <string_view>
#include <thread>

using namespace yadokaribot;
using namespace std::chrono_literals;

// Build with -DESP_IDF_VERSION=0x040407 to exercise the legacy Bluetooth guard.
constexpr bool kSleepWithBluetooth = ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 2, 0);

TwoWire Wire;
static std::atomic<uint32_t> nowMs{100};
unsigned long millis() { return nowMs.load(); }
void delay(unsigned long ms) { nowMs += ms; }

// A response may have queued PCM even when no sound is audible yet.
namespace audio_test {
static std::atomic<bool> pending{false}, tone{false};
static std::atomic<bool> reject{false};
static std::atomic<int> enqueued{0}, flushed{0}, stopped{0};
}

static int displayRequests = 0;
struct TestDisplay : DisplayAdapter {
    bool begin() override { return true; }
    bool isReady() const override { return true; }
    int16_t width() const override { return 128; }
    int16_t height() const override { return 64; }
    void clear() override {}
    void fillRoundRect(int16_t, int16_t, int16_t, int16_t, int16_t, bool) override {}
    void fillCircle(int16_t, int16_t, int16_t, bool) override {}
    void drawLine(int16_t, int16_t, int16_t, int16_t, bool) override {}
    void drawText(int16_t, int16_t, const char*, bool) override {}
    void flush() override {}
};

// The headless bot uses the real ConfigStore with a fake Preferences backend.
namespace yadokaribot {
bool DisplayContentRouter::show(DisplayController&, const DisplayRequest&, JsonObjectConst) const {
    ++displayRequests;
    return true;
}
SpeakerOutput::~SpeakerOutput() = default;
bool SpeakerOutput::begin(uint8_t) { ready_ = true; return true; }
bool SpeakerOutput::isPlaying() const { return audio_test::pending || audio_test::tone; }
bool SpeakerOutput::hasPendingPcm() const { return audio_test::pending; }
bool SpeakerOutput::enqueuePcm(const int16_t*, size_t, uint32_t) {
    if (audio_test::reject) return false;
    ++audio_test::enqueued;
    audio_test::pending = true;
    currentAmplitude_ = 0.5f;
    return true;
}
void SpeakerOutput::finishPcm() { ++audio_test::flushed; }
void SpeakerOutput::stopPcm() { audio_test::pending = false; ++audio_test::stopped; }
void SpeakerOutput::resumeHardware() {}
void SpeakerOutput::suspendHardware() {}
void SpeakerOutput::setVolume(uint8_t) {}
}  // namespace yadokaribot

static void testOfflineProvisioning() {
    BleController ble;
    YadokariBot bot;
    using Wifi = NetworkStatus::Wifi;
    using WebSocket = NetworkStatus::WebSocket;
    using Save = NetworkStatus::SaveResult;
    const auto& network = bot.networkStatus();
    static int notifications = 0;
    bot.onControlCommand([](const ControlCommand&) { ++notifications; });
    assert(bot.addInput(&ble));
    assert(bot.begin(Config{}));
    ble.handleConnect();
    auto command = [&](std::string_view text) {
        ble.handleCommandText(text.data(), text.size());
        bot.update();
    };
    auto until = [&](auto done) {
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (!done()) {
            assert(std::chrono::steady_clock::now() < deadline);
            bot.update();
            std::this_thread::sleep_for(1ms);
        }
    };

    // Provision offline, then wait for the station to acquire a link.
    bot.update();
    assert(network.wifi == Wifi::Unconfigured && network.ws == WebSocket::Unconfigured);
    assert(network.wifiSave.result == Save::None && network.wsSave.result == Save::None);
    command("WS first.invalid|443|/ws");
    assert(network.ws == WebSocket::WaitingForWifi && network.wsSave.sequence == 1);
    assert(network.wsSave.result == Save::Saved && network.wifiSave.sequence == 0);
    assert(WiFi.begins == 0 && !bot.isWifiConnected() && !bot.websocket().isRunning());
    command("WIFI first|");
    assert(network.wifi == Wifi::Connecting && network.wifiSave.sequence == 1);
    assert(network.wifiSave.result == Save::Saved);
    bot.update();
    assert(WiFi.autoReconnect && WiFi.begins == 1 && WiFi.ssid == "first");
    assert(WiFi.sleep == kSleepWithBluetooth);
    assert(!bot.websocket().isRunning() && ws_test::begins == 0);
    WiFi.link = WL_NO_SSID_AVAIL;
    bot.update();
    assert(network.wifi == Wifi::NoSsid && network.ws == WebSocket::WaitingForWifi);
    ws_test::blockLoop = true;
    WiFi.link = WL_CONNECTED;
    bot.update();
    assert(network.wifi == Wifi::Connected && network.ws == WebSocket::Connecting);
    ws_test::blockLoop = false;
    until([&] { return network.ws == WebSocket::Connected; });
    assert(bot.isWifiConnected() && ws_test::begins == 1 && ws_test::host == "first.invalid");

    // An ordinary server or station outage must reuse the same worker.
    ws_test::online = false;
    until([&] { return network.ws == WebSocket::Disconnected; });
    assert(bot.websocket().isRunning() && bot.isWifiConnected());
    ws_test::online = true;
    until([&] { return network.ws == WebSocket::Connected; });
    WiFi.link = WL_DISCONNECTED;
    until([&] { return !bot.isServerConnected() && network.ws == WebSocket::WaitingForWifi; });
    assert(network.wifi == Wifi::Disconnected && network.ws == WebSocket::WaitingForWifi);
    assert(bot.websocket().isRunning() && !bot.isWifiConnected());
    WiFi.link = WL_CONNECTED;
    until([&] { return bot.isServerConnected(); });
    assert(WiFi.begins == 1 && ws_test::begins == 1 && ws_test::tasks == 1);

    const int disconnects = ws_test::disconnects;
    assert(notifications == 2 && nvs_test::writes == 2);
    command("WS invalid|65536|/ws");
    command("WIFI invalid");
    // Custom inputs bypass BLE parsing and must supply a bare host.
    ControlCommand invalid;
    invalid.action = ControlAction::SetWsConfig;
    std::strcpy(invalid.arg1, "ws://other.invalid");
    bot.handleControlCommand(invalid);
    assert(network.wsSave.result == Save::Failed && bot.isServerConnected());

    // Reject non-terminated fields before parsing them.
    invalid.action = ControlAction::SetWifiConfig;
    std::memset(invalid.arg1, 's', sizeof(invalid.arg1));
    bot.handleControlCommand(invalid);
    invalid.action = ControlAction::SetWsConfig;
    bot.handleControlCommand(invalid);
    std::strcpy(invalid.arg1, "other.invalid");
    std::memset(invalid.arg2, 'x', sizeof(invalid.arg2));
    bot.handleControlCommand(invalid);

    // Neither a rejected command nor a failed write should affect the live connection.
    nvs_test::failWrite = true;
    command("WIFI replacement|temporary");
    command("WS other.invalid|80|/replacement");
    nvs_test::failWrite = false;
    bot.update();
    assert(notifications == 2 && nvs_test::writes == 2);
    assert(bot.isServerConnected() && WiFi.begins == 1 && ws_test::begins == 1);
    assert(network.wifiSave.result == Save::Failed && network.wsSave.result == Save::Failed);
    assert(network.wifi == Wifi::Connected && network.ws == WebSocket::Connected);
    assert(ws_test::disconnects == disconnects);
    auto checkOriginal = [](const Config& config) {
        assert(std::string_view(config.wifiSsid) == "first" && !config.wifiPass[0]);
        assert(std::string_view(config.wsHost) == "first.invalid" && config.wsPort == 443);
        assert(std::string_view(config.wsPath) == "/ws" && config.wsUseSsl);
    };
    checkOriginal(bot.config());
    Config saved;
    assert(ConfigStore::load(saved));
    checkOriginal(saved);

    command("WIFI first|");
    command("WS first.invalid|443|/ws");
    assert(network.wifiSave.result == Save::Saved && network.wsSave.result == Save::Saved);
    assert(notifications == 4);
    const int loops = ws_test::loops;
    until([&] { return ws_test::loops > loops; });
    assert(bot.isServerConnected() && WiFi.begins == 1 && ws_test::begins == 1);
    assert(ws_test::disconnects == disconnects);
    assert(WiFi.autoReconnect && WiFi.stationStops == 0 && WiFi.disconnects == 0);

    // Hold the old transport inside loop(). The bot must still service BLE.
    ws_test::blockLoop = true;
    until([] { return ws_test::paused.load(); });
    auto changes = std::async(std::launch::async, [&] {
        command("WS interim.invalid|443|/ws");
        command("WS latest.invalid|443|/ws");
        command("C");
        bot.update();
    });
    assert(changes.wait_for(1s) == std::future_status::ready);
    changes.get();
    assert(bot.motion().hasManualRequest());
    assert(bot.websocket().isRunning() && !bot.isServerConnected());
    assert(ws_test::begins == 1 && ws_test::disconnects == disconnects);
    ws_test::blockLoop = false;
    until([&] { return bot.isServerConnected(); });
    assert(ws_test::begins == 2 && ws_test::host == "latest.invalid" && WiFi.begins == 1);
    assert(ws_test::tasks == 2);

    // A failed station start retries after five seconds, without starting a socket early.
    WiFi.beginResult = WL_CONNECT_FAILED;
    WiFi.sleep = true;
    WiFi.deferDisconnect = true;
    command("WIFI other|");
    // A stale IP from the old AP must never look like a successful switch.
    assert(!bot.isWifiConnected() && network.wifi == Wifi::Connecting);
    assert(network.ws == WebSocket::WaitingForWifi);
    until([] { return WiFi.disconnects == 1; });
    bot.update();
    assert(!bot.isWifiConnected() && WiFi.link == WL_CONNECTED && WiFi.begins == 1);
    assert(WiFi.disconnects == 1 && network.wifi == Wifi::Connecting);
    WiFi.deferDisconnect = false;
    WiFi.link = WL_DISCONNECTED;
    until([] { return WiFi.begins == 2; });
    assert(network.wifi == Wifi::Failed);
    assert(WiFi.ssid == "other" && !bot.isWifiConnected());
    assert(WiFi.sleep == kSleepWithBluetooth);
    WiFi.beginResult = WL_DISCONNECTED;
    WiFi.joining = true;
    nowMs += 4999;
    // A failed save during the retry delay must leave both target and deadline intact.
    nvs_test::failBegin = true;
    command("WIFI replacement|temporary");
    nvs_test::failBegin = false;
    assert(WiFi.begins == 2 && WiFi.joining);
    ++nowMs;
    bot.update();
    assert(WiFi.begins == 3 && WiFi.ssid == "other" && ws_test::tasks == 2);
    assert(!WiFi.joining && WiFi.autoReconnect && network.wifi == Wifi::Connecting);
    WiFi.link = WL_CONNECTED;
    until([&] { return bot.isServerConnected(); });
    assert(ws_test::tasks == 3 && ws_test::host == "latest.invalid");

    // A server setting received while offline must replace the old retry target.
    WiFi.link = WL_DISCONNECTED;
    until([&] { return !bot.isServerConnected(); });
    command("WS offline.invalid|80|/ws");
    until([&] { return !bot.websocket().isRunning(); });
    bot.update();
    assert(ws_test::tasks == 3);
    WiFi.link = WL_CONNECTED;
    until([&] { return bot.isServerConnected(); });
    assert(ws_test::tasks == 4 && ws_test::host == "offline.invalid" && WiFi.begins == 3);
    assert(!ws_test::useSsl);

    // An accepted but unavailable hotspot can be retried by resending unchanged credentials.
    WiFi.link = WL_CONNECTION_LOST;
    bot.update();
    assert(network.wifi == Wifi::Disconnected && network.ws == WebSocket::WaitingForWifi);
    WiFi.link = WL_CONNECT_FAILED;
    bot.update();
    assert(network.wifi == Wifi::Failed);
    // A failed status can coexist with a background join. A manual resend
    // must cancel that join even if the credentials did not change.
    WiFi.joining = true;
    command("WIFI other|");
    assert(network.wifi == Wifi::Connecting && network.wifiSave.result == Save::Saved);
    until([] { return WiFi.begins == 4; });
    assert(!WiFi.joining && WiFi.autoReconnect && network.wifi == Wifi::Connecting);
    assert(WiFi.ssid == "other" && ws_test::tasks == 4);

    // Switch APs while the station is still scanning for the previous one.
    WiFi.link = WL_NO_SSID_AVAIL;
    WiFi.joining = true;
    command("WIFI replacement|temporary");
    until([] { return WiFi.begins == 5; });
    assert(!WiFi.joining && WiFi.autoReconnect && WiFi.ssid == "replacement");
    assert(network.wifi == Wifi::Connecting && ws_test::tasks == 4);
    WiFi.link = WL_CONNECTED;
    until([&] { return network.ws == WebSocket::Connected; });
}

static void testWsTransportSettings() {
    Config config;
    std::strcpy(config.wifiSsid, "network");
    std::strcpy(config.wsHost, "server.invalid");
    config.wsPort = 8443;
    config.wsUseSsl = true;
    BleController ble;
    YadokariBot bot;
    assert(bot.addInput(&ble) && bot.begin(config));
    ble.handleConnect();
    bot.update();
    WiFi.link = WL_CONNECTED;
    auto connected = [&](bool ssl) {
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (!bot.isServerConnected()) {
            assert(std::chrono::steady_clock::now() < deadline);
            bot.update();
            std::this_thread::sleep_for(1ms);
        }
        assert(ws_test::useSsl == ssl);
    };
    auto configure = [&](std::string_view text, uint16_t port, bool ssl) {
        ble.handleCommandText(text.data(), text.size());
        bot.update();
        assert(bot.config().wsUseSsl == ssl && bot.config().wsPort == port);
        Config saved;
        assert(ConfigStore::load(saved));
        assert(saved.wsUseSsl == ssl && saved.wsPort == port);
        assert(std::string_view(saved.wsHost) == "server.invalid");
        connected(ssl);
    };

    connected(true);
    const int tasks = ws_test::tasks;
    configure("WS server.invalid|8443|/ws", 8443, true);
    assert(ws_test::tasks == tasks);
    configure("WS server.invalid|8443|/new", 8443, true);
    configure("WS ws://server.invalid|443|/ws", 443, false);
    configure("WS server.invalid|443|/ws", 443, false);
    configure("WS wss://server.invalid|443|/ws", 443, true);
    configure("WS server.invalid|80|/ws", 80, false);
    configure("WS server.invalid|443|/ws", 443, true);
    configure("WS wss://server.invalid|8443|/ws", 8443, true);
}

static void testInvalidServoConfig() {
    const auto before = Wire.beginCalls;
    YadokariBot bot;
    Config config;
    config.servoMinDeg = 120;
    config.servoMaxDeg = 60;
    assert(!bot.begin(config));
    config.servoMinDeg = 20;
    assert(!bot.begin(config));  // Neutral at 90 is above the maximum.
    assert(Wire.beginCalls == before);
    assert(bot.begin(Config{}));  // A rejected setup must not claim the singleton.
}

static void testConfiguredStartup() {
    WiFi.sleep = true;
    Config config;
    config.bleEnabled = false;
    std::strcpy(config.wifiSsid, "startup");
    std::strcpy(config.wsHost, "startup.invalid");
    const int attempts = WiFi.begins;
    const int tasks = ws_test::tasks;
    YadokariBot bot;
    assert(bot.begin(config));
    YadokariBot second;
    assert(!bot.begin(config) && !second.begin(config));
    assert(WiFi.begins == attempts);
    bot.update();
    assert(WiFi.begins == attempts + 1 && WiFi.ssid == "startup");
    assert(!WiFi.sleep);
    assert(!bot.isWifiConnected() && !bot.websocket().isRunning() && ws_test::tasks == tasks);
    WiFi.link = WL_CONNECTED;
    ws_test::failTask = true;
    bot.update();
    ws_test::failTask = false;
    nowMs += 4999;
    bot.update();
    assert(!bot.websocket().isRunning() && ws_test::tasks == tasks);
    ++nowMs;
    bot.update();
    assert(bot.websocket().isRunning() && ws_test::tasks == tasks + 1);
    bot.websocket().disconnect();
    bot.update();
    assert(!bot.websocket().isRunning() && ws_test::tasks == tasks + 1);
}

static void testExternalBluetooth() {
    WiFi.sleep = true;
    testBluetoothStarted = true;
    Config config;
    config.bleEnabled = false;
    std::strcpy(config.wifiSsid, "external");
    YadokariBot bot;
    assert(bot.begin(config));
    bot.update();
    assert(WiFi.ssid == "external" && WiFi.sleep == kSleepWithBluetooth);
    testBluetoothStarted = false;
}

static void testManualFaces() {
    BleController ble;
    YadokariBot bot;
    assert(bot.addInput(&ble));
    assert(bot.mapFace("joy", "happy") && bot.mapFace("happy", "angry"));
    assert(bot.begin(Config{}));
    ble.handleConnect();
    auto command = [&](std::string_view text) {
        ble.handleCommandText(text.data(), text.size());
        bot.update();
        return bot.face().expression();
    };

    // Manual commands use native names even when the server remaps them.
    assert(command("FACE HaPpY") == Expression::Happy);
    assert(command("face walking") == Expression::Walking);
    nowMs += 3999;
    assert(command("FACE joy") == Expression::Walking);
    assert(command("FACE unknown") == Expression::Walking);
    ++nowMs;
    bot.update();
    assert(bot.face().expression() == Expression::Neutral);

    assert(command("FACE sleepy") == Expression::Sleepy);
    assert(command("FACE NEUTRAL") == Expression::Neutral);
}

static void testResponseControls() {
    using ws_test::receiveText;
    Config config;
    std::strcpy(config.wifiSsid, "response");
    std::strcpy(config.wsHost, "response.invalid");
    YadokariBot bot;
    assert(bot.mapMotion("sit", "crouch") && bot.mapMotion("halt", "stop"));
    assert(bot.mapFace("wow", "surprised"));
    static int tags = 0, callbacks = 0;
    assert(bot.onControlTag("led", [](JsonObjectConst attributes) {
        assert(attributes["name"] == "candle");
        ++tags;
    }));
    bot.onResponseChunk([](const ResponseChunk& chunk) {
        if (!chunk.controlTags.size()) return;
        assert(tags == 1 && !chunk.pcmData && !chunk.pcmSamples);
        assert(chunk.motion.name && std::string_view(chunk.motion.name) == "SIT");
        assert(chunk.faceName && std::string_view(chunk.faceName) == "WOW");
        assert(chunk.faceDurationSec == 30.0f);
        ++callbacks;
    });
    assert(bot.begin(config));
    bot.update();
    WiFi.link = WL_CONNECTED;
    bot.update();
    auto tick = [&] { nowMs += config.motionUpdateIntervalMs; bot.update(); };

    // Unknown and invalid requests leave room for the first valid motion in this response.
    receiveText(R"({"type":"start","transaction_id":"a"})");
    receiveText(R"({"type":"chunk","transaction_id":"a","metadata":{"motion":{"name":"unknown"}}})");
    receiveText(R"({"type":"chunk","transaction_id":"a","metadata":{"motion":{"name":"dance","duration_ms":0}}})");
    receiveText(R"({"type":"chunk","transaction_id":"a","voice_text_tag":"answer",
                    "metadata":{"motion":{"name":"SIT"}},"avatar_control_request":{"face_name":"WOW","face_duration":30},
                    "control_tags":[{"name":"led","attributes":{"name":"candle"}}]})");
    receiveText(R"({"type":"chunk","transaction_id":"a","metadata":{"motion":{"name":"forward"}}})");
    tick();
    assert(tags == 1 && callbacks == 1 && bot.face().expression() == Expression::Surprised);
    assert(bot.motion().activeAction() == MotionAction::Crouch);
    // The server duration is visible to applications but never adds a hold after final.
    receiveText(R"({"type":"final","transaction_id":"a"})");
    tick();
    assert(bot.face().expression() == Expression::Neutral);
    assert(bot.motion().activeAction() == MotionAction::Crouch);

    // A stop ignores duration, even via an alias. A new start before update must preserve it.
    receiveText(R"({"type":"start","transaction_id":"b"})");
    receiveText(R"({"type":"chunk","transaction_id":"b","metadata":{"motion":{"name":"halt","duration_ms":0}}})");
    receiveText(R"({"type":"start","transaction_id":"c"})");
    assert(bot.motion().hasConversationMotion());
    tick();
    assert(bot.motion().activeAction() == MotionAction::Neutral && !bot.motion().hasConversationMotion());
    // Without a speaker, final alone is sufficient. No audio clock or local timer is needed.
    receiveText(R"({"type":"chunk","transaction_id":"c","audio_data":"ABAA8A=="})");
    tick();
    assert(bot.motion().activeAction() == MotionAction::Talking);
    nowMs += 2100;
    tick();
    assert(bot.motion().activeAction() == MotionAction::Talking);
    receiveText(R"({"type":"final","transaction_id":"c"})");
    tick();
    assert(bot.motion().activeAction() == MotionAction::Neutral);

    // The first valid motion is selected even if manual control blocks execution.
    bot.motion().walkForward();
    receiveText(R"({"type":"start","transaction_id":"busy"})");
    receiveText(R"({"type":"chunk","transaction_id":"busy","metadata":{"motion":{"name":"sit"}}})");
    tick();
    assert(bot.motion().hasManualRequest() && !bot.motion().hasConversationMotion());
    bot.motion().clearPriority(MotionPriority::ManualControl);
    receiveText(R"({"type":"chunk","transaction_id":"busy","metadata":{"motion":{"name":"dance"}}})");
    tick();
    assert(!bot.motion().hasConversationMotion());

    receiveText(R"({"type":"start","transaction_id":"d"})");
    receiveText(R"({"type":"chunk","transaction_id":"d","metadata":{"motion":{"name":"forward"}}})");
    receiveText(R"({"type":"final","transaction_id":"d"})");
    tick();
    assert(bot.motion().activeAction() == MotionAction::Move);
    bot.websocket().disconnect();
    tick();
    assert(!bot.motion().hasConversationMotion() && bot.face().expression() == Expression::Neutral);
}

static void testSpeechCompletion() {
    using ws_test::receiveText;
    using namespace audio_test;
    Config config;
    std::strcpy(config.wifiSsid, "speech");
    std::strcpy(config.wsHost, "speech.invalid");
    SpeakerOutput speaker;
    YadokariBot bot;
    bot.useSpeaker(&speaker);
    assert(bot.begin(config));
    bot.update();
    WiFi.link = WL_CONNECTED;
    bot.update();
    auto tick = [&](uint32_t ms = 20) { nowMs += ms; bot.update(); };
    auto check = [&](Expression face, MotionAction motion) {
        assert(bot.face().expression() == face);
        assert(bot.motion().activeAction() == motion);
    };
    auto speaking = [&] { check(Expression::Surprised, MotionAction::Talking); };
    auto idle = [&] { check(Expression::Neutral, MotionAction::Neutral); };
    auto speak = [&](const std::string& id) {
        receiveText(R"({"type":"start","transaction_id":")" + id + R"("})");
        receiveText(R"({"type":"chunk","transaction_id":")" + id +
                    R"(","audio_data":"ABAA8A==","avatar_control_request":{"face_name":"surprised","face_duration":0.1}})");
        tick();
        speaking();
    };

    // A silent response must neither extend nor end the connection smile.
    receiveText(R"({"type":"start","transaction_id":"silent"})");
    receiveText(R"({"type":"final","transaction_id":"silent"})");
    tick(1199);
    check(Expression::Happy, MotionAction::Neutral);
    tick(1);
    idle();

    // Neither the 100ms face hint, a speech gap nor a stale final can end the expression.
    speak("one");
    pending = false;
    tick(800);
    speaking();
    receiveText(R"({"type":"final","transaction_id":"other"})");
    tick(2500);
    speaking();
    assert(flushed == 0);
    receiveText(R"({"type":"chunk","transaction_id":"one","audio_data":"ABAA8A=="})");
    receiveText(R"({"type":"final","transaction_id":"one"})");
    assert(pending && flushed == 1);
    tick(3000);
    speaking();
    pending = false;
    tone = true;
    tick();
    idle();
    assert(!stopped && tone);
    tone = false;

    // Playback ended first. A late chunk from another transaction is ignored.
    speak("two");
    pending = false;
    receiveText(R"({"type":"chunk","transaction_id":"one","audio_data":"ABAA8A==",
                    "avatar_control_request":{"face_name":"angry"}})");
    tick(1900);
    assert(!pending);
    speaking();
    receiveText(R"({"type":"final","transaction_id":"two"})");
    tick();
    idle();

    // Missing final, including across the rollover of millis(). Count from the latest chunk.
    nowMs = UINT32_MAX - 2000;
    speak("three");
    pending = false;
    tick(3000);
    receiveText(R"({"type":"chunk","transaction_id":"three","audio_data":"ABAA8A=="})");
    pending = false;
    tick(9980);
    speaking();
    tick();
    idle();
    speak("four");
    tick(10500);
    speaking();  // The watchdog must not discard queued audio.
    pending = false;
    tick();
    idle();

    // Interruptions discard speech even while draining. A manual face remains in charge.
    speak("five");
    bot.face().setExpression(Expression::Angry);
    receiveText(R"({"type":"final","transaction_id":"five"})");
    receiveText(R"({"type":"stop"})");
    tick();
    assert(!pending && stopped == 1);
    check(Expression::Angry, MotionAction::Neutral);
    speak("six");
    receiveText(R"({"type":"error","transaction_id":"six"})");
    tick();
    assert(!pending && stopped == 2);
    idle();
    speak("seven");
    receiveText(R"({"type":"start","transaction_id":"eight"})");
    receiveText(R"({"type":"final","transaction_id":"seven"})");
    receiveText(R"({"type":"chunk","transaction_id":"eight","voice_text_tag":"ack","audio_data":"ABAA8A=="})");
    tick();
    assert(stopped == 3 && pending);
    idle();  // Acknowledgement audio deliberately has no gesture.
    receiveText(R"({"type":"chunk","transaction_id":"eight","voice_text_tag":"answer","audio_data":"ABAA8A=="})");
    tick();
    check(Expression::Neutral, MotionAction::Talking);

    // A force stop replaces the old audio within the same transaction.
    receiveText(R"({"type":"stop","metadata":{"force_stop":true}})");
    assert(!pending && stopped == 4);
    receiveText(R"({"type":"chunk","transaction_id":"eight","audio_data":"ABAA8A=="})");
    receiveText(R"({"type":"final","transaction_id":"eight"})");
    tick();
    assert(pending);
    pending = false;
    tick();
    idle();

    // An interrupt stops speech alone. Late audio and control tags cannot
    // reopen the response, and an explicit move retains its own lifetime.
    receiveText(R"({"type":"start","transaction_id":"move"})");
    receiveText(R"({"type":"chunk","transaction_id":"move","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"forward"}}})");
    tick();
    check(Expression::Neutral, MotionAction::Move);
    assert(pending);
    const int beforeStop = enqueued;
    receiveText(R"({"type":"stop"})");
    assert(!pending);
    receiveText(R"({"type":"chunk","transaction_id":"move","audio_data":"ABAA8A==",
                    "avatar_control_request":{"face_name":"angry"},"metadata":{"motion":{"name":"stop"}}})");
    tick();
    assert(!pending && enqueued == beforeStop);
    check(Expression::Neutral, MotionAction::Move);

    // Sending a stop must not depend on receiving an echo from the server.
    receiveText(R"({"type":"start","transaction_id":"local"})");
    receiveText(R"({"type":"chunk","transaction_id":"local","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"stop"}}})");
    tick();
    assert(pending);
    idle();
    const int beforeLocalStop = enqueued;
    const int commands = ws_test::commands;
    bot.websocket().sendStop();
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (ws_test::commands == commands) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(1ms);
    }
    receiveText(R"({"type":"chunk","transaction_id":"local","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"forward"}}})");
    tick();
    assert(!pending && enqueued == beforeLocalStop);
    idle();

    // Very late PCM can resume after a timeout, without rearming the response's
    // first motion or turning a stop into a speech gesture.
    receiveText(R"({"type":"start","transaction_id":"slow"})");
    receiveText(R"({"type":"chunk","transaction_id":"slow","metadata":{"motion":{"name":"stop"}}})");
    tick();
    tick(10000);
    receiveText(R"({"type":"chunk","transaction_id":"slow","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"forward"}}})");
    tick();
    assert(pending);
    idle();
    bot.websocket().disconnect();
    tick();
    assert(!pending && stopped == 7);
    idle();
}

static void testSpeechOverflow() {
    using ws_test::receiveText;
    using namespace audio_test;
    Config config;
    std::strcpy(config.wifiSsid, "speech");
    std::strcpy(config.wsHost, "speech.invalid");
    SpeakerOutput speaker;
    YadokariBot bot;
    bot.useSpeaker(&speaker);
    assert(bot.begin(config));
    bot.update();
    WiFi.link = WL_CONNECTED;
    bot.update();
    const int initial = enqueued, initialFlushes = flushed;
    const auto pcm = R"({"type":"chunk","transaction_id":"tts","audio_data":"ABAA8A=="})";
    receiveText(R"({"type":"start","transaction_id":"tts"})");
    receiveText(pcm);
    reject = true;
    receiveText(pcm);
    assert(pending && enqueued == initial + 1);
    reject = false;
    // Free space cannot resume this response mid-word. Other controls still run.
    receiveText(R"({"type":"chunk","transaction_id":"tts","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"dance"}},"avatar_control_request":{"face_name":"angry"}})");
    nowMs += 20;
    bot.update();
    assert(enqueued == initial + 1 && bot.face().expression() == Expression::Angry);
    assert(bot.motion().activeAction() == MotionAction::Dance);
    receiveText(R"({"type":"final","transaction_id":"tts"})");
    assert(flushed == initialFlushes + 1 && pending);
    pending = false;
    nowMs += 20;
    bot.update();
    assert(bot.face().expression() == Expression::Neutral);
    receiveText(R"({"type":"start","transaction_id":"next"})");
    receiveText(R"({"type":"chunk","transaction_id":"next","audio_data":"ABAA8A=="})");
    assert(enqueued == initial + 2 && pending);
    bot.websocket().disconnect();
    assert(!pending);
}

static void testPostureCallbacks() {
    PostureMonitor posture;
    static int first = 0, second = 0;
    {
        YadokariBot bot;
        bot.onPostureEvent([](PostureEvent) { ++first; });
        bot.usePostureMonitor(&posture);
        assert(bot.begin(Config{}));
        // Sensing also works without a body, and never triggers the simulated pickup reflex.
        auto sample = [&] { nowMs += 40; bot.update(); };
        sample();
        M5.Imu.data.accel.z = 1.12f;
        sample();
        for (int i = 0; i < 25; ++i) {
            const float sign = i % 2 ? 1 : -1;
            M5.Imu.data = {{0.012f * sign, 0, 1}, {0, 1.5f * sign, 0}};
            sample();
        }
        assert(posture.isHeld() && !first && !bot.motion().hasReflexRequest());
        assert(bot.motion().activeAction() == MotionAction::Neutral && bot.face().expression() == Expression::Neutral);
        M5.Imu.data = {};
        auto event = [&](PostureEvent value, MotionAction action) {
            posture.simulateEvent(value);
            nowMs += 20;
            bot.update();
            assert(bot.motion().activeAction() == action);
        };
        ControlCommand drive;
        drive.action = ControlAction::Move;
        drive.vx = 1;
        bot.handleControlCommand(drive);
        nowMs += 20;
        bot.update();
        assert(bot.motion().activeAction() == MotionAction::Move);
        event(PostureEvent::Flipped, MotionAction::Struggle);
        assert(first == 1 && bot.face().expression() == Expression::Struggling);
        bot.handleControlCommand(drive);
        nowMs += 20;
        bot.update();
        assert(!bot.motion().hasManualRequest() && bot.face().expression() == Expression::Struggling);
        posture.onEvent([](PostureEvent) { ++second; });
        event(PostureEvent::Upright, MotionAction::Neutral);
        assert(first == 1 && second == 1 && bot.face().expression() == Expression::Neutral);
        bot.handleControlCommand(drive);
        nowMs += 20;
        bot.update();
        assert(bot.motion().activeAction() == MotionAction::Move);
        bot.onPostureEvent(nullptr);
        event(PostureEvent::Flipped, MotionAction::Struggle);
        assert(first == 1 && second == 1);
        event(PostureEvent::Upright, MotionAction::Neutral);
    }
    YadokariBot next;
    assert(next.begin(Config{}));
    posture.simulateEvent(PostureEvent::Flipped);
    assert(next.face().expression() == Expression::Neutral);
}

static void testHeldDuringManualStop() {
    Unit8Servos4LegAdapter body;
    PostureMonitor posture;
    YadokariBot bot;
    bot.useBody(&body);
    bot.usePostureMonitor(&posture);
    assert(bot.begin(Config{}));
    auto sample = [&] { nowMs += 40; bot.update(); };

    // Lift the stationary robot while the manual stop still owns the legs.
    bot.handleControlCommand({ControlAction::StandNeutral});
    for (int i = 0; i < 20; ++i) sample();
    assert(bot.motion().isAtNeutral() && !bot.motion().isIdle());
    M5.Imu.data.accel.z = 1.12f;
    sample();
    sample();
    assert(posture.justLifted());
    for (int i = 0; i < 25; ++i) {
        const float sign = i % 2 ? 1 : -1;
        M5.Imu.data = {{0.012f * sign, 0, 1}, {0, 1.5f * sign, 0}};
        sample();
    }
    assert(posture.isHeld() && posture.hasRecentHandMotion());
    assert(!bot.motion().startSmallGesture(SmallGesture::Fidget));
    M5.Imu.data = {};
}

static void testWebSocketCallbacks() {
    using ws_test::receiveText;
    Config config;
    std::strcpy(config.wifiSsid, "callbacks");
    std::strcpy(config.wsHost, "callbacks.invalid");
    SpeakerOutput speaker;
    TestDisplay display;
    YadokariBot bot;
    bot.useSpeaker(&speaker);
    bot.useDisplay(&display);
    auto& ws = bot.websocket();
    static int first = 0, second = 0, connected = 0, ended = 0, finals = 0, tools = 0, stopped = 0;
    auto firstCb = [](const ResponseChunk&) { ++first; };
    auto secondCb = [](const ResponseChunk&) { ++second; };
    ws.onConnectionChange([](bool up) { connected += up ? 1 : -1; });
    ws.onResponseChunk(firstCb);
    ws.onFinalText([](const char*, const char*) { ++finals; });
    ws.onToolCall([](const char*) { ++tools; });
    ws.onStop([] { ++stopped; });
    assert(bot.begin(config));
    bot.update();
    WiFi.link = WL_CONNECTED;
    bot.update();
    auto tick = [&] { nowMs += 20; bot.update(); };
    assert(!bot.isResponding());
    receiveText(R"({"type":"start","transaction_id":"a"})");
    assert(bot.isResponding());
    assert(first == 1 && connected == 1);
    bot.onResponseChunk(firstCb);
    ws.onResponseChunk(secondCb);
    ws.onResponseEnd([](ResponseEnd) { ++ended; });
    const int queued = audio_test::enqueued, flushed = audio_test::flushed;
    receiveText(R"({"type":"chunk","transaction_id":"a","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"dance"}},"avatar_control_request":{"face_name":"angry"}})");
    tick();
    assert(first == 1 && second == 1 && audio_test::enqueued == queued + 1);
    assert(bot.motion().activeAction() == MotionAction::Dance && bot.face().expression() == Expression::Angry);
    receiveText(R"({"type":"tool_call","metadata":{"tool_call":{"name":"clock"}}})");
    receiveText(R"({"type":"final","transaction_id":"a","text":"done"})");
    assert(tools == 1);
    assert(finals == 1);
    assert(ended == 1);
    assert(audio_test::flushed == flushed + 1);
    assert(bot.isResponding());  // Draining the last audio packet.
    receiveText(R"({"type":"stop"})");
    tick();
    assert(!bot.isResponding());
    assert(stopped == 1 && !audio_test::pending && bot.face().expression() == Expression::Neutral);

    bot.onResponseChunk(firstCb);
    receiveText(R"({"type":"start","transaction_id":"b"})");
    assert(first == 2 && second == 1);
    ws.onResponseChunk(nullptr);
    ws.onResponseEnd(nullptr);
    const char* shown = R"({"type":"chunk","transaction_id":"b","avatar_control_request":{"face_name":"sleepy"},
        "metadata":{"display":{"duration_ms":250,"content":{"semantic":{"text":"hello"}}}}})";
    static int displays = 0;
    ws.onDisplayRequest([](const DisplayRequest&, JsonObjectConst) {
        ++displays;
        assert(displayRequests == displays);  // Internal display handling ran first.
    });
    receiveText(shown);
    assert(displays == 1 && displayRequests == 1 && bot.face().expression() == Expression::Sleepy);
    ws.onDisplayRequest(nullptr);
    receiveText(shown);
    assert(displays == 1 && displayRequests == 2 && first == 2 && second == 1);
    receiveText(R"({"type":"final","transaction_id":"b"})");
    tick();
    assert(ended == 1 && bot.face().expression() == Expression::Neutral);
    ws.disconnect();
    assert(connected == 0);
}

static void testPushToTalkCommands(MicrophoneInput& mic) {
    using namespace ws_test;
    Config config;
    std::strcpy(config.wifiSsid, "ptt");
    std::strcpy(config.wsHost, "ptt.invalid");
    std::strcpy(config.userId, "test\"user");
    SpeakerOutput speaker;
    BleController ble;
    YadokariBot bot;
    bot.useMicrophone(&mic);
    bot.useSpeaker(&speaker);
    ble.setMicrophoneSource(&mic);
    static int tags = 0;
    assert(bot.onControlTag("led", [](JsonObjectConst) { ++tags; }));
    assert(bot.addInput(&ble));
    assert(bot.begin(config));
    ble.handleConnect();
    auto command = [&](std::string_view text) {
        ble.handleCommandText(text.data(), text.size());
        bot.update();
    };
    auto until = [&](auto ready) {
        const auto limit = std::chrono::steady_clock::now() + 2s;
        while (!ready()) {
            assert(std::chrono::steady_clock::now() < limit);
            vTaskDelay(1);
        }
    };
    int sent = commands;
    auto quiet = [&] {
        const int target = loops + 2;
        until([&] { return loops >= target; });
        assert(commands == sent);
    };
    auto record = [&](int frames) {
        command("PTT 1");
        assert(mic.isPushToTalkActive() && mic.isMuted() && !bot.isMicMuted());
        M5.Mic.waitForRequest();
        for (int i = 0; i < frames; ++i) M5.Mic.finish(0x5555);
        quiet();
    };
    auto rejectedPress = [&] {
        command("PTT 1");
        assert(bot.isMicMuted() && !mic.isCapturing() && !M5.Mic.running);
        const auto& status = NimBLEDevice::server.service.characteristics.at(BleController::kMicrophoneCharUuid);
        const auto reports = status.notifications;
        bot.update();  // Even an unchanged mute state must be confirmed to the controller.
        assert(status.notifications == reports + 1 && status.lastNotification == std::string(1, 0));
        command("PTT 0");
    };
    auto withQueuedText = [&](auto whileQueued) {
        blockLoop = true;
        until([&] { return paused.load(); });
        assert(bot.invokeText("queued"));
        whileQueued();
        blockLoop = false;
        until([&] { return commands == sent + 1; });
        ++sent;
        assert(lastCommand.find("\"text\":\"queued\"") != std::string::npos);
        quiet();
    };
    auto checkInvoke = [&](size_t bytes) {
        until([&] { return commands == sent + 1; });
        ++sent;
        std::string envelope = lastCommand;
        // Inspect the large Base64 directly before parsing the small JSON envelope.
        std::string encoded(bytes / 3 * 4, 'V');
        if (bytes % 3 == 1) encoded += "VQ==";
        if (bytes % 3 == 2) encoded += "VVU=";
        const size_t pos = envelope.find(encoded);
        assert(pos != std::string::npos);
        envelope.erase(pos, encoded.size());
        JsonDocument doc;
        assert(!deserializeJson(doc, envelope));
        assert(doc["type"] == "invoke" && doc["audio_data"] == "" && doc["text"] == "");
        assert(doc["user_id"] == config.userId && doc["session_id"] == bot.websocket().sessionId());
        assert(doc["allow_merge"] == false && doc["wait_in_queue"] == true);
        assert(!mic.isCapturing() && bot.isMicMuted() && !M5.Mic.running);
        nowMs += 64;
        quiet();  // No generated silence after PTT.
    };

    rejectedPress();  // Offline.
    WiFi.link = WL_CONNECTED;
    bot.update();
    until([&] { return bot.isServerConnected(); });
    M5.Mic.failBegin = true;
    rejectedPress();
    M5.Mic.failBegin = false;

    // Interrupting playback after final must not silence the next anonymous response.
    receiveText(R"({"type":"start"})");
    receiveText(R"({"type":"chunk","audio_data":"ABAA8A=="})");
    receiveText(R"({"type":"final"})");
    assert(audio_test::pending);
    record(6);  // 192 ms, below minimum.
    command("PTT 0");
    assert(!mic.isCapturing() && !audio_test::pending);
    quiet();
    receiveText(R"({"type":"start"})");
    receiveText(R"({"type":"chunk","audio_data":"ABAA8A=="})");
    assert(audio_test::pending);
    // A late final still releases the speech cutoff after the watchdog fires.
    record(0);
    command("PTT 0");
    nowMs += 10000;
    bot.update();
    receiveText(R"({"type":"final"})");
    receiveText(R"({"type":"start"})");
    receiveText(R"({"type":"chunk","audio_data":"ABAA8A=="})");
    assert(audio_test::pending);
    receiveText(R"({"type":"stop"})");

    // PTT silences this response but preserves its first motion and control channel.
    receiveText(R"({"type":"start","transaction_id":"playing"})");
    receiveText(R"({"type":"chunk","transaction_id":"playing","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"stop"}},"avatar_control_request":{"face_name":"angry"}})");
    nowMs += 20;
    bot.update();
    assert(audio_test::pending && bot.face().expression() == Expression::Angry);
    const int flushes = audio_test::flushed;
    record(50);  // 1.6 s, above the ArduinoJson string limit after Base64.
    assert(!audio_test::pending && bot.face().expression() == Expression::Neutral);
    assert(!bot.invokeText("during recording"));
    command("PTT 0");
    checkInvoke(50 * 1024);
    command("PTT 0");
    quiet();
    receiveText(R"({"type":"chunk","transaction_id":"playing","audio_data":"ABAA8A==",
                    "metadata":{"motion":{"name":"forward"}},"control_tags":[{"name":"led","attributes":{}}]})");
    nowMs += 20;
    bot.update();
    assert(tags == 1 && !audio_test::pending);
    assert(bot.motion().activeAction() == MotionAction::Neutral);
    receiveText(R"({"type":"final","transaction_id":"playing"})");
    assert(audio_test::flushed == flushes);

    // A new response can play and move. A busy invoke slot must leave it alone.
    receiveText(R"({"type":"start","transaction_id":"next"})");
    receiveText(R"({"type":"chunk","transaction_id":"next","audio_data":"ABAA8A=="})");
    nowMs += 20;
    bot.update();
    assert(audio_test::pending && bot.motion().activeAction() == MotionAction::Talking);
    withQueuedText(rejectedPress);
    assert(audio_test::pending);
    // PTT and a pending explicit motion can both be applied in the same update.
    receiveText(R"({"type":"chunk","transaction_id":"next","metadata":{"motion":{"name":"forward"}}})");
    nowMs += 20;
    record(7);
    receiveText(R"({"type":"chunk","transaction_id":"next","audio_data":"ABAA8A=="})");
    bot.update();
    assert(!audio_test::pending && mic.isPushToTalkActive());
    assert(bot.motion().activeAction() == MotionAction::Move);
    ble.handleDisconnect();
    ble.handleConnect();
    bot.update();
    assert(!mic.isCapturing());
    quiet();

    // Changing mic mode cancels a submittable clip and releases its reservation.
    for (auto setting : {"MIC 0", "MIC TOGGLE", "MIC 1"}) {
        record(7);
        assert(bot.motion().activeAction() == MotionAction::Move);
        command(setting);
        assert(!mic.isPushToTalkActive());
        assert(bot.isMicMuted() == (std::string_view(setting) != "MIC 1"));
        command("PTT 0");
        command("MIC 0");
        quiet();
    }
    record(7);
    mic.stopCapture();
    bot.update();
    command("PTT 0");
    quiet();

    // The old recording must not cancel work accepted after a fast reconnect.
    record(7);
    online = false;
    until([&] { return !bot.isServerConnected(); });
    online = true;
    until([&] { return bot.isServerConnected(); });
    withQueuedText([&] {
        bot.update();
        assert(!mic.isCapturing());
        command("PTT 0");
    });

    nowMs = UINT32_MAX - 1000;
    record(7);
    nowMs += 30000;
    bot.update();
    checkInvoke(7 * 1024);
    command("PTT 0");
    quiet();

    for (bool accepted : {true, false}) {
        // A streaming mic stays on across both PTT edges.
        command("MIC 1");
        command("PTT 1");
        command("PTT 0");
        assert(!mic.isMuted() && !mic.isPushToTalkActive() && mic.isCapturing());
        M5.Mic.waitForRequest();
        M5.Mic.finish(123);
        until([&] { return commands == sent + 1; });
        ++sent;
        assert(lastCommand.find("\"type\":\"data\"") != std::string::npos);
        command("MIC 0");
        assert(!mic.isCapturing());
        quiet();
        // Finish the old VAD turn with silence. PTT audio cannot enter the stream.
        record(7);
        nowMs += 32;
        until([&] { return commands == sent + 1; });
        ++sent;
        assert(lastCommand.find(std::string(1366, 'A') + "==") != std::string::npos);
        command("PTT 0");
        // The submitted clip still owns the slot until the previous turn ends.
        assert(!bot.invokeText("during silence"));
        rejectedPress();
        quiet();
        if (accepted) receiveText(R"({"type":"accepted","transaction_id":"previous"})");
        else nowMs += 4000 - 32;
        checkInvoke(7 * 1024);
    }

    // The last 512-sample frame straddles the 480000-sample recording limit.
    record(937);
    std::fill_n(M5.Mic.pending.load(), M5.Mic.samples, 0x5555);
    M5.Mic.pending = nullptr;
    until([&] { return mic.isPushToTalkFull(); });
    bot.update();
    checkInvoke(960000);
    command("PTT 0");
    quiet();

    // A submitted clip waiting for the WS worker belongs only to the old session.
    record(7);
    blockLoop = true;
    until([&] { return paused.load(); });
    command("PTT 0");
    online = false;
    blockLoop = false;
    until([&] { return !bot.isServerConnected(); });
    online = true;
    until([&] { return bot.isServerConnected(); });
    quiet();

    // A submitted recording uses the short ping interval even before accepted.
    const int before = pings;
    record(7);
    command("PTT 0");
    checkInvoke(7 * 1024);
    nowMs += 1000;
    quiet();
    assert(pings == before + 1);

    record(0);  // Leave a recording open when the bot goes out of scope.
}

static void testPushToTalk() {
    MicrophoneInput mic;
    testPushToTalkCommands(mic);
    assert(mic.isReady() && !mic.isCapturing() && !mic.isPushToTalkActive() && !M5.Mic.running);
}

int main() {
    testOfflineProvisioning();
    testConfiguredStartup();
    testExternalBluetooth();
    testResponseControls();
    testManualFaces();
    testSpeechCompletion();
    testSpeechOverflow();
    testWsTransportSettings();
    testInvalidServoConfig();
    testWebSocketCallbacks();
    testPostureCallbacks();
    testHeldDuringManualStop();
    testPushToTalk();
    ws_test::join();
}
