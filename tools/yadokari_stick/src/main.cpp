#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>
#include "Controller.h"
#include "RobotLink.h"
#include "Screen.h"
#include "lang/All.h"

namespace {
constexpr char kLanguageKey[] = "lang";

stick::Controller control;
Preferences settings;
bool canSave = false;
stick::Model lastModel = stick::Model::None;

const stick::Dictionary& language() {
    return stick::lang::dictionary(control.menu().language());
}

void updateLanguage() {
    auto& menu = control.menu();
    const auto requested = menu.takeLanguageRequest();
    if (!requested) return;
    const bool saved = *requested == menu.language() ||
        (canSave && settings.putUChar(kLanguageKey, static_cast<uint8_t>(*requested)) == 1);
    if (saved) menu.setLanguage(*requested);
    menu.languageSaved(saved);
    Serial.printf("[stick] lang=%s saved=%d\n", language().code, saved);
}

// Per-HAT direction corrections only. Center drift is measured fresh at startup.
const char* key(stick::Model model) {
    // Version the Mini key so old inverted calibration cannot override the fix.
    return model == stick::Model::Hat ? "hat" : "mini-v2";
}
void loadAxes(stick::Model model) {
    const uint8_t defaults = stick::defaultAxes(model);
    control.setAxes(canSave ? settings.getUChar(key(model), defaults) : defaults);
    Serial.printf("[joy] direction flags=%u\n", control.axes());
}
void report(uint32_t now, const stick::Sample& pad, bool online) {
    using stick::Mode;
    static uint32_t last = 0;
    static Mode previous = Mode::NoPad;
    const auto mode = control.mode();
    if (mode == previous && now - last < 5000) return;
    previous = mode;
    last = now;
    const char* sensor = pad.model == stick::Model::None ? "none" :
                         pad.model == stick::Model::Hat ? "hat" : "mini";
    const char* state = mode == Mode::Ready ? "ready" : mode == Mode::Drive ? "drive" :
                        mode == Mode::Talk ? "ptt" :
                        mode == Mode::PttRetry ? "retry-ptt-end" :
                        mode == Mode::Stop ? "stop" : mode == Mode::Search ? "search" :
                        mode == Mode::NoPad ? "missing" : mode == Mode::Center ? "center" :
                        mode == Mode::Motion ? "motion" : mode == Mode::Menu ? "menu" :
                        mode == Mode::Retry ? "retry" : "adjust";
    Serial.printf("[stick] %lu ms lcd=%dx%d pad=%s raw=%d,%d click=%d BLE=%s state=%s heap=%u\n",
                  (unsigned long)now, M5.Display.width(), M5.Display.height(), sensor,
                  pad.x, pad.y, pad.pressed, online ? "connected" : "offline", state,
                  ESP.getFreeHeap());
}
}

void setup() {
    auto config = M5.config();
    config.serial_baudrate = 115200;
    config.internal_mic = false;  // The microphone shares GPIO0 with the HAT.
    config.internal_spk = false;
    config.internal_imu = false;
    config.internal_rtc = false;
    M5.begin(config);
    canSave = settings.begin("yado-stick", false);
    if (canSave) {
        control.menu().setLanguage(static_cast<stick::Language>(settings.getUChar(kLanguageKey, 0)));
    }
    stick::beginScreen();
    Serial.printf("[stick] YadokariStick 1.14 lang=%s lcd_rotation=%u\n",
                  language().code, M5.Display.getRotation());
    stick::beginJoystick();
    stick::drawScreen(control, lastModel, false, millis(), language());
    robotlink::begin(canSave ? &settings : nullptr);
}

void loop() {
    M5.update();
    const uint32_t now = millis();
    const bool online = robotlink::connected();
    const auto pad = stick::readJoystick(now);
    if (pad.model != lastModel) {
        lastModel = pad.model;
        if (lastModel != stick::Model::None) loadAxes(lastModel);
    }
    const stick::Buttons buttons{M5.BtnA.isPressed(), M5.BtnB.isPressed()};
    while (auto report = robotlink::takeTrim()) control.reportTrim(*report);
    const auto before = control.axes();
    const char* cmd = control.tick(now, online, pad, buttons, robotlink::micState());
    if (cmd) {
        if (robotlink::send(cmd)) Serial.printf("[BLE] sent %s\n", cmd);
        else {
            Serial.println("[BLE] Write failed");
            control.sendFailed(millis(), cmd);
        }
    }
    updateLanguage();
    if (before != control.axes()) {
        const bool saved = canSave && settings.putUChar(key(pad.model), control.axes()) == 1;
        Serial.printf("[joy] direction flags=%u saved=%d\n", control.axes(), saved);
    }
    // Process the picker before the scanner decides whether to auto-connect.
    const auto page = control.menu().page();
    robotlink::update(page == stick::Menu::Page::Robots, control.targets(),
                      page == stick::Menu::Page::Network);
    if (page == stick::Menu::Page::Volume && robotlink::connected()) {
        auto& volume = control.menu().volume();
        if (volume.needsRead(millis())) {
            const int percent = robotlink::readVolume();
            volume.report(millis(), percent);
            Serial.printf("[BLE] Volume=%d\n", percent);
        }
    }
    const bool linked = robotlink::connected();
    report(now, pad, linked);
    static uint32_t lastFrame = 0;
    if (now - lastFrame >= 70) {
        lastFrame = now;
        stick::drawScreen(control, pad.model, linked, now, language(),
                          robotlink::ledIndex(), robotlink::micState(), robotlink::network());
    }
    delay(10);
}
