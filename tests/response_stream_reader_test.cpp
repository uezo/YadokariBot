// c++ -std=c++17 -Isrc -Iexamples/firmware/.pio/libdeps/atoms3r-cam/ArduinoJson/src tests/response_stream_reader_test.cpp src/ResponseStreamReader.cpp -o /tmp/response_stream_reader_test
#include "ResponseStreamReader.h"

#include <cassert>
#include <cstring>
#include <string>

using namespace yadokaribot;

int main() {
    ResponseStreamReader reader;
    JsonDocument doc;  // All strings and tags are borrowed until the next read().
    static std::optional<ResponseEnd> ended;
    auto read = [&](const std::string& json) {
        assert(!deserializeJson(doc, json));
        ended.reset();
        return reader.read(doc.as<JsonObjectConst>(), [](ResponseEnd reason) {
            assert(!ended);
            ended = reason;
        });
    };
    auto receive = [&](const std::string& json) {
        const auto chunk = read(json);
        assert(chunk && chunk->type && doc["type"] == chunk->type);
        return *chunk;
    };
    const char* start = R"({"type":"start","transaction_id":"one"})";
    const char* forward = R"({"type":"chunk","transaction_id":"one","voice_text_tag":"answer",
        "metadata":{"motion":{"name":"forward","duration_ms":2000}},
        "avatar_control_request":{"face_name":"joy"}})";
    // Audio format and face are independent of the control transaction, even on start.
    const auto early = receive(forward);
    assert(!early.startsResponse && !early.motion.name && !early.staleResponse);
    assert(early.faceName && std::strcmp(early.faceName, "joy") == 0 && early.faceDurationSec == 2.0f);
    assert(early.sampleRate == 16000 && early.channels == 1 && early.bitsPerSample == 16);
    const auto first = receive(R"({"type":"start","transaction_id":"one",
        "metadata":{"motion":{"name":"dance"},"audio_format":{"sample_rate":24000,"channels":2},
                    "pcm_format":{"sample_rate":8000,"bits_per_sample":24}},
        "avatar_control_request":{"face_name":"smile","face_duration":1.25}})");
    assert(first.startsResponse && !first.motion.name && !first.staleResponse);
    assert(first.faceName && std::strcmp(first.faceName, "smile") == 0 && first.faceDurationSec == 1.25f);
    assert(first.sampleRate == 24000 && first.channels == 2 && first.bitsPerSample == 24);
    const auto other = receive(R"({"type":"chunk","transaction_id":"other",
        "metadata":{"motion":{"name":"sit"},"pcm_format":{"sample_rate":8000,"channels":2}},
        "avatar_control_request":{"face_name":"joy"}})");
    assert(!other.startsResponse && !other.motion.name && other.sampleRate == 8000 && other.channels == 2);
    assert(other.staleResponse && other.faceName && std::strcmp(other.faceName, "joy") == 0);
    const auto malformed = receive(R"({"type":"chunk","metadata":{"motion":{"name":"sit"},
        "audio_format":{"sample_rate":"bad","channels":false,"bits_per_sample":null}},
        "avatar_control_request":{"face_name":"joy\u0000bad","face_duration":"bad"}})");
    assert(!malformed.staleResponse && !malformed.motion.name && !malformed.faceName && malformed.faceDurationSec == 2.0f);
    assert(malformed.sampleRate == 16000 && malformed.channels == 1 && malformed.bitsPerSample == 16);

    assert(!read("{}") && !read(R"({"type":123})"));
    assert(!receive(R"({"type":"chunk","transaction_id":"one\u0000bad","metadata":{"motion":{"name":"sit"}}})").motion.name);
    assert(!read(R"({"type":"final","transaction_id":"one\u0000bad"})"));
    assert(receive(forward).motion.name);
    assert(!read(R"({"type":"tool_call","transaction_id":"one","metadata":{"motion":{"name":"dance"}}})"));
    assert(!receive(R"({"type":"chunk","transaction_id":"one","text":"<motion name='forward' />"})").motion.name);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","avatar_control_request":{"animation_name":"dance"}})").motion.name);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","voice_text_tag":"ack","metadata":{"motion":{"name":"sit"}}})").motion.name);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","voice_text_tag":"other","metadata":{"motion":{"name":"sit"}}})").motion.name);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","metadata":{"is_guardrail_triggered":true,"motion":{"name":"sit"}}})").motion.name);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","metadata":{"motion":{"name":"forward\u0000bad"}}})").motion.name);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","metadata":{"motion":{"name":123}}})").motion.name);

    // Unknown names must reach the app, which owns aliases and accepts the first valid one.
    const auto alias = receive(R"({"type":"chunk","transaction_id":"one","metadata":{"motion":{"name":"MyAlias"}}})").motion;
    assert(alias.name && std::strcmp(alias.name, "MyAlias") == 0);
    assert(alias.validDuration && alias.durationMs == 0);
    const std::string timed = R"({"type":"chunk","transaction_id":"one","metadata":{"motion":{"name":"forward","duration_ms":)";
    for (const char* invalid : {"0", "-1", "true", "null", "1.5", "4294967296", "\"1000\""}) {
        const auto motion = receive(timed + invalid + "}}}").motion;
        assert(motion.name && !motion.validDuration);
    }
    const auto longest = receive(timed + "4294967295}}}").motion;
    assert(longest.validDuration && longest.durationMs == UINT32_MAX);
    const auto move = receive(forward);
    assert(move.motion.name && std::strcmp(move.motion.name, "forward") == 0);
    assert(move.motion.validDuration && move.motion.durationMs == 2000 && !move.startsResponse);
    const auto duplicate = receive(start);
    assert(!duplicate.motion.name && !duplicate.startsResponse);  // Duplicate start must not rearm a motion.

    // stop and accepted close the current stream even without a matching transaction.
    for (const char* end : {"final", "vision", "canceled", "cancelled", "error", "stop", "accepted"}) {
        const auto prefix = std::string(R"({"type":")") + end + '"';
        const bool global = std::strcmp(end, "stop") == 0 || std::strcmp(end, "accepted") == 0;
        const bool finished = std::strcmp(end, "final") == 0 || std::strcmp(end, "vision") == 0;
        for (auto suffix : {R"(,"transaction_id":"other"})", "}"}) {
            reader.reset();
            assert(receive(start).startsResponse);
            assert(!read(prefix + suffix));
            assert(global ? ended == ResponseEnd::Interrupted : !ended);
            assert((receive(forward).motion.name != nullptr) == !global);
        }
        reader.reset();
        assert(receive(start).startsResponse);
        assert(!read(prefix + R"(,"transaction_id":"one"})"));
        assert(ended == (finished ? ResponseEnd::Finished : ResponseEnd::Interrupted));
        assert(!read(prefix + R"(,"transaction_id":"one"})") && !ended);
        const auto late = receive(forward);
        assert(late.staleResponse && !late.motion.name && late.faceName);
        const auto repeated = receive(start);
        assert(repeated.staleResponse && !repeated.startsResponse);
        assert(!receive(forward).motion.name);
    }

    // A stop before start has no response to close. A final for an interrupted
    // transaction can arrive empty and must not count as a normal completion.
    reader.reset();
    assert(!read(R"({"type":"accepted","transaction_id":"one"})") && !ended);
    assert(!read(R"({"type":"stop"})") && !ended);
    assert(receive(R"({"type":"chunk","audio_data":"AAABAA=="})").staleResponse);
    assert(receive(start).startsResponse);
    assert(!read(R"({"type":"final","transaction_id":"one","metadata":{"interrupted":true}})"));
    assert(ended == ResponseEnd::Interrupted);
    assert(!read(R"({"type":"stop"})") && !ended);
    assert(receive(R"({"type":"chunk","audio_data":"AAABAA=="})").staleResponse);

    // A force stop clears old audio before the server sends its guardrail
    // message. It keeps the same transaction but must not re-enable controls.
    reader.reset();
    assert(receive(start).startsResponse);
    assert(!read(R"({"type":"stop","metadata":{"force_stop":true}})") && !ended);
    const auto replacement = receive(forward);
    assert(!replacement.staleResponse && !replacement.motion.name);
    assert(!read(R"({"type":"final","transaction_id":"one"})") && ended == ResponseEnd::Finished);

    // Legacy messages can be paired without authorizing untracked controls.
    reader.reset();
    assert(!receive(R"({"type":"start"})").startsResponse);
    const auto legacy = receive(R"({"type":"chunk","metadata":{"motion":{"name":"sit"}}})");
    assert(!legacy.motion.name && !legacy.staleResponse);
    assert(!read(R"({"type":"final","transaction_id":"other"})") && !ended);
    assert(!read(R"({"type":"final"})") && ended == ResponseEnd::Finished);
    assert(receive(R"({"type":"chunk","audio_data":"AAABAA=="})").staleResponse);
    receive(R"({"type":"start"})");
    assert(!receive(R"({"type":"chunk","audio_data":"AAABAA=="})").staleResponse);
    assert(!read(R"({"type":"stop"})") && ended == ResponseEnd::Interrupted);
    assert(receive(R"({"type":"chunk","audio_data":"AAABAA=="})").staleResponse);
    assert(receive(start).startsResponse);
    assert(!receive(R"({"type":"start"})").startsResponse);
    assert(!read(R"({"type":"final"})") && !ended);

    reader.reset();
    receive(start);
    reader.reset();  // Disconnect
    assert(!receive(forward).motion.name);
    assert(receive(start).startsResponse);
    const auto replaced = receive(R"({"type":"start","transaction_id":"two","metadata":{"motion":{"name":"dance"}}})");
    assert(replaced.startsResponse && !replaced.motion.name && !receive(forward).motion.name);
    for (auto bad : {R"({"type":"start","transaction_id":"one\u0000bad"})",
                     R"({"type":"start","transaction_id":""})", R"({"type":"start"})"}) {
        assert(receive(start).startsResponse);
        assert(!receive(bad).startsResponse);
        assert(!receive(forward).motion.name);
    }
    const auto id = std::string(61, 'x') + "あ";  // 64 UTF-8 bytes
    const auto maxStart = R"({"type":"start","transaction_id":")" + id;
    const auto maxChunk = R"({"type":"chunk","transaction_id":")" + id + R"(","metadata":{"motion":{"name":"sit"}}})";
    assert(receive(maxStart + "\"}").startsResponse);
    assert(receive(maxChunk).motion.name);
    assert(!receive(maxStart + "x\"}").startsResponse);
    assert(!receive(maxChunk).motion.name);

    // Only the descriptor is tagged. Audio may arrive much later, without a tag.
    const char* ack = R"({"type":"chunk","transaction_id":"one","voice_text_tag":"ack",
        "metadata":{"audio_id":"a","motion":{"name":"forward"}}})";
    const char* pcm = R"({"type":"chunk","transaction_id":"one","voice_text_tag":null,
        "metadata":{"audio_id":"a"},"audio_data":"AAABAA=="})";
    assert(receive(start).startsResponse);
    const auto header = receive(ack);
    assert(header.isAcknowledgement && !header.motion.name);
    const auto audio = receive(pcm);
    assert(audio.isAcknowledgement && !audio.pcmData && !audio.pcmSamples);  // Transport decodes PCM.
    assert(!receive(start).startsResponse);
    receive(R"({"type":"chunk","transaction_id":"other","voice_text_tag":"answer"})");
    assert(receive(pcm).isAcknowledgement);
    const auto answer = receive(forward);
    assert(answer.motion.name && !answer.isAcknowledgement);
    assert(!receive(R"({"type":"chunk","transaction_id":"one","metadata":{"audio_id":"b"},
        "audio_data":"AAABAA=="})").isAcknowledgement);
    receive(ack);
    receive(R"({"type":"start","transaction_id":"two"})");
    assert(!receive(R"({"type":"chunk","transaction_id":"two","audio_data":"AAABAA=="})").isAcknowledgement);
    receive(start);
    receive(ack);
    reader.reset();
    receive(start);
    assert(!receive(pcm).isAcknowledgement);
}
