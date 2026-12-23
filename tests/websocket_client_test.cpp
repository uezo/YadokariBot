// c++ -std=c++17 -pthread -Itests/host/network -Itests/host/microphone -Itests/host -Isrc -Iexamples/firmware/.pio/libdeps/atoms3r-cam/ArduinoJson/src tests/websocket_client_test.cpp src/WebSocketClient.cpp src/ResponseStreamReader.cpp src/MicrophoneInput.cpp -o /tmp/ws_test && /tmp/ws_test
#include "WebSocketClient.h"
#include <M5Unified.h>

#include <atomic>
#include <cassert>
#include <chrono>
#include <string>
#include <thread>

using namespace yadokaribot;
using namespace ws_test;

static std::atomic<uint32_t> nowMs{100};
unsigned long millis() { return nowMs.load(); }

template<class Predicate>
void waitFor(Predicate ready) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!ready()) {
        assert(std::chrono::steady_clock::now() < limit);
        vTaskDelay(1);
    }
}

static void testResponseEnd() {
    WebSocketClient client;
    static std::string events;
    client.onResponseEnd([](ResponseEnd reason) {
        events += reason == ResponseEnd::Finished ? "finished " : "interrupted ";
    });
    client.onFinalText([](const char* text, const char*) { if (text) events += text; });
    client.onStop([] { events += "stop "; });
    client.onResponseChunk([](const ResponseChunk& chunk) {
        if (chunk.pcmData) {
            assert(chunk.staleResponse && chunk.pcmSamples == 2 && chunk.faceName);
            events += "late ";
        }
    });
    assert(client.begin("server", 443, "/ws", "bot"));
    receiveText(R"({"type":"start","transaction_id":"a"})");
    receiveText(R"({"type":"final","transaction_id":"other","text":"old "})");
    receiveText(R"({"type":"final","transaction_id":"a","text":"done "})");
    receiveText(R"({"type":"final","transaction_id":"a","text":"repeat "})");
    // A standalone listener still receives the original text, PCM and face.
    receiveText(R"({"type":"chunk","transaction_id":"a","audio_data":"ABAA8A==",
                    "avatar_control_request":{"face_name":"joy"}})");
    assert(events == "old finished done repeat late ");
    events.clear();
    receiveText(R"({"type":"stop"})");
    receiveText(R"({"type":"start","transaction_id":"b"})");
    receiveText(R"({"type":"stop"})");
    receiveText(R"({"type":"final","transaction_id":"b","text":"","metadata":{"interrupted":true}})");
    assert(events == "stop interrupted stop ");

    // A local stop must close the reader even if the server never echoes it.
    events.clear();
    receiveText(R"({"type":"start","transaction_id":"c"})");
    const auto previous = commands.load();
    client.sendStop();
    waitFor([&] { return commands > previous; });
    receiveText(R"({"type":"chunk","transaction_id":"c","audio_data":"ABAA8A==",
                    "avatar_control_request":{"face_name":"joy"}})");
    receiveText(R"({"type":"final","transaction_id":"c"})");
    assert(events == "interrupted stop late ");
    receiveText(R"({"type":"stop"})");
    receiveText(R"({"type":"start","transaction_id":"d"})");
    receiveText(R"({"type":"final","transaction_id":"d"})");
    assert(events == "interrupted stop late stop finished ");
    client.end();
}

static void testPingSchedule() {
    WebSocketClient client;
    nowMs = UINT32_MAX - 5500;
    assert(client.begin("server", 443, "/ws", "bot"));
    waitFor([&] { return client.isConnected(); });
    int count = pings;
    auto advance = [&](uint32_t ms, int expected) {
        nowMs += ms;
        const int target = loops + 2;
        waitFor([&] { return loops >= target; });
        count += expected;
        assert(pings == count);
    };
    advance(4999, 0);
    advance(1, 1);
    assert(client.sendInvoke("hello"));
    advance(0, 0);
    advance(999, 0);  // millis() wrapped while waiting for acceptance.
    advance(1, 1);
    receiveText(R"({"type":"accepted","transaction_id":"a"})");
    receiveText(R"({"type":"start","transaction_id":"a"})");
    advance(700, 0);
    receiveText(R"({"type":"chunk","transaction_id":"a"})");
    receiveText(R"({"type":"final","transaction_id":"old"})");
    advance(300, 1);  // Neither incoming audio nor a stale final postpones the ping.
    receiveText(R"({"type":"final","transaction_id":"a"})");
    receiveText(R"({"type":"chunk","transaction_id":"a"})");
    advance(4999, 0);
    advance(1, 1);

    // A server-initiated turn and cancellation before start.
    receiveText(R"({"type":"accepted","transaction_id":"b"})");
    advance(1000, 1);
    receiveText(R"({"type":"canceled","transaction_id":"b"})");
    advance(4999, 0);
    advance(1, 1);
    receiveText(R"({"type":"start","transaction_id":"c"})");
    advance(59000, 1);  // Missed intervals don't cause bursts.
    receiveText(R"({"type":"chunk","transaction_id":"c"})");
    advance(1000, 1);
    advance(58000, 1);
    advance(1000, 0);  // No final or further activity for 60 seconds.
    advance(4000, 1);

    receiveText(R"({"type":"accepted","transaction_id":"d"})");
    advance(1000, 1);
    client.sendStop();
    advance(0, 0);
    advance(4999, 0);
    advance(1, 1);
    // Failed ping uses the existing reconnect path, with a fresh idle clock.
    const int connections = starts;
    receiveText(R"({"type":"accepted","transaction_id":"e"})");
    failNextPing = true;
    advance(1000, 1);
    waitFor([&] { return starts == connections + 1 && client.isConnected(); });
    advance(4999, 0);
    advance(1, 1);
    client.end();
}

static void testMicrophoneUpload() {
    MicrophoneInput mic;
    assert(mic.begin(true));
    WebSocketClient client;
    client.setAudioSource(&mic);
    assert(client.begin("server", 443, "/ws", "bot"));
    waitFor([&] { return client.isConnected(); });

    // Freeze firmware time between steps. Two loop entries guarantee that at least
    // one complete upload pass has observed the new time and microphone state.
    auto advance = [](uint32_t ms) {
        nowMs += ms;
        const int target = loops.load() + 2;
        waitFor([&] { return loops >= target; });
    };
    int sent = commands.load();
    auto quiet = [&](uint32_t ms = 32) {
        advance(ms);
        assert(commands == sent);
    };
    // Base64 of 512 PCM16 samples (1024 bytes), each either 0x5555 or 0.
    const std::string voice = std::string(1365, 'V') + "Q==";
    const std::string silence = std::string(1366, 'A') + "==";
    auto expectFrame = [&](const std::string& encoded) {
        assert(commands == sent + 1);
        ++sent;
        JsonDocument frame;
        assert(!deserializeJson(frame, lastCommand));
        assert(frame["type"] == "data" && frame["session_id"] == client.sessionId());
        assert(frame["audio_data"] == encoded);
    };
    auto capture = [&] {
        mic.setMuted(false);
        assert(mic.startCapture());
        M5.Mic.waitForRequest();
        assert(M5.Mic.samples == 512 && M5.Mic.settings.sample_rate == 16000);
    };
    auto speak = [&] {
        capture();
        M5.Mic.finish(0x5555);
        advance(0);
        expectFrame(voice);
    };
    auto release = [&] {
        mic.setMuted(true);
        assert(!mic.isCapturing() && !M5.Mic.running);
        quiet(0);
        quiet(31);
        advance(1);
        expectFrame(silence);
    };

    // Startup, an empty hold, a failed write and an I2S handoff have no silence tail.
    quiet();
    capture();
    quiet();
    mic.setMuted(true);
    quiet(0);
    quiet();
    failNextCommand = true;
    speak();
    mic.setMuted(true);
    quiet(0);
    quiet();
    speak();
    mic.stopCapture();
    quiet(0);
    quiet();

    speak();
    release();
    // A delayed barge-in event stops old playback, not this microphone turn.
    receiveText(R"({"type":"stop"})");
    quiet(31);
    advance(1);
    expectFrame(silence);
    receiveText(R"({"type":"accepted","transaction_id":"turn"})");
    quiet(64);

    // Resuming capture cancels the old silence even before a fresh frame arrives.
    speak();
    release();
    capture();
    quiet(64);
    M5.Mic.finish(0x5555);
    advance(0);
    expectFrame(voice);
    release();
    online = false;
    waitFor([&] { return !client.isConnected(); });
    online = true;
    waitFor([&] { return client.isConnected(); });
    quiet(64);

    // No server reply: silence is bounded even when millis() wraps around.
    nowMs = UINT32_MAX - 100;
    speak();
    release();
    for (int ms = 64; ms < 4000; ms += 32) {
        advance(32);
        expectFrame(silence);
    }
    quiet();
    quiet(4000);
    client.end();
}

int main() {
    WebSocketClient client, other;
    static std::atomic<int> up{0}, down{0}, accepted{0}, stops{0};
    client.onConnectionChange([](bool connected) { ++(connected ? up : down); });
    client.onAccepted([] { ++accepted; });
    client.onStop([] { ++stops; });
    static int chunks = 0, pcmChunks = 0;
    static bool newResponse, ack, motion;
    client.onResponseChunk([](const ResponseChunk& chunk) {
        ++chunks;
        newResponse = chunk.startsResponse;
        ack = chunk.isAcknowledgement;
        motion = chunk.motion.name != nullptr;
        if (chunk.pcmData) {
            ++pcmChunks;
            assert(chunk.sampleRate == 24000 && chunk.channels == 1 && chunk.bitsPerSample == 16);
            assert(chunk.pcmSamples == 2 && chunk.pcmData[0] == 4096 && chunk.pcmData[1] == -4096);
            assert(chunk.amplitude == 0.5f);
        } else {
            assert(!chunk.pcmSamples && !chunk.amplitude);
        }
    });
    auto start = [&] { return client.begin("server", 443, "/ws", "bot"); };
    auto competingStart = [&] { return other.begin("another", 80, "/", "other", false); };

    assert(!client.begin("", 80, "/", "bot") && !client.begin("server", 0, "/", "bot"));
    failTask = true;
    assert(!start() && !client.isRunning());
    failTask = false;

    // A connect that completes after cancellation must never publish its session.
    blockLoop = true;
    assert(start());
    waitFor([] { return paused.load(); });
    assert(client.isRunning() && !client.isConnected() && !start() && !competingStart());
    client.requestStop();
    queueText(R"({"type":"accepted"})");
    assert(client.isRunning() && !start() && !competingStart());
    blockLoop = false;
    client.end();
    assert(!client.isRunning() && !starts && !up && !down && !accepted);

    // A normal server disconnect keeps the worker, dropping the previous session's queue.
    assert(start());
    waitFor([] { return up == 1; });
    const char* first = R"({"type":"start","transaction_id":"one"})";
    receiveText(first);
    assert(chunks == 1 && newResponse);
    receiveText(R"({"type":"chunk","transaction_id":"one","voice_text_tag":"ack"})");
    receiveText(R"({"type":"chunk","transaction_id":"one","audio_data":"ABAA8A==",
                    "metadata":{"pcm_format":{"sample_rate":24000}}})");
    assert(chunks == 3 && pcmChunks == 1 && ack && !newResponse);
    receiveText(R"({"type":"chunk","transaction_id":"one","audio_data":"!!!!"})");
    assert(chunks == 4 && pcmChunks == 1 && ack);

    blockLoop = true;
    waitFor([] { return paused.load(); });
    assert(client.sendInvoke("old"));
    client.sendStop();
    online = false;
    blockLoop = false;
    waitFor([] { return down == 1; });
    assert(client.isRunning() && !client.isConnected() && !client.sendInvoke("offline"));
    online = true;
    waitFor([] { return up == 2; });
    assert(tasks == 2 && begins == 2 && starts == 2 && !commands && stops == 1);
    // The same transaction ID starts fresh only after a new start on this connection.
    const char* move = R"({"type":"chunk","transaction_id":"one","metadata":{"motion":{"name":"forward"}}})";
    receiveText(move);
    assert(chunks == 5 && !motion && !ack);
    receiveText(first);
    assert(newResponse);
    receiveText(move);
    assert(chunks == 7 && motion && !ack);
    // One pending invoke. The byte limit must not split a UTF-8 character.
    blockLoop = true;
    waitFor([] { return paused.load(); });
    const std::string fits = std::string(252, 'x') + "灯";
    assert(!client.sendInvoke(nullptr));
    assert(!client.sendInvoke((std::string(253, 'x') + "灯").c_str()));
    assert(client.sendInvoke(fits.c_str()));
    assert(!client.sendInvoke("replacement"));
    blockLoop = false;
    waitFor([] { return commands == 1; });
    JsonDocument sent;
    assert(!deserializeJson(sent, lastCommand) && sent["text"] == fits);
    assert(client.sendInvoke("new"));
    waitFor([] { return commands == 2; });
    assert(!deserializeJson(sent, lastCommand) && sent["text"] == "new");

    // A stop also cancels commands queued while the transport is busy.
    blockLoop = true;
    waitFor([] { return paused.load(); });
    client.sendStop();
    assert(client.sendInvoke("cancel"));
    client.requestStop();
    assert(!client.isConnected() && !client.sendInvoke("late"));
    queueText(R"({"type":"accepted"})");
    blockLoop = false;
    client.end();
    assert(down == 2 && stops == 2 && !accepted && commands == 2);

    // end() from a receiver callback must never wait on itself.
    static WebSocketClient* receiver = &client;
    client.onAccepted([] { ++accepted; receiver->end(); });
    queueText(R"({"type":"accepted"})");
    assert(start());
    waitFor([&] { return !client.isRunning(); });
    assert(up == 3 && down == 3 && accepted == 1 && commands == 2);

    // The opening message can block too. No successful connection has been announced yet.
    blockStart = true;
    assert(start());
    waitFor([] { return starts == 4; });
    assert(!client.isConnected());
    client.requestStop();
    blockStart = false;
    client.end();
    assert(up == 3 && down == 3);

    // The owner cannot destroy the client before a blocking loop returns, even
    // after the old 300 ms timeout elapses.
    blockLoop = true;
    std::atomic<bool> destroying{false}, destroyed{false};
    std::thread owner([&] {
        {
            WebSocketClient temporary;
            assert(temporary.begin("server", 80, "/", "bot", false));
            waitFor([] { return paused.load(); });
            destroying = true;
        }
        destroyed = true;
    });
    waitFor([&] { return destroying.load(); });
    vTaskDelay(400);
    assert(!destroyed && !competingStart());
    blockLoop = false;
    owner.join();
    assert(destroyed && competingStart());
    other.disconnect();
    assert(!other.isRunning());
    testResponseEnd();
    testPingSchedule();
    testMicrophoneUpload();
    join();
}
