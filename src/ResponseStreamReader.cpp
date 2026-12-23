#include "ResponseStreamReader.h"

#include <cstring>

namespace yadokaribot {
namespace {

bool isNonEmptyCString(JsonString value) {
    return value.size() && std::strlen(value.c_str()) == value.size();
}

std::optional<ResponseEnd> readEnd(JsonObjectConst message, const char* transactionId) {
    const JsonVariantConst type = message["type"];
    // stop is session-wide. accepted names the next transaction.
    if (type == "stop" || type == "accepted") return ResponseEnd::Interrupted;

    const JsonVariantConst id = message["transaction_id"];
    const bool matches = transactionId[0] ? id.as<JsonString>() == transactionId : id.isNull();
    if (!matches) return std::nullopt;
    if (type == "canceled" || type == "cancelled" || type == "error") return ResponseEnd::Interrupted;
    // AIAvatarKit replaces final with vision when it requests an image.
    if (type == "final" || type == "vision") {
        return message["metadata"]["interrupted"] == true ? ResponseEnd::Interrupted : ResponseEnd::Finished;
    }
    return std::nullopt;
}

void readAudioFormat(JsonObjectConst metadata, ResponseChunk& chunk) {
    const JsonObjectConst audio = metadata["audio_format"];
    const JsonObjectConst pcm = metadata["pcm_format"];
    chunk.sampleRate = audio["sample_rate"] | pcm["sample_rate"] | 16000;
    chunk.channels = audio["channels"] | pcm["channels"] | 1;
    chunk.bitsPerSample = audio["bits_per_sample"] | pcm["bits_per_sample"] | 16;
}

void readFace(JsonObjectConst request, ResponseChunk& chunk) {
    const JsonString name = request["face_name"].as<JsonString>();
    if (isNonEmptyCString(name)) chunk.faceName = name.c_str();
    chunk.faceDurationSec = request["face_duration"] | 2.0f;
}

IncomingMotion readMotion(JsonObjectConst motion) {
    const JsonString name = motion["name"].as<JsonString>();
    if (!isNonEmptyCString(name)) return {};
    const JsonVariantConst duration = motion["duration_ms"];
    if (duration.isUnbound()) return {name.c_str()};
    const uint32_t ms = duration.as<uint32_t>();
    // Only the application knows if this name resolves to a stop, which ignores duration.
    return {name.c_str(), ms, duration.is<uint32_t>() && ms > 0};
}

}  // namespace

void ResponseStreamReader::reset() {
    transactionId_[0] = '\0';
    stream_ = Stream::Initial;
    inAcknowledgement_ = false;
}

std::optional<ResponseChunk> ResponseStreamReader::read(JsonObjectConst message, ResponseEndCallback onEnd) {
    std::optional<ResponseEnd> end;
    auto chunk = read(message, end);
    if (end && onEnd) onEnd(*end);
    return chunk;
}

std::optional<ResponseChunk> ResponseStreamReader::read(JsonObjectConst message, std::optional<ResponseEnd>& end) {
    end.reset();
    const JsonVariantConst type = message["type"];
    if (type != "start" && type != "chunk") {
        if (stream_ == Stream::Closed) return std::nullopt;
        const bool forceStop = type == "stop" && message["metadata"]["force_stop"] == true;
        if (stream_ == Stream::Initial) {
            // A stop can also interrupt unpaired PCM. There is no open
            // response to report to onResponseEnd in this case.
            if (type == "stop" && !forceStop) stream_ = Stream::Closed;
            return std::nullopt;
        }
        // AIAvatarKit flushes queued speech before sending a guardrail message
        // and final under the same ID. onStop handles the playback interruption.
        if (forceStop) {
            stream_ = Stream::AudioOnly;
            return std::nullopt;
        }
        // Retain the ID so duplicate starts and late chunks stay closed.
        end = readEnd(message, transactionId_);
        if (end) stream_ = Stream::Closed;
        return std::nullopt;
    }

    ResponseChunk chunk;
    chunk.type = type.as<const char*>();
    const JsonObjectConst metadata = message["metadata"];
    // Speech and face data are independent of motion and custom tag eligibility.
    readAudioFormat(metadata, chunk);
    readFace(message["avatar_control_request"], chunk);

    const JsonString id = message["transaction_id"].as<JsonString>();
    if (type == "start") {
        if (id.size() >= sizeof(transactionId_) || !isNonEmptyCString(id)) {
            // Legacy start/final pairs without IDs can signal completion but
            // never authorize motion or custom controls.
            const bool anonymous = !transactionId_[0] && message["transaction_id"].isNull();
            reset();
            stream_ = anonymous ? Stream::AudioOnly : Stream::Closed;
            chunk.staleResponse = !anonymous;
        } else if (id != transactionId_) {
            std::memcpy(transactionId_, id.c_str(), id.size() + 1);
            stream_ = Stream::Open;
            inAcknowledgement_ = false;
            chunk.startsResponse = true;
            chunk.recognizedText = metadata["recognized_text"].as<const char*>();
        } else {
            chunk.staleResponse = stream_ == Stream::Closed;
        }
        return chunk;
    }
    if (stream_ == Stream::Closed || !transactionId_[0] || id != transactionId_) {
        chunk.staleResponse = stream_ == Stream::Closed || (transactionId_[0] && id.size());
        return chunk;
    }
    if (stream_ == Stream::AudioOnly || metadata["is_guardrail_triggered"] == true) return chunk;

    // Untagged PCM inherits the ack flag until an answer arrives. Only the
    // ack message itself blocks controls, so silent commands can still follow.
    const JsonVariantConst tag = message["voice_text_tag"];
    if (tag == "ack") {
        inAcknowledgement_ = true;
        chunk.isAcknowledgement = true;
        return chunk;
    }
    if (!tag.isNull() && tag != "answer") return chunk;
    if (tag == "answer") inAcknowledgement_ = false;

    chunk.isAcknowledgement = inAcknowledgement_;
    chunk.motion = readMotion(metadata["motion"]);
    chunk.controlTags = message["control_tags"].as<JsonArrayConst>();
    return chunk;
}

}  // namespace yadokaribot
