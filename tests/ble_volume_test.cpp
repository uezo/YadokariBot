// c++ -std=c++17 -Isrc tests/ble_volume_test.cpp -o /tmp/ble_volume_test
#include "BleVolume.h"
#include "Config.h"

#include <cassert>
#include <string>

using namespace yadokaribot;

int main() {
    const Config config;
    assert(config.speakerVolume == 100);
    assert(blevolume::percent(config.speakerVolume) == 50);
    assert(blevolume::parse("VOL 0") == 0);
    assert(blevolume::parse("vol 50") == config.speakerVolume);
    assert(blevolume::parse("VOL 100") == 200);
    assert(blevolume::percent(255) == 100);

    // Reading the volume on reconnect must restore every slider position, including mute.
    for (int percent = 0; percent <= 100; ++percent) {
        auto volume = blevolume::parse("VOL " + std::to_string(percent));
        assert(volume && blevolume::percent(*volume) == percent);
    }
    for (auto bad : {"", "V", "VOL", "VOL ", "VOL -1", "VOL 101", "VOL 99999",
                     "VOL +2", "VOL  5", "VOL 0%", "VOL 1.5", "VOL 5x", "MIC 1"}) {
        assert(!blevolume::parse(bad));
    }
    assert(!blevolume::parse(std::string_view("VOL 0\0x", 7)));
}
