#pragma once

#include "ResponseChunk.h"

#include <optional>

namespace yadokaribot {

// Tracks one AIAvatarKit response stream across successive JSON messages.
class ResponseStreamReader {
public:
    // Feed every message in order, including end events. Only start and chunk
    // yield a value. An end event closes the open response and calls onEnd once.
    // The caller owns the JSON document and decodes any PCM.
    std::optional<ResponseChunk> read(JsonObjectConst message, ResponseEndCallback onEnd = nullptr);
    // A transport with multiple listeners can dispatch the end event itself.
    std::optional<ResponseChunk> read(JsonObjectConst message, std::optional<ResponseEnd>& end);
    void reset();

private:
    // Accept early PCM on a fresh connection, never after an explicit end.
    enum class Stream { Initial, Open, AudioOnly, Closed };
    char transactionId_[65] = {};
    Stream stream_ = Stream::Initial;
    bool inAcknowledgement_ = false;
};

}  // namespace yadokaribot
