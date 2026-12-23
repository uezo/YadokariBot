#pragma once

#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>

namespace yadokaribot {

// The bot resolves this server name against the application's aliases.
struct IncomingMotion {
    const char* name = nullptr;
    uint32_t durationMs = 0;  // Zero when omitted.
    bool validDuration = true;
};

// One start or chunk message, including those with no PCM. Strings and tags
// borrow from the JSON document. Decoded PCM borrows from the WebSocket client.
struct ResponseChunk {
    const char* type = nullptr;
    bool startsResponse = false;  // First start for a new transaction.
    bool isAcknowledgement = false;

    uint32_t sampleRate = 0;
    uint8_t channels = 1;
    uint8_t bitsPerSample = 16;
    const int16_t* pcmData = nullptr;
    size_t pcmSamples = 0;
    float amplitude = 0.0f;  // Normalized RMS amplitude (0.0..1.0)

    const char* faceName = nullptr;
    float faceDurationSec = 2.0f;  // Server hint for applications. The bot follows speech completion.
    IncomingMotion motion{};
    JsonArrayConst controlTags;
    // Stale or invalid stream. The client still reports the original face and PCM.
    bool staleResponse = false;
    const char* recognizedText = nullptr;  // User input on the first start of a new response.
};

// The server finished sending this response. Local playback can outlast it.
enum class ResponseEnd { Finished, Interrupted };

// Called on the receiver task. Copy any data needed beyond the callback.
using ResponseChunkCallback = void (*)(const ResponseChunk& chunk);
using ResponseEndCallback = void (*)(ResponseEnd reason);

}  // namespace yadokaribot
