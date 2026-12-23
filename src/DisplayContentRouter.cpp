#include "DisplayContentRouter.h"

namespace yadokaribot {

bool DisplayContentRouter::onDisplayContent(const char* kind, DisplayContentHandler handler) {
    if (!kind || !*kind || !handler) return false;
    for (auto& entry : entries_) {
        if (entry.kind == kind) {
            entry.handler = handler;
            return true;
        }
    }
    entries_.push_back({kind, handler});
    return true;
}

namespace {
bool showRendered(DisplayController& display, const DisplayRequest& request,
                  JsonObjectConst semantic, DisplayContentHandler handler) {
    int16_t width, height;
    display.getSize(width, height);
    if (width <= 0 || height <= 0) return false;
    const size_t bytes = ((static_cast<size_t>(width) + 7) / 8) * height;
    if (bytes > kMaxDisplayBytes) return false;

    DisplayCanvas canvas;
    canvas.setColorDepth(1);
    if (!canvas.createSprite(width, height)) return false;
    canvas.fillScreen(TFT_BLACK);
    canvas.setTextColor(TFT_WHITE);
    if (!handler(semantic, canvas) || canvas.width() != width || canvas.height() != height ||
        canvas.getColorDepth() != lgfx::color_depth_t::palette_1bit || canvas.bufferLength() < bytes) {
        return false;
    }

    // showImage copies the pixels before the canvas and the incoming JSON expire.
    return display.showImage(width, height, static_cast<const uint8_t*>(canvas.getBuffer()),
                             bytes, request.durationMs, request.priority);
}
}  // namespace

bool DisplayContentRouter::show(DisplayController& display, const DisplayRequest& request,
                                JsonObjectConst semantic) const {
    if (!request.durationMs) return false;
    if (request.bitmap.frames) {
        DisplayRequest image = request;
        image.semantic = {};
        if (display.show(image)) return true;
    }
    if (const char* kind = semantic["kind"].as<const char*>()) {
        for (const auto& entry : entries_) {
            if (entry.kind == kind) {
                if (showRendered(display, request, semantic, entry.handler)) return true;
                break;
            }
        }
    }
    if (!request.semantic.text) return false;
    DisplayRequest fallback = request;
    fallback.bitmap = {};
    return display.show(fallback);
}

}  // namespace yadokaribot
