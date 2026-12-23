// c++ -std=c++17 -Isrc tests/controller_test.cpp src/Controller.cpp src/Menu.cpp -o /tmp/stick_test && /tmp/stick_test
#include "Controller.h"
#include "Microphone.h"
#include "Network.h"
#include "lang/All.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>
#include <string_view>

using namespace stick;

struct Rig {
    Controller control;
    uint32_t now = 0;
    bool online = true;
    MicState micState = MicState::Muted;
    Sample pad{Model::Mini};
    bool holdB = false;

    std::string tick(int x = 0, int y = 0, Buttons buttons = {}) {
        if (holdB) buttons.bPressed = true;
        pad.x = x;
        pad.y = y;
        const char* cmd = control.tick(now += 10, online, pad, buttons, micState);
        return cmd ? cmd : "";
    }
    void silent(int n = 60, int x = 0, int y = 0) {
        while (n--) assert(tick(x, y).empty());
    }
    std::string click(int ticks = 6) {
        pad.pressed = true;
        silent(ticks);
        pad.pressed = false;
        return tick();
    }
    void step(int y) {
        silent(4, 0, y);
        silent(4);
    }
    void back() {
        const auto next = control.menu().page() == Menu::Page::LegAngle ? Menu::Page::Trim
                        : control.menu().page() == Menu::Page::Categories
                        ? Menu::Page::Closed : Menu::Page::Categories;
        silent(65, -120);
        assert(control.menu().page() == next);
        silent(4);
    }
    void calibrate() {
        assert(click().empty());
        step(120); // Robots
        step(120); // Calibrate
        const Menu& menu = control.menu();
        assert(menu.row(menu.selection()).label == Text::Calibrating);
        assert(click() == (online ? "N" : ""));
        assert(control.mode() == Mode::Up && !menu.open());
    }
};

static void testLegTrim() {
    using State = Trim::State;
    using Page = Menu::Page;
    Rig rig;
    rig.silent();
    assert(rig.click().empty());
    for (int i = 0; i < 5; ++i) rig.step(-120);
    auto& menu = rig.control.menu();
    const auto& trim = menu.trim();
    assert(menu.row(menu.selection()).label == Text::LegTrim);
    assert(rig.click().empty() && menu.page() == Page::Trim);
    assert(rig.tick() == "TRIM GET");
    auto receive = [&](std::string_view frame) {
        auto report = decodeTrim(frame.data(), frame.size());
        assert(report);
        rig.control.reportTrim(*report);
    };
    for (std::string_view frame : {"PIX OFF", "TRIM S+00+00+00", "TRIM X+00+00+00+00",
                                   "TRIM D+00-16+00+00", "TRIM S002+00+00+00",
                                   "UTRIM D+0x+00+00+00", "TRIM D+01+02+03+04 "}) {
        assert(!decodeTrim(frame.data(), frame.size()));
    }
    assert(!decodeTrim(nullptr, 18));
    receive("UTRIM D+02+01+00+00");
    assert(!trim.known() && trim.state() == State::Waiting && rig.click().empty());
    receive("TRIM S+05+01-01+00");
    assert(trim.state() == State::Ready && trim.value(0) == 5 && !trim.enabled(Trim::Save));

    // Each row opens its own local draft. The cursor survives returning to
    // the list. Neither scrolling nor leaving the editor sends a command.
    const Text names[] = {Text::FrontLeft, Text::FrontRight, Text::RearLeft, Text::RearRight};
    for (int i = 0; i < 4; ++i) {
        assert(menu.selection() == i && menu.row(i).label == names[i]);
        assert(rig.click().empty() && menu.page() == Page::LegAngle);
        assert(menu.title() == names[i] && trim.leg() == i);
        assert(trim.draft() == trim.value(i) && rig.click().empty());
        rig.step(120);
        assert(trim.changed() && trim.draft() == trim.value(i) + 1);
        rig.back();
        assert(!trim.changed() && menu.selection() == i);
        if (i < 3) rig.step(-120);
    }
    assert(rig.click().empty() && trim.leg() == 3);
    rig.silent(340, 0, 120);
    rig.silent(4);
    assert(trim.draft() == 15 && trim.actual() == 0);
    receive("UTRIM D+06+01-01+00");
    assert(trim.draft() == 15 && trim.value(0) == 6);
    assert(rig.click() == "TRIM RR 15");
    assert(rig.click().empty() && trim.actual() == 0);
    receive("UTRIM S+05+01-01+00");
    assert(trim.state() == State::Waiting);
    receive("TRIM D+06+01-01+15");
    assert(trim.applied() && !trim.changed() && trim.actual() == 15);
    rig.silent(620, 0, -120);
    rig.silent(4);
    assert(trim.draft() == -15 && trim.actual() == 15);
    assert(rig.click() == "TRIM RR -15");
    receive("TRIM B+06+01-01+15");
    assert(!trim.applied() && trim.draft() == 15);
    rig.step(-120);
    assert(rig.click() == "TRIM RR 14");
    rig.control.sendFailed(rig.now, "TRIM RR 14");
    rig.silent(350);
    assert(!trim.known() && rig.click() == "TRIM GET");
    receive("TRIM D+06+01-01+14");
    assert(trim.draft() == 14 && !trim.changed());
    rig.holdB = true;
    rig.silent(100);
    rig.holdB = false;
    rig.silent(4);
    rig.back();
    rig.step(-120);
    assert(rig.click() == "TRIM SAVE");
    assert(rig.click().empty());
    receive("UTRIM S+06+01-01+14");
    assert(trim.state() == State::Waiting);
    receive("TRIM E+06+01-01+14");
    assert(trim.status() == 'E' && rig.click() == "TRIM SAVE");
    receive("TRIM S+06+01-01+14");
    assert(!trim.enabled(Trim::Save) && rig.click().empty());
    rig.step(-120);
    receive("UTRIM D+01-02-01+04");
    assert(rig.click() == "TRIM UNDO");
    receive("TRIM S+06+01-01+14");
    rig.step(-120);
    assert(rig.click() == "N");
    rig.silent(39);
    assert(rig.tick() == "TRIM GET");
    receive("TRIM S+06+01-01+14");
    rig.step(-120);
    assert(rig.click() == "TRIM GET");
    rig.silent(301);
    assert(!trim.known() && rig.click() == "TRIM GET");
    receive("TRIM U+00+00+00+00");
    assert(trim.state() == State::Missing && rig.click() == "TRIM GET");
    receive("TRIM I+00+00+00+00");
    assert(!trim.known() && rig.click() == "TRIM GET");
    receive("TRIM S+06+01-01+14");

    // A concurrent edit of the selected leg and a disconnect both discard
    // stale drafts. A held press across either event cannot submit a value.
    rig.step(-120);
    assert(rig.click().empty() && trim.leg() == 0);
    rig.step(120);
    rig.pad.pressed = true;
    rig.silent(6);
    receive("UTRIM D+03-02-01+04");
    rig.pad.pressed = false;
    assert(rig.tick().empty() && trim.draft() == 3);
    rig.step(120);
    rig.pad.pressed = true;
    rig.silent(6);
    rig.online = false;
    rig.silent(4);
    assert(menu.page() == Page::Trim && !trim.known());
    rig.online = true;
    rig.pad.pressed = false;
    assert(rig.tick() == "TRIM GET");
    receive("TRIM S+00+00+00+00");
    assert(rig.click().empty() && trim.draft() == 0);
    rig.step(120);
    assert(rig.tick(0, 0, {true}).empty() && !menu.open() && !trim.known());
    rig.silent(50);
}

static void testOverlappingButtons() {
    constexpr Buttons pressA{true};
    Rig rig;
    rig.silent();
    auto record = [&] {
        rig.holdB = true;
        assert(rig.tick() == "PTT 1");
    };

    // A failed motion stop must not swallow the B release, even if N is
    // still pending when the user lets go.
    record();
    assert(rig.tick(0, 0, pressA) == "N");
    rig.control.sendFailed(rig.now, "N");
    assert(rig.control.mode() == Mode::Talk);
    rig.holdB = false;
    assert(rig.tick() == "PTT 0");
    rig.silent(6);
    assert(rig.tick() == "N");
    rig.silent();

    // Two commands due on the same tick, both writes initially fail.
    record();
    rig.holdB = false;
    assert(rig.tick(0, 0, pressA) == "PTT 0");
    rig.control.sendFailed(rig.now, "PTT 0");
    assert(rig.tick() == "N");
    rig.control.sendFailed(rig.now, "N");
    rig.silent(6);
    assert(rig.tick() == "PTT 0");
    assert(rig.tick() == "N");
    rig.silent();

    // A exits the menu during PTT but never stops the selected motion.
    assert(rig.click().empty() && rig.click().empty() && rig.click() == "D");
    record();
    assert(rig.tick(0, 0, pressA).empty() && !rig.control.menu().open());
    rig.holdB = false;
    assert(rig.tick() == "PTT 0");
    rig.silent();
    assert(rig.control.mode() == Mode::Motion);

    // A held left tilt during PTT must not close the page on release.
    assert(rig.click().empty() && rig.click().empty());
    record();
    rig.holdB = false;
    assert(rig.tick(-120) == "PTT 0");
    rig.silent(40, -120);
    assert(rig.control.menu().page() == Menu::Page::Motion);
    rig.silent(5);
    rig.back();
    rig.back();
    rig.silent();

    // B stops driving immediately, then starts recording on the next sample.
    assert(rig.tick(0, 120) == "M 1.00 0.00");
    rig.holdB = true;
    assert(rig.tick(0, 120) == "N");
    assert(rig.tick(0, 120) == "PTT 1");
    rig.holdB = false;
    assert(rig.tick(0, 120) == "PTT 0");
    rig.silent(60, 0, 120);
    assert(rig.control.mode() == Mode::Release);
}

static void testVolume() {
    using State = Volume::State;
    uint8_t frame[2] = {};
    assert(decodeVolume(nullptr, 1) == -1);
    assert(decodeVolume(frame, 0) == -1 && decodeVolume(frame, 2) == -1);
    for (int i = 0; i < 256; ++i) {
        frame[0] = i;
        assert(decodeVolume(frame, 1) == (i <= 100 ? i : -1));
    }

    Rig rig;
    rig.silent();
    auto& menu = rig.control.menu();
    auto& volume = menu.volume();
    assert(rig.click().empty());
    for (int i = 0; i < 3; ++i) rig.step(-120);
    assert(rig.click().empty() && menu.page() == Menu::Page::Volume);
    assert(volume.needsRead(rig.now) && !volume.editable());
    volume.report(rig.now, -1);
    rig.step(120);
    assert(volume.state() == State::Missing && rig.click().empty());
    assert(!volume.needsRead(rig.now) && volume.needsRead(rig.now+2000));
    volume.report(rig.now, 53);
    assert(rig.click().empty());  // No change, no write.
    rig.step(120);
    assert(volume.actual() == 53 && volume.value() == 58 && !volume.needsRead(rig.now+5000));
    rig.back();  // Cancel. The draft must not follow us into a new session.
    assert(rig.click().empty() && volume.value() == -1 && volume.needsRead(rig.now));
    volume.report(rig.now, 97);
    rig.silent(80, 0, 120);
    rig.silent(4);
    assert(volume.value() == 100 && rig.click() == "VOL 100");
    assert(!volume.needsRead(rig.now+249) && volume.needsRead(rig.now+250));
    assert(rig.click().empty());  // Ignore a second confirmation while waiting.
    rig.silent(25);
    volume.report(rig.now, 97);  // The robot still has the previous value.
    assert(volume.state() == State::Checking && volume.value() == 100);
    rig.silent(25);
    volume.report(rig.now, 100);
    assert(volume.state() == State::Applied && !volume.changed());

    rig.silent(420, 0, -120);  // Auto-repeat, clamp at mute.
    rig.silent(4);
    assert(volume.value() == 0);
    rig.pad.pressed = true;
    rig.silent(8);
    rig.pad.pressed = false;
    assert(rig.tick() == "VOL 0");  // A short stick press confirms only on release.
    rig.silent(150);
    volume.report(rig.now, 100);
    assert(volume.state() == State::Mismatch && volume.value() == 100);
    assert(rig.click().empty());
    rig.step(-120);
    assert(rig.click() == "VOL 95");
    rig.control.sendFailed(rig.now, "VOL 95");
    assert(volume.state() == State::Failed && menu.open() && !volume.editable());
    rig.silent(210);  // A failed write must not retry or send neutral.
    assert(volume.needsRead(rig.now));
    volume.report(rig.now, 0);
    rig.step(120);
    assert(volume.value() == 5 && volume.actual() == 0);
    rig.online = false;
    assert(rig.click().empty() && volume.value() == -1 && !volume.editable());
    rig.online = true;
    assert(rig.click().empty() && volume.needsRead(rig.now));
    volume.report(rig.now, 42);
    rig.step(120);
    assert(rig.click() == "VOL 47");
    rig.online = false;
    rig.silent();
    rig.online = true;
    rig.silent();
    assert(volume.state() == State::Loading);
    rig.back();
    rig.back();
    rig.silent();
    assert(rig.control.mode() == Mode::Ready);

    Volume rollover;
    rollover.report(UINT32_MAX - 100, 5);
    rollover.adjust(-1);
    assert(rollover.confirm(UINT32_MAX - 100));
    assert(!rollover.needsRead(148) && rollover.needsRead(149));
    rollover.report(149, 0);
    assert(rollover.state() == State::Applied && rollover.actual() == 0);
}

static void testReconnectTarget() {
    for (const char* name : {"", "Yadokari", "YadokariBot", "Yadokari01"}) {
        assert(matchesAutoConnectName(name));
    }
    for (const char* name : {"Y", "Ya", "Yadokar", "yadokari", "Crab1", "MyYadokari"}) {
        assert(!matchesAutoConnectName(name));
    }

    char target = 'A';
    bool online = true;
    auto connected = [&] { return online; };
    assert(!finishDiscovery(target, 'B', connected, [&] {
        assert(target == 'A');
        online = false;  // Link lost during the initial network status read.
    }));
    assert(target == 'A');

    bool watched = false;
    auto watchNetwork = [&] {
        assert(target == 'A');
        watched = true;
    };
    assert(!finishDiscovery(target, 'B', connected, watchNetwork));
    assert(!watched && target == 'A');
    online = true;
    assert(finishDiscovery(target, 'B', connected, watchNetwork));
    assert(watched && target == 'B');
}

static void testNetwork() {
    uint8_t data[] = {1, 0, 0, 255, 1, 255, 2};
    const LinkState wifi[] = {LinkState::Unconfigured, LinkState::Connecting,
        LinkState::Connected, LinkState::NoSsid, LinkState::Failed, LinkState::Disconnected};
    const LinkState ws[] = {LinkState::Unconfigured, LinkState::WaitingForWifi,
        LinkState::Connecting, LinkState::Connected, LinkState::Disconnected};
    for (uint8_t i = 0; i < std::size(wifi); ++i) {
        for (uint8_t j = 0; j < std::size(ws); ++j) {
            data[1] = i;
            data[2] = j;
            const Network expected{wifi[i], ws[j]};
            assert(decodeNetwork(data, sizeof data) == expected);
        }
    }
    assert(decodeNetwork(nullptr, sizeof data) == Network{});
    for (size_t n = 0; n <= 8; ++n) {
        if (n != sizeof data) assert(decodeNetwork(data, n) == Network{});
    }
    auto invalid = [&](int index, uint8_t bad) {
        auto saved = data[index];
        data[index] = bad;
        assert(decodeNetwork(data, sizeof data) == Network{});
        data[index] = saved;
    };
    invalid(0, 0);
    invalid(0, 2);
    invalid(1, 6);
    invalid(2, 5);
    invalid(4, 3);
    invalid(6, 3);
}

int main() {
    testOverlappingButtons();
    testReconnectTarget();
    testLegTrim();
    testNetwork();
    testVolume();
    // Native names must stay readable regardless of the current UI language.
    using namespace std::literals;
    assert(lang::English[Text::Ready] == "Ready"sv);
    assert(lang::Japanese[Text::Ready] == "操作OK"sv);
    assert(lang::Chinese[Text::Language] == "语言"sv);
    assert(lang::Korean[Text::Language] == "언어"sv);
    constexpr std::string_view codes[]{"en", "ja", "zh", "ko"};
    constexpr std::string_view names[]{"English", "日本語", "简体中文", "한국어"};
    static_assert(static_cast<int>(Language::Count) == 4);
    for (int i = 0; i < 4; ++i) {
        Menu restored;
        auto saved = static_cast<Language>(i);
        restored.setLanguage(saved);
        const auto& ui = lang::dictionary(restored.language());
        assert(ui.code == codes[i] && ui.complete());
        restored.enter(0);
        restored.navigate(0, 100);
        restored.navigate(1, 0);
        restored.navigate(2, 100);
        restored.navigate(3, 0);
        restored.navigate(4, 100);
        assert(!restored.confirm(5, 0, false));
        assert(restored.page() == Menu::Page::Language && restored.selection() == i);
        for (int n = 0; n < 4; ++n) {
            const auto index = (i + n) % 4;
            assert(ui[restored.row(index).label] == names[index]);
            assert(!restored.confirm(10, 0, false));
            assert(restored.takeLanguageRequest() == static_cast<Language>(index));
            restored.navigate(11, 0);
            restored.navigate(12, -100);
        }
        assert(restored.selection() == i);
    }
    assert(lang::dictionary(static_cast<Language>(255)).code == "en"sv);
    Menu catalog;
    catalog.enter(0);
    assert(catalog.count() == 9);
    int commands = 0;
    for (int category = 0; category < catalog.count(); ++category) {
        const Text heading = catalog.row(category).label;
        assert(!catalog.confirm(0, 0, true));
        assert(catalog.title() == heading && heading != Text::None);
        assert(*lang::English[heading] && *lang::Japanese[heading]);
        if (heading == Text::Robots) assert(catalog.count() == 0);
        if (heading == Text::Network) {
            assert(catalog.page() == Menu::Page::Network && catalog.count() == 0);
            assert(!catalog.confirm(0, 0, true) && !catalog.confirm(1, 0, false));
            assert(catalog.notice() == Menu::Notice::None && !catalog.takeLanguageRequest());
            assert(catalog.targets().requested == -1);
        }
        for (int i = 0; i < catalog.count(); ++i) {
            const auto& item = catalog.row(i);
            assert(*lang::English[item.label] && *lang::Japanese[item.label]);
            if (heading == Text::Language || heading == Text::LegTrim) {
                assert(!item.command);
                continue;
            }
            assert(item.command && *item.command);
            ++commands;
        }
        catalog.back(0);
        catalog.navigate(0, -100);
    }
    assert(commands == 31);  // Volume is generated from the selected percentage.

    constexpr Buttons pressA{true}, pressB{false, true};
    // No saved target or BLE connection is needed to open the picker.
    Rig picker;
    picker.online = false;
    picker.silent();
    const auto& menus = picker.control.menu();
    auto& targets = picker.control.targets();
    assert(picker.click().empty());
    picker.step(120);
    assert(menus.page() == Menu::Page::Categories && menus.selection() == 8);
    assert(picker.click().empty());
    assert(menus.page() == Menu::Page::Robots && menus.title() == Text::Robots);
    assert(menus.count() == 0 && menus.selection() == 0);
    assert(menus.row(0).label == Text::None && !menus.row(0).command);
    picker.step(-120);
    picker.step(120);
    assert(picker.click().empty());
    assert(picker.click().empty());
    assert(menus.targets().requested == -1 && menus.selection() == 0);
    picker.back();
    assert(picker.click().empty());
    assert(menus.page() == Menu::Page::Robots);

    targets.count = 1;
    assert(menus.count() == 1);
    assert(picker.click().empty() && targets.requested == 0);
    targets.requested = -1;
    targets.count = 2;
    picker.step(-120);
    assert(menus.selection() == 1);
    targets.count = Targets::Capacity;
    assert(menus.selection() == 1 && menus.count() == Targets::Capacity);
    assert(picker.click().empty());
    assert(targets.requested == 1 && menus.notice() == Menu::Notice::None);
    targets.requested = -1;
    picker.online = true;
    picker.step(120);
    picker.step(120);
    assert(picker.click().empty() && targets.requested == Targets::Capacity - 1);
    targets.requested = -1;
    assert(picker.click().empty());
    assert(targets.requested == Targets::Capacity - 1 && menus.notice() == Menu::Notice::None);
    picker.back();
    assert(picker.click().empty());
    assert(menus.page() == Menu::Page::Robots && menus.selection() == 0);
    assert(menus.count() == 0 && targets.requested == -1 && targets.status == Text::None);
    picker.back();
    picker.online = false;
    picker.step(120); // Robots -> Calibrate
    picker.step(120); // Calibrate -> Language
    assert(picker.click().empty());
    auto& local = picker.control.menu();
    assert(local.page() == Menu::Page::Language && local.count() == 4);
    assert(local.language() == Language::English && local.selection() == 0);
    assert(lang::English[local.row(1).label] == "日本語"sv);
    assert(lang::Japanese[local.row(0).label] == "English"sv);
    picker.step(-120);
    assert(picker.click().empty());
    assert(local.takeLanguageRequest() == Language::Japanese && !local.takeLanguageRequest());
    local.setLanguage(Language::Japanese);
    local.languageSaved(true);
    assert(local.notice() == Menu::Notice::Saved);
    picker.silent(130);
    assert(local.notice() == Menu::Notice::None);
    picker.back();
    assert(picker.click().empty() && local.selection() == 1);
    picker.step(120);
    assert(picker.click().empty());
    assert(local.takeLanguageRequest() == Language::English);
    local.languageSaved(false);
    assert(local.notice() == Menu::Notice::SaveFailed && local.language() == Language::Japanese);
    local.setLanguage(static_cast<Language>(255));
    assert(local.language() == Language::English);
    picker.back();
    picker.online = true;
    picker.back();
    picker.silent();
    assert(picker.control.mode() == Mode::Ready);

    // Use the same Mini JoyC orientation as setup(), with the actual rest offset.
    Rig mini;
    mini.control.setAxes(defaultAxes(Model::Mini));
    mini.silent(60, -2, 5);
    assert(mini.tick(-2, 120) == "M 1.00 0.00");
    assert(mini.tick(-2, 5) == "N");
    assert(mini.tick(-2, -120) == "M -1.00 0.00");
    assert(mini.tick(-2, 5) == "N");
    assert(mini.tick(-120, 5) == "M 0.00 -1.00");
    assert(mini.tick(-2, 5) == "N");
    assert(mini.tick(120, 5) == "M 0.00 1.00");
    mini.pad.pressed = true;
    assert(mini.tick(0, -120) == "N");  // Stop immediately. Open only on release.
    mini.silent(10, 0, -120);
    assert(!mini.control.menu().open());
    mini.pad.pressed = false;
    mini.silent(70, 0, -120);
    const auto& menu = mini.control.menu();
    assert(menu.page() == Menu::Page::Categories && menu.selection() == 0);
    mini.silent(4);
    for (int selection : {8, 7, 6, 5, 4}) {
        mini.step(120);
        assert(menu.selection() == selection);
    }
    assert(mini.click().empty() && menu.page() == Menu::Page::Network);
    mini.silent(50, 0, -120);
    assert(mini.click().empty() && menu.notice() == Menu::Notice::None);
    mini.back();
    mini.step(120);
    assert(menu.selection() == 3);  // volume
    mini.step(120);
    assert(menu.selection() == 2);  // LED
    assert(mini.click().empty() && menu.page() == Menu::Page::Led);
    assert(mini.click() == "PIX GAMING");
    assert(menu.notice() == Menu::Notice::Sent);
    mini.silent(45, 0, -120);
    assert(menu.selection() == 2);
    mini.silent(4);
    mini.online = false;
    assert(mini.click().empty() && menu.notice() == Menu::Notice::Offline);
    mini.online = true;
    mini.silent(5);
    assert(mini.click() == "PIX BREATHE");
    mini.control.sendFailed(mini.now, "PIX BREATHE");
    assert(menu.notice() == Menu::Notice::Failed);
    mini.silent(40);
    assert(mini.tick(0, -100, pressA).empty() && !menu.open());
    mini.silent(100, 0, -100); // Cannot start moving with the old menu tilt.
    mini.silent(50);
    assert(mini.click(1).empty() && !menu.open()); // Bounce.
    assert(mini.click(150).empty() && menu.open());
    assert(mini.click(150).empty() && menu.page() == Menu::Page::Led);
    assert(mini.tick(0, 0, pressB) == "PTT 1");
    assert(mini.tick() == "PTT 0");
    mini.silent(10);
    assert(menu.page() == Menu::Page::Led && menu.selection() == 2);
    mini.back();
    mini.back();
    mini.silent();
    assert(mini.control.mode() == Mode::Ready);
    // A held on home stops once, never starts calibration or reopens the menu.
    assert(mini.tick(0, 120) == "M 1.00 0.00");
    assert(mini.tick(0, 120, pressA) == "N");
    for (int i = 0; i < 160; ++i) assert(mini.tick(0, 120, pressA).empty());
    mini.silent(80, 0, 120);
    assert(!menu.open() && mini.control.mode() == Mode::Release);
    mini.silent();
    assert(mini.control.mode() == Mode::Ready);
    // Returning home while a stick click is pending consumes the release.
    assert(mini.click().empty() && menu.open());
    mini.pad.pressed = true;
    mini.silent(10);
    assert(mini.tick(0, 0, pressA).empty() && !menu.open());
    mini.pad.pressed = false;
    mini.silent();
    assert(!menu.open() && mini.control.mode() == Mode::Ready);
    // TX also carries trim reports. Only a PIX frame can replace the current selection.
    assert(!ledIndex("TRIM S+00-02+01+00", 18));
    assert(!ledIndex("UTRIM D+00-02+01+00", 19));
    assert(!ledIndex(nullptr, 0) && !ledIndex("PIX", 3) && !ledIndex("PIXY", 4));
    assert(ledIndex("PIX GAMING", 10) == 0);
    assert(ledIndex("PIX ERROR", 9) == -2 && ledIndex("PIX OFF", 7) == 4);
    assert(ledIndex("PIX 222222222222222", 19) == 6);
    assert(ledIndex("PIX 222222222222221", 19) == -1);

    uint8_t values[] = {0, 1, 2};
    assert(decodeMic(values, 1) == MicState::Muted);
    assert(decodeMic(values + 1, 1) == MicState::On);
    assert(decodeMic(values + 2, 1) == MicState::Unavailable);
    assert(decodeMic(nullptr, 0) == MicState::Unavailable);
    assert(decodeMic(values, 2) == MicState::Unavailable);

    Rig mic;
    mic.silent();
    auto push = [&] {
        mic.holdB = true;
        assert(mic.tick() == "PTT 1" && mic.control.mode() == Mode::Talk);
    };
    auto release = [&](std::string_view expected = "") {
        mic.holdB = false;
        assert(mic.tick() == expected);
        mic.silent(20);
        assert(mic.control.mode() == Mode::Ready);
    };
    push();
    release("PTT 0");  // Even a one-sample tap ends the recording.
    for (const auto state : {MicState::On, MicState::Unavailable, MicState::Pending}) {
        // Neither a fixed-on mic nor an unknown one can become a PTT session.
        mic.micState = state;
        mic.holdB = true;
        mic.silent(120);
        assert(mic.control.mode() == Mode::Ready);
        release();
        mic.holdB = true;
        mic.silent(5);
        release();
    }
    mic.micState = MicState::Muted;
    push();
    mic.silent(40);
    mic.micState = MicState::On;
    mic.silent(1);
    mic.micState = MicState::Muted;
    mic.silent(80);  // A state change cannot re-arm a hold already in progress.
    release("PTT 0");
    mic.now = UINT32_MAX - 200;
    push();
    mic.micState = MicState::On;
    mic.silent(250, 0, 120);
    release("PTT 0");
    mic.micState = MicState::Muted;
    push();
    mic.control.sendFailed(mic.now, "PTT 1");
    assert(mic.control.micFailed());
    assert(mic.tick() == "PTT 0");  // A lost write response might have started recording.
    mic.silent(200);  // Never restart the recording on this hold.
    assert(!mic.control.micFailed());
    release();
    push();
    mic.holdB = false;
    assert(mic.tick() == "PTT 0");
    mic.control.sendFailed(mic.now, "PTT 0");
    assert(mic.control.mode() == Mode::PttRetry);
    mic.silent(7);
    assert(mic.tick() == "PTT 0");
    mic.control.sendFailed(mic.now, "PTT 0");
    mic.silent(7);
    assert(mic.tick() == "PTT 0");
    mic.control.sendFailed(mic.now, "PTT 0");
    mic.online = false;
    mic.silent(1);
    mic.online = true;
    mic.micState = MicState::On;
    mic.silent(150); // A pending end must not affect a new connection.
    mic.micState = MicState::Muted;
    push();
    mic.micState = MicState::On;
    mic.silent(3000);
    mic.micState = MicState::Muted; // Automatic end on the robot.
    mic.silent(150);
    release("PTT 0"); // Idempotent release, no new PTT 1 or click.
    push();
    mic.pad = {};
    assert(mic.tick() == "PTT 0" && mic.control.mode() == Mode::NoPad);
    mic.silent(15);
    mic.pad = {Model::Mini};
    mic.silent(100); // Do not restart a hold after a HAT reconnect.
    release();
    push();
    mic.online = false;
    mic.silent(4);
    mic.online = true;
    mic.silent(120);  // The robot cancels PTT on disconnect. No replay.
    release();
    push();
    mic.silent(30);
    mic.online = false;
    mic.silent(10);
    mic.online = true;
    mic.silent(120);  // No hold carried over to a new link.
    release();
    Rig setup;
    setup.silent();
    setup.calibrate();
    setup.pad.pressed = true;
    assert(setup.tick() == "N");
    setup.silent(150);
    setup.pad.pressed = false;
    setup.silent();
    assert(!setup.control.menu().open() && setup.control.mode() == Mode::Ready);
    Rig offline;
    offline.online = false;
    offline.silent();
    offline.calibrate();
    assert(offline.tick(0, 0, pressA).empty());
    offline.silent();
    assert(offline.control.mode() == Mode::Search);

    // A failed push-to-talk during a gesture should not claim the robot stopped.
    assert(mic.click().empty() && mic.click().empty());
    for (int i = 0; i < 5; ++i) mic.step(-120);
    assert(mic.click() == "POSE wave_hand");
    assert(mic.tick(0, 0, pressA).empty());
    for (int i = 0; i < 140; ++i) assert(mic.tick(0, 0, pressA).empty());
    mic.silent(20);
    assert(mic.control.mode() == Mode::Motion);
    assert(lang::English[mic.control.motionLabel()] == "Wave"sv);
    assert(lang::Japanese[mic.control.motionLabel()] == "手を振る"sv);
    push();
    mic.control.sendFailed(mic.now, "PTT 1");
    assert(mic.tick() == "PTT 0");
    mic.silent(150);
    assert(mic.control.mode() == Mode::Release);
    mic.holdB = false;
    mic.silent(20);
    assert(mic.control.mode() == Mode::Motion && mic.control.motionLabel() == Text::Wave);
    push();
    mic.silent(5);
    mic.holdB = false;
    assert(mic.tick() == "PTT 0");
    mic.silent(20);
    assert(mic.control.mode() == Mode::Motion);
    assert(mic.tick(0, 0, pressA) == "N");
    mic.silent(20);
    assert(mic.control.mode() == Mode::Ready);

    Rig r;
    r.silent(100, 0, 120);  // switched on at full deflection
    assert(r.control.mode() == Mode::Center);
    r.silent(50, -19, 10);
    assert(r.control.mode() == Mode::Ready);
    r.silent(30, -20, 8);
    r.silent(30, 0, 0);  // release a slight tilt during calibration
    r.control.setAxes(FlipX | FlipY);
    r.now = UINT32_MAX - 50;
    assert(r.tick(-19, -120) == "M 1.00 0.00");
    r.silent(11, -19, -120);
    assert(r.tick(-19, -120) == "M 1.00 0.00");
    assert(r.tick(-19, 10) == "N");
    r.silent();
    assert(r.tick(-19, -120) == "M 1.00 0.00");
    r.online = false;
    r.silent(80, -19, -120);
    r.online = true;
    r.silent(80, -19, -120);
    assert(r.control.mode() == Mode::Release);
    r.silent();
    assert(r.tick(-19, -120) == "M 1.00 0.00");
    r.pad = {};
    assert(r.tick() == "N");
    r.silent();
    r.pad = {Model::Hat};
    r.silent(50, 127, 127);
    r.silent();
    assert(r.tick(-120, 0) == "M 0.00 1.00");
    r.control.sendFailed(r.now, "M 0.00 1.00");
    r.silent(7, -120);
    assert(r.tick(-120) == "N");
    r.silent(50, -120);
    assert(r.control.mode() == Mode::Release);
    r.silent();
    assert(r.control.mode() == Mode::Ready);

    // Test all rotations and reflections, including swapped physical axes.
    for (int flags = 0; flags < 8; ++flags) {
        Rig a;
        a.silent();
        a.calibrate();
        int v = (flags & FlipY) ? -120 : 120;
        int h = (flags & FlipX) ? -120 : 120;
        int ux = (flags & Swap) ? v : 0, uy = (flags & Swap) ? 0 : v;
        int rx = (flags & Swap) ? 0 : h, ry = (flags & Swap) ? h : 0;
        a.silent(20, ux, uy);
        a.silent(20);
        a.silent(20, ux, uy);  // the same axis is not a valid second direction
        assert(a.control.mode() == Mode::Right);
        a.silent(20, rx, ry);
        a.silent();
        assert(a.control.axes() == flags);
        assert(a.tick(ux, uy) == "M 1.00 0.00");
        assert(a.tick() == "N");
        assert(a.tick(rx, ry) == "M 0.00 1.00");
        assert(a.tick() == "N");
    }

    Rig all;
    all.silent();
    for (int x = -128; x <= 127; ++x) {
        for (int y = -128; y <= 127; ++y) {
            all.now += 120;
            auto frame = all.tick(x, y);
            if (std::abs(x) <= 16 && std::abs(y) <= 16) {
                assert(frame.empty() || frame == "N");
                continue;
            }
            float vx = 0, omega = 0;
            assert(frame.size() <= 20 && std::sscanf(frame.c_str(), "M %f %f", &vx, &omega) == 2);
            assert(vx*vx + omega*omega <= 1.015f); // rounded to two decimal places
            assert(std::abs(y) <= 16 ? vx == 0 : vx*y > 0);
            assert(std::abs(x) <= 16 ? omega == 0 : omega*x > 0);
        }
    }
    std::puts("PASS: four-leg trim, speaker volume, network status, language, B push-to-talk, stick menu, A home/stop, robot selection, center, loss, retry, wraparound, calibration and 65536 axis pairs");
}
