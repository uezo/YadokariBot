#include "DisplayController.h"
#include "FaceController.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <string>

using namespace yadokaribot;

static uint32_t clockMs = 0;
unsigned long millis() { return clockMs; }

class TestDisplay : public DisplayAdapter {
public:
    bool begin() override { return true; }
    bool isReady() const override { return true; }
    int16_t width() const override { return 16; }
    int16_t height() const override { return 8; }
    void clear() override { rows.fill(0); }
    void fillRoundRect(int16_t, int16_t, int16_t, int16_t, int16_t, bool) override { ++eyes; }
    void fillCircle(int16_t, int16_t, int16_t, bool) override {}
    void drawText(int16_t, int16_t, const char*, bool) override {}
    void drawLine(int16_t x, int16_t y, int16_t endX, int16_t endY, bool lit) override {
        assert(y == endY && y >= 0 && y < height());
        for (; x <= endX; ++x) {
            assert(x >= 0 && x < width());
            if (lit) rows[y] |= 1u << x;
        }
    }
    void flush() override { ++flushes; }

    std::array<uint16_t, 8> rows{};
    int eyes = 0;
    int flushes = 0;
};

static void checkOrientationAndFaceResume() {
    DisplayController info;
    TestDisplay display;
    FaceController face;
    face.attachDisplay(&display);
    // Nine columns, two rows. Extra bits in the padding must stay off screen.
    uint8_t bitmap[] = {0x80, 0xFF, 0x40, 0x7F};
    assert(!info.showImage(9, 2, bitmap, sizeof(bitmap), 10));
    info.attachDisplay(&display);
    clockMs = 100;
    face.update(clockMs);
    assert(display.eyes == 2);
    face.setExpression(Expression::Happy, 5);
    assert(info.showImage(9, 2, bitmap, sizeof(bitmap), 10));
    bitmap[0] = 0;  // Requests own their pixels.
    auto tick = [&](uint32_t t) {
        clockMs = t;
        face.update(t, true, !info.update(t));
    };
    tick(100);
    assert(display.rows[0] == 0x101 && display.rows[1] == 0x002);
    tick(106);
    assert(face.expression() == Expression::Neutral && display.eyes == 2);
    assert(display.flushes == 2);
    tick(110);
    // Even a notification shorter than the normal 33 ms frame interval clears immediately.
    assert(display.flushes == 3 && display.eyes == 4 && display.rows[0] == 0);
}

static void checkAnimationAndWarnings() {
    DisplayController info;
    TestDisplay display;
    info.attachDisplay(&display);
    const uint8_t left = 0x80, middle = 0x40, right = 0x20;
    const DisplayFrame frames[] = {{&left, 1, 10}, {&middle, 1, 20}};
    clockMs = 500;
    assert(info.showAnimation({8, 1, frames, 2, 100, DisplayPriority::Normal}));
    auto tick = [&](uint32_t t) {
        clockMs = t;
        return info.update(t);
    };
    assert(tick(500) && display.rows[0] == 1);
    assert(tick(509) && display.flushes == 1);
    assert(tick(510) && display.rows[0] == 2);
    assert(info.showImage(8, 1, &right, 1, 30, DisplayPriority::Warning));
    assert(tick(511) && display.rows[0] == 4);
    assert(!info.showImage(8, 1, &right, 0, 100, DisplayPriority::Warning));
    assert(tick(539) && display.flushes == 3);
    assert(tick(540) && display.rows[0] == 2);  // Still inside frame 2 on the second cycle.
    assert(tick(560) && display.rows[0] == 1);
    assert(info.showImage(8, 1, &right, 1, 20, DisplayPriority::Warning));
    assert(tick(560) && display.rows[0] == 4);
    assert(info.showImage(8, 1, &left, 1, 5));
    assert(tick(575) && display.rows[0] == 4);
    assert(!tick(580));  // The newer normal image has already expired under the warning.
}

static void checkClockBoundaries() {
    DisplayController info;
    TestDisplay display;
    info.attachDisplay(&display);
    const uint8_t lit = 0x80;
    clockMs = UINT32_MAX - 3;
    assert(info.showImage(1, 1, &lit, 1, 6));
    // A submission from the network task can cross the loop's clock sample.
    info.update(clockMs - 1);
    assert(info.update(clockMs));
    clockMs = 1;
    assert(info.update(clockMs));
    clockMs = 2;
    assert(!info.update(clockMs));
}

class ContentDisplay : public TestDisplay {
public:
    void clear() override { TestDisplay::clear(); paragraph.clear(); }
    void drawTextBlock(const char* text) override { paragraph = text; }
    std::string paragraph;
};

static void checkDisplayContent() {
    ContentDisplay display;
    DisplayController info;
    info.attachDisplay(&display);
    clockMs = 100;
    const uint8_t pixels = 0xF0;
    const DisplayFrame frame{&pixels, 1, 100};
    char summary[] = "東京は雨";
    DisplayRequest request;
    request.durationMs = 100;
    request.bitmap = {8, 1, &frame, 1};
    request.semantic.text = summary;
    assert(info.show(request));
    assert(info.update(clockMs));
    assert(display.rows[0] == 15 && display.paragraph.empty());

    request.bitmap.width = 17;  // Too wide, so use text.
    assert(info.show(request));
    summary[0] = '\0';  // The network callback can release its strings immediately.
    assert(info.update(clockMs));
    assert(display.rows[0] == 0 && display.paragraph == "東京は雨");
    const int draws = display.flushes;
    assert(!info.show(request));  // Unusable bitmap and empty fallback.
    assert(info.update(clockMs) && display.flushes == draws);

    request.bitmap = {};
    request.semantic = {};
    request.semantic.text = "充電してください";
    request.priority = DisplayPriority::Warning;
    request.durationMs = 10;
    assert(info.show(request));
    assert(info.update(clockMs) && display.paragraph == "充電してください");
    clockMs += 10;
    assert(info.update(clockMs) && display.paragraph == "東京は雨");
    clockMs += 90;
    assert(!info.update(clockMs));

    const std::string longText = std::string(254, 'A') + "雨";
    request.semantic.text = longText.c_str();
    assert(info.show(request));
    assert(info.update(clockMs) && display.paragraph == std::string(254, 'A'));
}

int main() {
    checkOrientationAndFaceResume();
    checkAnimationAndWarnings();
    checkClockBoundaries();
    checkDisplayContent();
}
