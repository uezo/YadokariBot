#pragma once

#include <cstddef>
#include <cstdint>

namespace yadokaribot {

constexpr size_t kMaxDisplayFrames = 8;
constexpr size_t kMaxDisplayBytes = 8192;

enum class DisplayPriority : uint8_t { Normal, Warning };

// Row-major 1-bit pixels, top row first. Bit 7 is the leftmost pixel of a byte.
// Rows are padded to whole bytes. A set bit lights the pixel.
struct DisplayFrame {
    const uint8_t* pixels;
    size_t byteCount;
    uint32_t durationMs;
};

struct DisplayPresentation {
    uint16_t width, height;
    const DisplayFrame* frames;
    size_t frameCount;
    uint32_t durationMs;  // Total lifetime, including time covered by a warning.
    DisplayPriority priority;
};

// Borrowed input. DisplayController copies what it needs before show() returns.
struct DisplayBitmap {
    uint16_t width = 0;
    uint16_t height = 0;
    const DisplayFrame* frames = nullptr;
    size_t frameCount = 0;
};

struct DisplaySemantic {
    const char* text = nullptr;
};

struct DisplayRequest {
    uint32_t durationMs = 0;
    DisplayPriority priority = DisplayPriority::Normal;
    DisplayBitmap bitmap;
    DisplaySemantic semantic;
};

}  // namespace yadokaribot
