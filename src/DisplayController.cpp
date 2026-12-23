#include "DisplayController.h"

#include <Arduino.h>
#include <cstring>
#include <new>
#include <utility>

namespace yadokaribot {

void DisplayController::attachDisplay(DisplayAdapter* display) {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    display_ = display;
    const bool ready = display && display->isReady();
    screenWidth_ = ready ? display->width() : 0;
    screenHeight_ = ready ? display->height() : 0;
    for (auto& slot : pending_) slot = Playback{};
    for (auto& slot : active_) slot = Playback{};
    drawnSlot_ = -1;
}

void DisplayController::getSize(int16_t& width, int16_t& height) const {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    width = screenWidth_;
    height = screenHeight_;
}

bool DisplayController::showImage(uint16_t width, uint16_t height, const uint8_t* pixels,
                                  size_t byteCount, uint32_t durationMs, DisplayPriority priority) {
    const DisplayFrame frame{pixels, byteCount, durationMs};
    return showAnimation({width, height, &frame, 1, durationMs, priority});
}

bool DisplayController::showAnimation(const DisplayPresentation& presentation) {
    DisplayRequest request;
    request.durationMs = presentation.durationMs;
    request.priority = presentation.priority;
    request.bitmap.width = presentation.width;
    request.bitmap.height = presentation.height;
    request.bitmap.frames = presentation.frames;
    request.bitmap.frameCount = presentation.frameCount;
    return show(request);
}

bool DisplayController::Playback::copyBitmap(const DisplayBitmap& bitmap, int16_t screenWidth, int16_t screenHeight) {
    if (!bitmap.width || !bitmap.height || bitmap.width > screenWidth || bitmap.height > screenHeight ||
        !bitmap.frames || !bitmap.frameCount || bitmap.frameCount > kMaxDisplayFrames) {
        return false;
    }
    bytesPerFrame = ((static_cast<size_t>(bitmap.width) + 7) / 8) * bitmap.height;
    if (bytesPerFrame > kMaxDisplayBytes / bitmap.frameCount) return false;

    uint64_t cycleMs = 0;
    for (size_t i = 0; i < bitmap.frameCount; ++i) {
        const DisplayFrame& frame = bitmap.frames[i];
        if (!frame.pixels || frame.byteCount != bytesPerFrame || !frame.durationMs) return false;
        cycleMs += frame.durationMs;
        frameEndMs[i] = cycleMs;
    }

    pixels.reset(new (std::nothrow) uint8_t[bytesPerFrame * bitmap.frameCount]);
    if (!pixels) return false;
    frameCount = bitmap.frameCount;
    width = static_cast<int16_t>(bitmap.width);
    height = static_cast<int16_t>(bitmap.height);
    for (size_t i = 0; i < frameCount; ++i) {
        std::memcpy(pixels.get() + i * bytesPerFrame, bitmap.frames[i].pixels, bytesPerFrame);
    }
    return true;
}

bool DisplayController::Playback::copyText(const char* source) {
    if (!source || !source[0]) return false;
    constexpr size_t maxTextBytes = 255;
    size_t length = strnlen(source, maxTextBytes);
    // If the byte limit splits a UTF-8 code point, omit that partial character.
    while (length && (static_cast<uint8_t>(source[length]) & 0xc0) == 0x80) --length;
    if (!length) return false;
    text.reset(new (std::nothrow) char[length + 1]);
    if (!text) return false;
    std::memcpy(text.get(), source, length);
    text[length] = '\0';
    return true;
}

bool DisplayController::show(const DisplayRequest& request) {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    if (screenWidth_ <= 0 || screenHeight_ <= 0 || !request.durationMs ||
        (request.priority != DisplayPriority::Normal && request.priority != DisplayPriority::Warning)) return false;

    Playback next;
    next.startMs = static_cast<uint32_t>(millis());
    if (!next.copyBitmap(request.bitmap, screenWidth_, screenHeight_) &&
        !next.copyText(request.semantic.text)) return false;
    next.durationMs = request.durationMs;
    pending_[static_cast<size_t>(request.priority)] = std::move(next);
    return true;
}

bool DisplayController::update(uint32_t nowMs) {
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        for (int i = 0; i < 2; ++i) {
            if (!pending_[i].durationMs) continue;
            active_[i] = std::move(pending_[i]);
            pending_[i].durationMs = 0;
            // A receiver may submit after the loop sampled nowMs.
            if (static_cast<int32_t>(nowMs - active_[i].startMs) < 0) {
                nowMs = static_cast<uint32_t>(millis());
            }
            if (drawnSlot_ == i) drawnSlot_ = -1;
        }
    }

    int selected = -1;
    for (int i = 0; i < 2; ++i) {
        Playback& slot = active_[i];
        if (!slot.durationMs) continue;
        if (nowMs - slot.startMs >= slot.durationMs) {
            slot = Playback{};
        } else {
            selected = i;  // Warning is checked last.
        }
    }
    if (selected < 0 || !display_ || !display_->isReady()) {
        drawnSlot_ = -1;
        return false;
    }

    const Playback& slot = active_[selected];
    size_t frame = 0;
    if (slot.frameCount > 1) {
        const uint32_t elapsed = nowMs - slot.startMs;
        const uint64_t cycleMs = slot.frameEndMs[slot.frameCount - 1];
        const uint32_t phase = elapsed < cycleMs ? elapsed : elapsed % static_cast<uint32_t>(cycleMs);
        while (phase >= slot.frameEndMs[frame]) ++frame;
    }
    if (drawnSlot_ != selected || drawnFrame_ != frame) {
        display_->clear();
        if (slot.pixels) {
            display_->drawBitmap(0, 0, slot.width, slot.height, slot.pixels.get() + frame * slot.bytesPerFrame);
        } else {
            display_->drawTextBlock(slot.text.get());
        }
        display_->flush();
        drawnSlot_ = selected;
        drawnFrame_ = frame;
    }
    return true;
}

}  // namespace yadokaribot
