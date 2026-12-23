#pragma once

#include "DisplayAdapter.h"
#include "DisplayPresentation.h"

#include <memory>
#include <mutex>

namespace yadokaribot {

class DisplayController {
public:
    // Call after adapter initialization, from the same loop that calls update().
    void attachDisplay(DisplayAdapter* display);
    // Snapshot the logical size without querying hardware on a receiver task.
    void getSize(int16_t& width, int16_t& height) const;

    // All submission APIs copy the selected content and may be called from a receiver task.
    bool show(const DisplayRequest& request);
    bool showImage(uint16_t width, uint16_t height, const uint8_t* pixels, size_t byteCount,
                   uint32_t durationMs, DisplayPriority priority = DisplayPriority::Normal);
    bool showAnimation(const DisplayPresentation& presentation);

    // Draw only from the main loop. True means a presentation owns the display.
    bool update(uint32_t nowMs);

private:
    struct Playback {
        bool copyBitmap(const DisplayBitmap& bitmap, int16_t screenWidth, int16_t screenHeight);
        bool copyText(const char* source);

        std::unique_ptr<uint8_t[]> pixels;
        std::unique_ptr<char[]> text;
        size_t bytesPerFrame = 0;
        uint64_t frameEndMs[kMaxDisplayFrames] = {};
        size_t frameCount = 0;
        int16_t width = 0, height = 0;
        uint32_t startMs = 0, durationMs = 0;
    };

    DisplayAdapter* display_ = nullptr;
    int16_t screenWidth_ = 0, screenHeight_ = 0;
    mutable std::mutex pendingMutex_;
    Playback pending_[2];  // Indexed by DisplayPriority. Written by submitters.
    Playback active_[2];   // Owned by the main loop, including during flush().
    int drawnSlot_ = -1;
    size_t drawnFrame_ = 0;
};

}  // namespace yadokaribot
