// c++ -std=c++17 -Isrc -Iexamples/firmware/.pio/libdeps/atoms3r-cam/ArduinoJson/src tests/control_tag_test.cpp src/ResponseStreamReader.cpp -o /tmp/control_tag_test
#include "ControlTagRouter.h"
#include "ResponseStreamReader.h"

#include <cassert>
#include <string>

using namespace yadokaribot;

static std::string calls;

static void light(JsonObjectConst attributes) {
    calls += attributes["name"] | "?";
}

int main() {
    ControlTagRouter router;
    assert(!router.onControlTag(nullptr, light));
    assert(!router.onControlTag("", light));
    assert(!router.onControlTag("led", nullptr));
    assert(router.onControlTag("led", [](JsonObjectConst) { assert(false); }));
    assert(router.onControlTag("led", light));
    assert(router.onControlTag("bell", [](JsonObjectConst) { calls += '!'; }));

    ResponseStreamReader reader;
    JsonDocument message;
    auto receive = [&](const char* json) {
        assert(!deserializeJson(message, json));
        const auto chunk = reader.read(message.as<JsonObjectConst>());
        if (chunk) router.dispatch(chunk->controlTags);
        return chunk;
    };
    const char* start = R"({"type":"start","transaction_id":"x","control_tags":[{"name":"bell","attributes":{}}]})";
    const char* silent = R"({"type":"chunk","transaction_id":"x","control_tags":[{"name":"bell","attributes":{}}]})";
    assert(receive(silent));
    const auto first = receive(start);
    assert(first && first->startsResponse);
    receive(R"({"type":"chunk","transaction_id":"y","control_tags":[{"name":"bell","attributes":{}}]})");
    receive(R"({"type":"chunk","transaction_id":"x","voice_text_tag":"ack","control_tags":[{"name":"bell","attributes":{}}]})");
    receive(R"({"type":"chunk","transaction_id":"x","metadata":{"is_guardrail_triggered":true},"control_tags":[{"name":"bell","attributes":{}}]})");
    assert(calls.empty());

    // A silent command followed by a descriptor with independent motion and custom tags.
    const auto untagged = receive(silent);
    assert(untagged && untagged->isAcknowledgement && calls == "!");
    const auto answer = receive(R"({"type":"chunk","transaction_id":"x","voice_text_tag":"answer",
        "avatar_control_request":{"face_name":"joy"},
        "metadata":{"motion":{"name":"dance"}},"control_tags":[
        {"name":"led","attributes":{"name":"candle"}}, {"name":"unknown","attributes":{}},
        null, {"name":"led\u0000extra","attributes":{}}, {"name":"led"}, {"name":"led","attributes":[]},
        {"name":"bell","attributes":{}}, {"name":"led","attributes":{"name":"off"}}]})");
    assert(answer && !answer->isAcknowledgement && !answer->pcmData && !answer->pcmSamples);
    assert(answer->faceName && std::string(answer->faceName) == "joy");
    assert(answer->motion.name && std::string(answer->motion.name) == "dance");
    assert(calls == "!candle!off");
    receive(R"({"type":"chunk","transaction_id":"x","audio_data":"AA=="})");
    assert(!receive(R"({"type":"final","transaction_id":"x","control_tags":[{"name":"bell","attributes":{}}]})"));
    assert(receive(silent));
    assert(calls == "!candle!off");
}
