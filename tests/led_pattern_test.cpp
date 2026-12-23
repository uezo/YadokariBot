// c++ -std=c++17 -Iexamples/firmware/src tests/led_pattern_test.cpp -o /tmp/led_pattern_test
#include "LedPattern.h"
#include <cassert>

using namespace ledstrip;

static bool same(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

int main() {
    Pattern pattern;
    for (Color c : pattern.render(0)) assert(same(c, {}));
    assert(pattern.bleCommand() == "PIX OFF");

    // Server tags and BLE writes must agree on what a reconnecting client reads.
    const auto checkTag = [&](const char* name, const char* ble) {
        assert(pattern.parseTag("name", name));
        assert(pattern.bleCommand() == std::string("PIX ") + ble);
        Pattern viaBle;
        assert(viaBle.parse(ble) && viaBle.mode == pattern.mode);
    };
    checkTag("gaming", "GAMING");
    checkTag("comet", "COMET");
    checkTag("breathe", "BREATHE");
    checkTag("candle", "CANDLE");
    checkTag("off", "OFF");
    assert(pattern.parseTag("pixels", "012345678901234"));
    assert(pattern.bleCommand() == "PIX 012345678901234");
    for (auto bad : {"", "OFF", "Candle", "candle ", "unknown", "012345678901234"}) {
        assert(!pattern.parseTag("name", bad));
    }
    for (auto bad : {"", "OFF", "off", "00000000000000", "1234567890123456", "00000000000000x"}) {
        assert(!pattern.parseTag("pixels", bad));
    }
    assert(!pattern.parseTag("name", std::string_view("off\0junk", 8)));
    assert(!pattern.parseTag("mode", "off"));
    assert(pattern.bleCommand() == "PIX 012345678901234");

    assert(pattern.parse("200000050000007"));
    for (auto bad : {"", "1234", "1234567890123456", "00000000000000X", "GAMING ", "off"}) {
        assert(!pattern.parse(bad));
    }
    const Frame manual = pattern.render(UINT32_MAX);
    for (size_t i = 0; i < kCount; ++i) {
        const int index = i == 0 ? 2 : i == 7 ? 5 : i == 14 ? 7 : 0;
        assert(same(manual[i], kPalette[index]));
    }
    assert(pattern.parse("123456789123456"));
    for (size_t i = 0; i < kCount; ++i) assert(same(pattern.render(1)[i], kPalette[i % 9 + 1]));

    assert(pattern.parse("GAMING"));
    const Frame start = pattern.render(0);
    for (size_t i = 0; i < kCount; ++i) {
        assert(!same(start[i], {}));
        assert(same(start[i], pattern.render(480)[i]));
    }
    assert(same(start[0], pattern.render(160)[5]));
    assert(pattern.parse("COMET"));
    assert(same(pattern.render(0)[0], pattern.render(65)[1]));
    assert(same(pattern.render(0)[1], {}));
    assert(pattern.parse("BREATHE"));
    assert(pattern.render(0)[0].r > pattern.render(1600)[0].r);
    assert(same(pattern.render(0)[14], pattern.render(3200)[0]));

    assert(pattern.parse("CANDLE"));
    Frame previous = pattern.render(0);
    bool varied = false;
    std::array<bool, kCount> changed{};
    for (uint32_t ms = 25; ms <= 5000; ms += 25) {
        const Frame frame = pattern.render(ms);
        for (size_t i = 0; i < kCount; ++i) {
            const Color c = frame[i];
            assert(c.r <= 32 && c.r > c.g && c.g > c.b);
            assert(std::abs(c.r - previous[i].r) <= 6);
            if (!same(c, previous[i])) changed[i] = true;
            if (!same(c, frame[0])) varied = true;
        }
        previous = frame;
    }
    assert(varied);
    for (bool flickered : changed) assert(flickered);
    assert(pattern.parse("OFF"));
    for (Color c : pattern.render(UINT32_MAX)) assert(same(c, {}));
}
