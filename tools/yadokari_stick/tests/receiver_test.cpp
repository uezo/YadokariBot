/*
From tools/yadokari_stick in the YadokariBot repository:
R=../..
c++ -std=c++17 -pthread -Isrc -I"$R/tests/host/ble" -I"$R/tests/host/microphone" \
    -I"$R/tests/host" -I"$R/src" -I"$R/examples/firmware/src" \
    tests/receiver_test.cpp src/Controller.cpp src/Menu.cpp \
    "$R/src/BleController.cpp" "$R/src/ControlCommandParser.cpp" "$R/src/MicrophoneInput.cpp" \
    -o /tmp/yadokari_receiver_test && /tmp/yadokari_receiver_test
*/
#include "Controller.h"
#include "BleController.h"
#include "BleVolume.h"
#include "Microphone.h"
#include "MicrophoneInput.h"
#include "Network.h"
#include "LedPattern.h"
#include "LegCalibration.h"
#include <M5Unified.h>
#include <NimBLEDevice.h>
#include <cassert>
#include <string>
#include <string_view>

using namespace yadokaribot;

int main() {
    MicrophoneInput mic;
    assert(mic.begin(true));
    BleController robot;
    robot.setMicrophoneSource(&mic);
    static calibration::Command lastTrim;
    assert(robot.onCommand("TRIM", [](std::string_view payload) {
        lastTrim = calibration::parse(payload);
    }));
    static std::string appliedPixels;
    assert(robot.onCommand("PIX", [](std::string_view payload) {
        ledstrip::Pattern pattern;
        assert(pattern.parse(payload));
        appliedPixels = pattern.bleCommand();
    }));
    assert(robot.begin());
    robot.handleConnect();
    // Decode the robot's actual characteristic, both on first read and on changes.
    const auto& network = NimBLEDevice::server.service.characteristics.at(BleController::kNetworkCharUuid);
    auto decode = [](const std::string& bytes) {
        return stick::decodeNetwork(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
    };
    assert(decode(network.value) == stick::Network{});
    using Wifi = NetworkStatus::Wifi;
    using Ws = NetworkStatus::WebSocket;
    using State = stick::LinkState;
    NetworkStatus status;
    auto publish = [&](Wifi wifi, Ws ws, stick::Network expected) {
        status.wifi = wifi;
        status.ws = ws;
        robot.publishNetworkStatus(status);
        assert(decode(network.value) == expected);
        assert(decode(network.lastNotification) == expected);
    };
    publish(Wifi::Unconfigured, Ws::Unconfigured, {State::Unconfigured, State::Unconfigured});
    status.wifiSave.record(true);
    publish(Wifi::NoSsid, Ws::WaitingForWifi, {State::NoSsid, State::WaitingForWifi});
    publish(Wifi::Failed, Ws::WaitingForWifi, {State::Failed, State::WaitingForWifi});
    publish(Wifi::Connecting, Ws::WaitingForWifi, {State::Connecting, State::WaitingForWifi});
    publish(Wifi::Connected, Ws::Connecting, {State::Connected, State::Connecting});
    publish(Wifi::Connected, Ws::Connected, {State::Connected, State::Connected});
    status.wsSave.record(false);
    publish(Wifi::Connected, Ws::Disconnected, {State::Connected, State::Disconnected});
    publish(Wifi::Disconnected, Ws::WaitingForWifi, {State::Disconnected, State::WaitingForWifi});
    auto& rx = NimBLEDevice::server.service.characteristics.at(BleController::kRxCharUuid);
    NimBLEConnInfo info;
    auto& volumeReport = NimBLEDevice::server.service.characteristics.at(BleController::kVolumeCharUuid);
    volumeReport.callbacks->onRead(&volumeReport, info);  // No speaker in the host fixture.
    assert(volumeReport.value.empty());
    assert(stick::decodeVolume(reinterpret_cast<const uint8_t*>(volumeReport.value.data()),
                               volumeReport.value.size()) == -1);
    auto& report = NimBLEDevice::server.service.characteristics.at(BleController::kMicrophoneCharUuid);
    auto micState = [&] {
        return stick::decodeMic(reinterpret_cast<const uint8_t*>(report.value.data()), report.value.size());
    };
    stick::Controller controller;
    uint32_t now = 0;
    auto tick = [&](int x = 0, int y = 0, bool stickPressed = false, stick::Buttons buttons = {}) {
        now += 10;
        return controller.tick(now, robot.isConnected(), {stick::Model::Hat, x, y, stickPressed},
                               buttons, micState());
    };
    auto send = [&](const char* frame) {
        assert(frame && *frame);
        rx.value = frame;
        assert(rx.value.size() <= 20);
        rx.callbacks->onWrite(&rx, info);
    };
    ControlCommand cmd;
    auto expect = [&](ControlAction action) {
        assert(robot.pollCommand(cmd) && cmd.action == action);
        ControlCommand extra;
        assert(!robot.pollCommand(extra));
    };

    for (int i = 0; i < 400; ++i) assert(!tick());
    assert(controller.mode() == stick::Mode::Ready);
    using Page = stick::Menu::Page;
    constexpr stick::Buttons buttonA{true, false}, buttonB{false, true};
    auto holdB = [&] { return tick(0, 0, false, buttonB); };
    auto beginPtt = [&] {
        assert(micState() == stick::MicState::Muted);
        send(holdB());
        assert(rx.value == "PTT 1");
        expect(ControlAction::StartPushToTalk);
        assert(mic.startPushToTalk());
        assert(mic.isMuted() && mic.isPushToTalkActive());
        robot.update();
        assert(micState() == stick::MicState::On);
        M5.Mic.waitForRequest();
        for (int i = 0; i < 8; ++i) M5.Mic.finish(1234);
        for (int i = 0; i < 150; ++i) assert(!holdB());
    };
    auto pushToTalk = [&] {
        const auto page = controller.menu().page();
        const int selection = controller.menu().selection();
        beginPtt();
        if (page == Page::Closed) {
            send(tick(0, 0, false, {true, true}));  // A still stops motion while B is held.
            expect(ControlAction::StandNeutral);
            assert(!holdB() && mic.isPushToTalkActive());
        }
        send(tick());  // End on the first released sample, without a click.
        assert(rx.value == "PTT 0");
        expect(ControlAction::EndPushToTalk);
        const auto recording = mic.finishPushToTalk();
        assert(recording.samples == 8 * mic.frameSamples() && recording.pcm.get()[0] == 1234);
        assert(mic.isMuted() && !mic.isPushToTalkActive());
        robot.update();
        assert(micState() == stick::MicState::Muted);
        for (int i = 0; i < 20; ++i) assert(!tick());
        assert(controller.menu().page() == page && controller.menu().selection() == selection);
    };
    pushToTalk();

    // A lost link cancels the recording without submitting it or replaying a button.
    beginPtt();
    robot.handleDisconnect();
    expect(ControlAction::CancelPushToTalk);
    mic.stopCapture();
    assert(!mic.finishPushToTalk().pcm);
    assert(!holdB());
    robot.handleConnect();
    robot.update();
    assert(micState() == stick::MicState::Muted);
    for (int i = 0; i < 100; ++i) assert(!holdB());
    for (int i = 0; i < 20; ++i) assert(!tick());

    // Another controller can leave the mic on for continuous conversation.
    send("MIC 1");
    expect(ControlAction::UnmuteMic);
    mic.setMuted(false);
    robot.update();
    assert(micState() == stick::MicState::On);
    for (int i = 0; i < 100; ++i) assert(!holdB());
    for (int i = 0; i < 20; ++i) assert(!tick());
    assert(!mic.isMuted() && !mic.isPushToTalkActive());
    send("MIC 0");
    expect(ControlAction::MuteMic);
    mic.setMuted(true);
    robot.update();

    auto stopWithA = [&] {
        send(tick(0, 0, false, buttonA));
        assert(rx.value == "N");
        expect(ControlAction::StandNeutral);
        for (int i = 0; i < 100; ++i) assert(!tick(0, 0, false, buttonA));
        for (int i = 0; i < 20; ++i) assert(!tick());
        assert(controller.mode() == stick::Mode::Ready && !controller.menu().open());
    };
    stopWithA();
    auto drive = [&](int x, int y, float vx, float omega) {
        send(tick(x, y));
        expect(ControlAction::Move);
        assert(cmd.vx == vx && cmd.omega == omega);
        send(tick());
        assert(rx.value == "N");
        expect(ControlAction::StandNeutral);
        assert(!tick());
    };
    drive(0, 120, 1, 0);
    drive(0, -120, -1, 0);
    drive(-120, 0, 0, -1);
    drive(120, 0, 0, 1);
    drive(90, -90, -0.71f, 0.71f);

    // Exercise the menu through the same inputs as the physical controller.
    // Opening a list, navigating it and backing out must not send movement.
    auto clickStick = [&] {
        for (int i = 0; i < 6; ++i) assert(!tick(0, 0, true));
        return tick();
    };
    auto enter = [&](Page page) {
        assert(!clickStick() && controller.menu().page() == page);
    };
    auto back = [&] {
        const auto page = controller.menu().page();
        const auto target = page == Page::LegAngle ? Page::Trim :
                            page == Page::Categories ? Page::Closed : Page::Categories;
        for (int i = 0; i < 60; ++i) assert(!tick(-120, 0));
        assert(controller.menu().page() == target);
        assert(!tick());
    };
    auto home = [&] {
        assert(controller.menu().open());
        assert(!tick(0, 0, false, buttonA) && !controller.menu().open());
        // Holding the same A through the transition must not stop the gesture.
        for (int i = 0; i < 20; ++i) assert(!tick(0, 0, false, buttonA));
        for (int i = 0; i < 20; ++i) assert(!tick());
    };
    auto stickDown = [&] {
        assert(!tick(0, -120) && !tick());
    };
    auto select = [&](const std::string& frame) {
        send(clickStick());
        assert(rx.value == frame);
        assert(!tick());
    };
    enter(Page::Categories);
    enter(Page::Motion);
    pushToTalk();
    select("D"); expect(ControlAction::Dance);
    stickDown(); select("W"); expect(ControlAction::Wiggle);
    stickDown(); select("C"); expect(ControlAction::Crouch);
    stickDown(); select("N"); expect(ControlAction::StandNeutral);
    for (const char* name : {"prone", "wave_hand", "tilt_left", "tilt_right",
                             "tilt_forward", "tilt_backward"}) {
        stickDown();
        select(std::string("POSE ") + name);
        expect(ControlAction::SetPose);
        assert(std::string_view(cmd.arg1) == name);
        if (std::string_view(name) == "wave_hand") {
            pushToTalk();  // B works inside a list without confirming the pose again.
            home();
            assert(controller.mode() == stick::Mode::Motion);
            assert(controller.motionLabel() == stick::Text::Wave);
            stopWithA();  // A fresh press on Home does stop the pose.
            enter(Page::Categories);
            enter(Page::Motion);
        }
    }
    back();
    stickDown();
    enter(Page::Face);
    bool first = true;
    for (const char* name : {"happy", "surprised", "struggling", "sleepy", "angry",
                             "walking", "neutral"}) {
        if (!first) stickDown();
        first = false;
        select(std::string("FACE ") + name);
        expect(ControlAction::SetFace);
        assert(std::string_view(cmd.arg1) == name);
    }
    back();
    stickDown();
    enter(Page::Led);  // LEDs use the example's PIX callback, outside the motion queue.
    auto led = [&](const std::string& payload) {
        appliedPixels.clear();
        select("PIX " + payload);
        assert(appliedPixels == rx.value);
        assert(!robot.pollCommand(cmd));
    };
    led("GAMING");
    for (const char* preset : {"COMET", "BREATHE", "CANDLE", "OFF"}) {
        stickDown();
        led(preset);
    }
    for (char color = '1'; color <= '9'; ++color) {
        stickDown();
        led(std::string(15, color));
    }
    back();
    enter(Page::Led);  // Reenter the same list at the last selection.
    led(std::string(15, '9'));
    home();
    // A subsequent face/LED choice must not cancel the last pose on exit.
    assert(controller.mode() == stick::Mode::Motion);
    assert(controller.motionLabel() == stick::Text::TiltBackward);

    // The actual receiver must see only the confirmed volume, and the
    // speaker-to-BLE conversion must round-trip both limits, including mute.
    enter(Page::Categories);  // The category cursor is still on LEDs.
    stickDown();
    enter(Page::Volume);
    auto& volume = controller.menu().volume();
    auto changeVolume = [&](int current, int direction, int wanted) {
        volume.report(now, current);
        assert(!tick(0, direction) && !tick());
        assert(!robot.pollCommand(cmd));
        select("VOL " + std::to_string(wanted));
        expect(ControlAction::SetVolume);
        const uint8_t percent = blevolume::percent(cmd.speakerVolume);
        assert(percent == wanted);
        for (int i = 0; i < 25; ++i) assert(!tick());
        volume.report(now, stick::decodeVolume(&percent, 1));
        assert(volume.state() == stick::Volume::State::Applied && volume.actual() == wanted);
        assert(micState() == stick::MicState::Muted);
    };
    changeVolume(53, 120, 58);
    changeVolume(97, 120, 100);
    changeVolume(4, -120, 0);
    changeVolume(0, 120, 5);
    back();
    back();
    for (int i = 0; i < 50; ++i) assert(!tick());
    assert(controller.mode() == stick::Mode::Motion);

    // Leave movement in the receiver queue. Pressing the stick must clear it
    // immediately and releasing into the menu must not resume travel.
    send(tick(0, 120));
    send(tick(0, 120, true));
    assert(rx.value == "N");
    expect(ControlAction::StandNeutral);
    for (int i = 0; i < 5; ++i) assert(!tick(0, 120, true));
    assert(!controller.menu().open());
    assert(!tick(0, 120) && controller.menu().page() == Page::Categories);
    for (int i = 0; i < 100; ++i) assert(!tick(0, 120));
    assert(!tick());
    home();
    drive(0, 120, 1, 0);

    // The network page is read-only. Leg adjustment shares TX with LED reports.
    enter(Page::Categories);
    stickDown();
    enter(Page::Network);
    assert(!clickStick());
    back();
    stickDown();
    enter(Page::Trim);
    send(tick());
    assert(rx.value == "TRIM GET" && lastTrim.kind == calibration::Command::Get && !robot.pollCommand(cmd));
    const auto& tx = NimBLEDevice::server.service.characteristics.at(BleController::kTxCharUuid);
    robot.publish("PIX CANDLE");
    const auto& trim = controller.menu().trim();
    auto replyTrim = [&](char status, const LegTrim& values) {
        calibration::Frame frame;
        calibration::Reply{status, ""}.format(frame, values, calibration::Source::Ble);
        robot.notify(frame);
        const auto& bytes = tx.lastNotification;
        const auto report = stick::decodeTrim(bytes.data(), bytes.size());
        assert(report && report->status == status && !report->usb);
        assert(!stick::ledIndex(bytes.data(), bytes.size()) && tx.value == "PIX CANDLE");
        controller.reportTrim(*report);
        assert(trim.status() == status);
        for (int i = 0; i < 4; ++i) assert(trim.value(i) == values[i]);
        assert(!robot.pollCommand(cmd));
        lastTrim = {};
    };
    LegTrim values{2, 0, 14, -14};
    replyTrim('S', values);
    auto editLeg = [&](int leg, int step, const char* frame) {
        assert(controller.menu().selection() == leg);
        enter(Page::LegAngle);
        // Moving the lever edits a draft. Only the click sends an absolute angle.
        assert(!tick(0, step * 120) && !tick());
        assert(trim.value(leg) == values[leg] && lastTrim.kind == calibration::Command::Invalid);
        select(frame);
        assert(lastTrim.kind == calibration::Command::Set && lastTrim.leg == leg);
        assert(lastTrim.degrees == values[leg] + step);
        values[leg] = lastTrim.degrees;
        replyTrim('D', values);
        assert(controller.menu().page() == Page::LegAngle);
        back();
        assert(controller.menu().selection() == leg);
    };
    editLeg(0, 1, "TRIM FL 3");
    stickDown(); editLeg(1, -1, "TRIM FR -1");
    stickDown(); editLeg(2, 1, "TRIM RL 15");
    stickDown(); editLeg(3, -1, "TRIM RR -15");
    stickDown();
    select("TRIM SAVE");
    assert(lastTrim.kind == calibration::Command::Save);
    const auto saved = values;
    replyTrim('S', saved);
    assert(!tick(0, 120) && !tick());
    editLeg(3, 1, "TRIM RR -14");
    stickDown();
    stickDown();
    select("TRIM UNDO");
    assert(lastTrim.kind == calibration::Command::Undo);
    replyTrim('S', saved);
    stickDown();
    select("N");
    expect(ControlAction::StandNeutral);
    // Neutral has no trim acknowledgement. The controller requests a fresh snapshot.
    const char* refresh = nullptr;
    for (int i = 0; i < 100 && !refresh; ++i) refresh = tick();
    send(refresh);
    assert(rx.value == "TRIM GET" && lastTrim.kind == calibration::Command::Get);
    replyTrim('S', saved);
    stickDown();
    select("TRIM GET");
    assert(lastTrim.kind == calibration::Command::Get);
    replyTrim('S', saved);
    back();
    // Local direction calibration still sits immediately before Robots.
    stickDown();
    enter(Page::Language);
    stickDown();
    assert(!clickStick());
    assert(controller.menu().takeLanguageRequest() == stick::Language::Japanese);
    back();
    stickDown();
    stickDown();
    enter(Page::Robots);
    back();
    assert(!tick(0, 120) && !tick());
    assert(controller.menu().row(controller.menu().selection()).label == stick::Text::Calibrating);
    assert(!robot.pollCommand(cmd));
    select("N");
    expect(ControlAction::StandNeutral);
    assert(!controller.menu().open() && controller.mode() == stick::Mode::Up);
    for (int i = 0; i < 15; ++i) assert(!tick(0, -120));
    for (int i = 0; i < 15; ++i) assert(!tick());
    assert(controller.mode() == stick::Mode::Right);
    for (int i = 0; i < 15; ++i) assert(!tick(120, 0));
    for (int i = 0; i < 20; ++i) assert(!tick());
    assert(controller.axes() == stick::FlipY);
    drive(0, -120, 1, 0);
    if (mic_test::worker.joinable()) mic_test::worker.join();
}
