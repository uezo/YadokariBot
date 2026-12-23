// Host test with ArduinoJson and the M5GFX SDL build. No device or window required.
// On macOS, after building examples/firmware with PlatformIO and installing SDL2:
/*
deps=examples/firmware/.pio/libdeps/atoms3r-cam
gfx=$deps/M5GFX/src
c++ -std=c++17 -Itests/host -Isrc -I"$gfx" -I"$deps/ArduinoJson/src" $(sdl2-config --cflags) \
    tests/display_content_test.cpp src/{DisplayController,DisplayContentRouter,renderers/WeatherRenderer}.cpp \
    "$gfx"/lgfx/v1/{LGFXBase,lgfx_fonts,lgfx_v1,lgfx_v1_panel,lgfx_v1_platforms}.cpp \
    $(sdl2-config --libs) -Wl,-dead_strip -o /tmp/display_content_test && /tmp/display_content_test
*/
#include "DisplayContentRouter.h"
#include "renderers/WeatherRenderer.h"

#include <algorithm>
#include <cassert>
#include <string>
#include <vector>

using namespace yadokaribot;

static uint32_t nowMs = 100;
unsigned long millis() { return nowMs; }

class Screen : public DisplayAdapter {
public:
    bool begin() override { return true; }
    bool isReady() const override { return true; }
    int16_t width() const override { return portrait ? 64 : 128; }
    int16_t height() const override { return portrait ? 128 : 64; }
    void clear() override { pixels.clear(); text.clear(); }
    void fillRoundRect(int16_t, int16_t, int16_t, int16_t, int16_t, bool) override {}
    void fillCircle(int16_t, int16_t, int16_t, bool) override {}
    void drawLine(int16_t, int16_t, int16_t, int16_t, bool) override {}
    void drawText(int16_t, int16_t, const char* s, bool) override { text = s; }
    void drawBitmap(int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t* data) override {
        assert(x == 0 && y == 0 && w <= width() && h <= height());
        pixels.assign(data, data + ((w + 7) / 8) * h);
    }
    void flush() override { ++draws; }

    bool portrait = false;
    unsigned draws = 0;
    std::vector<uint8_t> pixels;
    std::string text;
};

static unsigned calls;
static bool drawMarker(JsonObjectConst content, DisplayCanvas& canvas) {
    ++calls;
    canvas.drawPixel(content["marker"]["x"].as<int>(), 0, TFT_WHITE);
    return content["visible"] | false;
}

int main() {
    Screen screen;
    DisplayController display;
    display.attachDisplay(&screen);
    DisplayContentRouter router;
    DisplayRequest request;
    request.durationMs = 100;
    request.semantic.text = "予報";
    JsonDocument data;
    data["kind"] = "weather";
    data["condition"] = "rain";
    data["temperature_c"] = 18;
    auto submit = [&] { return router.show(display, request, data.as<JsonObjectConst>()); };
    auto tick = [&] { return display.update(nowMs); };

    // Weather is opt-in even when the renderer has been linked into the app.
    assert(submit() && tick() && screen.text == "予報");
    assert(router.onDisplayContent("weather", renderers::renderWeather));
    assert(router.onDisplayContent("marker", drawMarker));
    assert(!router.onDisplayContent("", drawMarker));
    assert(!router.onDisplayContent("marker", nullptr));
    assert(submit() && tick() && screen.pixels.size() == 1024);
    const auto rain = screen.pixels;
    data["condition"] = "rainy";
    assert(submit() && tick() && screen.pixels == rain);

    for (bool portrait : {false, true}) {
        screen.portrait = portrait;
        display.attachDisplay(&screen);
        for (const char* condition : {"sunny", "cloudy", "rain", "snow"}) {
            data["condition"] = condition;
            data.remove("temperature_c");
            assert(submit() && tick());
            const auto icon = screen.pixels;
            assert(std::any_of(icon.begin(), icon.end(), [](uint8_t byte) { return byte != 0; }));
            data["temperature_c"] = -12.5;
            assert(submit() && tick() && screen.pixels.size() == 1024 && screen.pixels != icon);
        }
        data["condition"] = "unknown";
        data["temperature_c"] = 0;
        assert(submit() && tick() && !screen.pixels.empty());
        data["temperature_c"] = "18";
        assert(submit() && tick() && screen.text == "予報");
    }

    // A valid bitmap wins without calling any handler.
    data.clear();
    data["kind"] = "marker";
    data["marker"]["x"] = 5;
    data["visible"] = true;
    const uint8_t raw = 0x80;
    const DisplayFrame frame{&raw, 1, 100};
    request.bitmap = {8, 1, &frame, 1};
    assert(submit() && tick() && !calls && screen.pixels.size() == 1 && screen.pixels[0] == raw);
    request.bitmap.width = 129;
    const auto draws = screen.draws;
    assert(submit() && calls == 1 && screen.draws == draws);
    data.clear();
    assert(tick() && screen.pixels[0] == 0x04);
    const auto marker = screen.pixels;

    // A declined or unknown handler falls back to text. Empty input preserves the current frame.
    data["kind"] = "marker";
    request.bitmap = {};
    request.semantic.text = nullptr;
    assert(!submit() && calls == 2 && tick() && screen.pixels == marker);
    request.priority = DisplayPriority::Warning;
    request.durationMs = 10;
    request.semantic.text = "警告";
    assert(submit() && calls == 3 && tick() && screen.text == "警告");
    nowMs += 10;
    assert(tick() && screen.pixels == marker);

    // Replacing a handler must keep the warning's priority and duration.
    assert(router.onDisplayContent("marker", renderers::renderWeather));
    data["condition"] = "sunny";
    assert(submit() && calls == 3 && tick() && screen.pixels.size() == 1024 && screen.pixels != marker);
    request.priority = DisplayPriority::Normal;
    request.durationMs = 80;
    data["kind"] = "unsupported";
    request.semantic.text = "通常表示";
    assert(submit() && tick() && screen.text.empty());
    nowMs += 10;
    assert(tick() && screen.text == "通常表示");
    nowMs += 70;
    assert(!tick());
}
