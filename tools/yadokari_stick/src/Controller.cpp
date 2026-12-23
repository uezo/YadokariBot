#include "Controller.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace stick {
namespace {
constexpr int kCenterSamples = 24;
constexpr int kRestSamples = 15;
constexpr int kDeadZone = 16;
constexpr int kFullScale = 108;
constexpr uint32_t kRepeatMs = 120;
constexpr uint32_t kRetryMs = 80;
constexpr uint32_t kMinClickMs = 24;
constexpr uint32_t kPoseMs = 10000;  // YadokariBot MotionController::kManualPoseDurationMs
}

bool Controller::learnCenter(Sample pad) {
    if (samples_ == kCenterSamples) return true;
    if (pad.pressed || std::abs(pad.x) > 25 || std::abs(pad.y) > 25) {
        samples_ = sumX_ = sumY_ = 0;
        return false;
    }
    if (samples_ && (std::abs(pad.x - sumX_ / samples_) > 6 ||
                     std::abs(pad.y - sumY_ / samples_) > 6)) {
        samples_ = sumX_ = sumY_ = 0;
    }
    sumX_ += pad.x;
    sumY_ += pad.y;
    if (++samples_ < kCenterSamples) return false;
    centerX_ = sumX_ / samples_;
    centerY_ = sumY_ / samples_;
    return true;
}

void Controller::mapMotion(int x, int y) {
    // A light touch during power-up must not turn release to zero into a command.
    if (std::abs(x + centerX_) <= 12) x = 0;
    if (std::abs(y + centerY_) <= 12) y = 0;
    if (axes_ & Swap) std::swap(x, y);
    if (axes_ & FlipX) x = -x;
    if (axes_ & FlipY) y = -y;
    // Suppress cross-axis drift on straight walks and pure turns.
    if (std::abs(x) <= kDeadZone) x = 0;
    if (std::abs(y) <= kDeadZone) y = 0;
    const float radius = std::sqrt(float(x*x + y*y));
    if (radius == 0) return;
    const float speed = std::clamp((radius - kDeadZone) / (kFullScale - kDeadZone), 0.10f, 1.0f);
    turn_ = std::lround(x * speed * 100 / radius);
    forward_ = std::lround(y * speed * 100 / radius);
}

// Optional direction setup. Record two distinct axes, separated by a release.
void Controller::adjust(int x, int y) {
    if (setup_ == Setup::Release) {
        mode_ = Mode::Release;
        if (std::abs(x) > kDeadZone || std::abs(y) > kDeadZone) stable_ = 0;
        else if (++stable_ >= 10) {
            stable_ = 0;
            setup_ = Setup::Right;
        }
        return;
    }
    const bool up = setup_ == Setup::Up;
    mode_ = up ? Mode::Up : Mode::Right;
    const bool useX = std::abs(x) > std::abs(y);
    const int axis = useX ? x : y;
    const int other = useX ? y : x;
    if (std::abs(axis) < 60 || std::abs(other) > 32 ||
        (!up && useX == bool(candidate_ & Swap))) {
        stable_ = 0;
        return;
    }
    const uint8_t flags = up ? (useX ? Swap : 0) | (axis < 0 ? FlipY : 0)
                             : (candidate_ & (Swap | FlipY)) | (axis < 0 ? FlipX : 0);
    if (candidate_ != flags) stable_ = 0;
    candidate_ = flags;
    if (++stable_ < 10) return;
    stable_ = 0;
    if (up) setup_ = Setup::Release;
    else {
        axes_ = candidate_;
        setup_ = Setup::Off;
        mode_ = Mode::Release;
    }
}

void Controller::disarm(bool clearMotion) {
    armed_ = moving_ = false;
    resting_ = 0;
    if (clearMotion) motion_ = Text::None;
}

const char* Controller::stop() {
    moving_ = false;
    motion_ = Text::None;
    return "N";
}

void Controller::reportTrim(const TrimReport& report) {
    // A release after an incoming report must not apply a new value.
    if (menu_.viewingTrim() && menu_.trim().report(report)) clickValid_ = false;
}

void Controller::sendFailed(uint32_t now, std::string_view command) {
    if (menu_.viewingTrim() && command.substr(0, 5) == "TRIM ") {
        menu_.trim().writeFailed();
        return;
    }
    if (menu_.page() == Menu::Page::Volume && command.substr(0, 4) == "VOL ") {
        menu_.volume().writeFailed(now);
        return;
    }
    if (command == "PTT 1" || command == "PTT 0") {
        // A lost write response may still have started a recording.
        // Only retry the end command, and only on this live link.
        micFailed_ = true;
        micFailedAt_ = now;
        mode_ = Mode::PttRetry;
        retryPttEnd_ = command == "PTT 1" ? now - kRetryMs : now;
        return;
    }
    if (menu_.open() && menu_.notice() == Menu::Notice::Sent) {
        // Do not replace a failed face or light selection with a motion command.
        menu_.failed();
        if (menu_.page() == Menu::Page::Motion) motion_ = Text::None;
        return;
    }
    // Never replay motion. Only retry neutral on the same live link.
    menu_.close();
    disarm();
    retryStop_ = now;
    if (mode_ != Mode::Talk) mode_ = Mode::Retry;
}

const char* Controller::confirm(uint32_t now, bool linked) {
    mode_ = Mode::Menu;
    waitMenuCenter_ = turn_ || forward_;
    if (!menu_.open()) {
        menu_.enter(forward_);
        return nullptr;
    }
    // Keep local settings and robot selection usable offline.
    const char* command = menu_.confirm(now, forward_, linked && clickLinked_);
    if (menu_.viewingTrim() && command && command[0] == 'N') return stop();
    if (menu_.page() == Menu::Page::Calibrate) {
        menu_.close();
        disarm();
        setup_ = Setup::Up;
        mode_ = Mode::Up;
        stable_ = 0;
        return linked ? stop() : nullptr;
    }
    if (command && menu_.page() == Menu::Page::Motion) {
        motion_ = command[0] == 'N' ? Text::None : menu_.row(menu_.selection()).label;
        actionStart_ = now;
    }
    return command;
}

const char* Controller::tick(uint32_t now, bool linked, Sample pad, Buttons buttons, MicState mic) {
    turn_ = forward_ = 0;
    const bool pressA = buttons.aPressed && !previous_.aPressed;
    const bool pressB = buttons.bPressed && !previous_.bPressed;
    const bool click = pad.pressed && !pressed_;
    const bool release = !pad.pressed && pressed_;
    previous_ = buttons;
    pressed_ = pad.pressed;
    if (!linked || now - micFailedAt_ >= 1500) micFailed_ = false;
    if (now - actionStart_ >= kPoseMs) motion_ = Text::None;
    if (!linked) {
        if (menu_.page() == Menu::Page::Volume) menu_.volume() = {};
        if (menu_.viewingTrim()) {
            menu_.resetTrim();
            clickValid_ = false;
        }
        disarm();
        retryStop_.reset();
        retryPttEnd_.reset();
        // Never carry a held button or a release to a different robot.
        if (mode_ == Mode::Talk) mode_ = Mode::Release;
        clickLinked_ = bPending_ = false;
    }
    if (pad.model != model_) {
        const bool active = moving_ || motion_ != Text::None;
        const bool talking = mode_ == Mode::Talk || retryPttEnd_;
        model_ = pad.model;
        samples_ = sumX_ = sumY_ = 0;
        setup_ = Setup::Off;
        menu_.close();
        clickValid_ = bPending_ = false;
        disarm();
        mode_ = model_ == Model::None ? Mode::NoPad : Mode::Center;
        if (talking) {
            retryPttEnd_.reset();
            return "PTT 0";
        }
        if (active) return stop();
    }
    // A is edge-triggered. Holding it across the transition home must not
    // stop a gesture the user just selected.
    if (pressA) {
        clickValid_ = bPending_ = false;
        setup_ = Setup::Off;
        disarm(false);
        if (menu_.open()) {
            menu_.close();
            if (mode_ != Mode::Talk) mode_ = Mode::Release;
        } else if (linked) {
            retryStop_ = now - kRetryMs;  // Due immediately, even during PTT.
            if (mode_ != Mode::Talk) mode_ = Mode::Stop;
        }
    }
    // N and PTT 0 can be due on the same sample. Give release priority
    // without losing the stop, even when either BLE write needs a retry.
    if (mode_ == Mode::Talk && !buttons.bPressed) {
        waitMenuCenter_ = true;
        mode_ = menu_.open() ? Mode::Menu : Mode::Release;
        return "PTT 0";
    }
    if (retryPttEnd_ || retryStop_) {
        clickValid_ = bPending_ = false;
        if (retryPttEnd_ && now - *retryPttEnd_ >= kRetryMs) {
            retryPttEnd_.reset();
            return "PTT 0";
        }
        if (retryStop_ && now - *retryStop_ >= kRetryMs) {
            retryStop_.reset();
            return stop();
        }
        return nullptr;
    }
    if (model_ == Model::None) {
        mode_ = Mode::NoPad;
        return nullptr;
    }
    if (buttons.aPressed || mode_ == Mode::Talk) return nullptr;
    if (!learnCenter(pad)) {
        mode_ = Mode::Center;
        return nullptr;
    }
    const int x = pad.x - centerX_, y = pad.y - centerY_;
    if (setup_ != Setup::Off) {
        if (click) {
            setup_ = Setup::Off;
            mode_ = Mode::Stop;
            return linked ? stop() : nullptr;
        }
        adjust(x, y);
        return nullptr;
    }

    // Start on the B edge. Only a drive stop needs a separate sample.
    const bool trimming = menu_.viewingTrim();
    if (!buttons.bPressed || !linked || mic != MicState::Muted || pad.pressed || trimming) {
        bPending_ = false;
    } else if (pressB && !release) {
        bPending_ = true;
        micFailed_ = false;
    }
    if (bPending_) {
        if (moving_) {
            // Stop driving before suspending motion updates for PTT.
            mode_ = Mode::Stop;
            return stop();
        }
        bPending_ = false;
        disarm(false);
        mode_ = Mode::Talk;
        return "PTT 1";
    }
    mapMotion(x, y);
    const bool tilted = forward_ || turn_;
    if (click) {
        clickStart_ = now;
        clickValid_ = true;
        clickLinked_ = linked;
        if (!menu_.open()) {
            const bool wasMoving = moving_;
            disarm(false);
            if (wasMoving) {
                mode_ = Mode::Stop;
                return stop();
            }
        }
    }
    if (pressed_) return nullptr;
    if (release && clickValid_) {
        clickValid_ = false;
        if (now - clickStart_ >= kMinClickMs) return confirm(now, linked);
    }
    if (menu_.open()) {
        mode_ = Mode::Menu;
        // A sustained left tilt goes back exactly one level. Ignore diagonal
        // drift during vertical scrolling and wait for neutral before reuse.
        if (!tilted) waitMenuCenter_ = false;
        if (waitMenuCenter_) return nullptr;
        if (turn_ <= -35 && -turn_ > std::abs(forward_)) {
            menu_.back(forward_);
            waitMenuCenter_ = true;
            if (!menu_.open()) {
                disarm(false);
                mode_ = Mode::Release;
            }
            return nullptr;
        }
        menu_.navigate(now, std::abs(forward_) >= std::abs(turn_) ? forward_ : 0);
        if (trimming && linked) return menu_.trim().poll(now);
        return nullptr;
    }
    if (!linked) {
        mode_ = Mode::Search;
        return nullptr;
    }
    if (!armed_) {
        mode_ = Mode::Release;
        if (tilted || buttons.bPressed) resting_ = 0;
        else if (++resting_ >= kRestSamples) {
            armed_ = true;
            mode_ = motion_ != Text::None ? Mode::Motion : Mode::Ready;
        }
        return nullptr;
    }
    if (tilted) {
        mode_ = Mode::Drive;
        motion_ = Text::None;
        if (moving_ && now - lastMove_ < kRepeatMs) return nullptr;
        moving_ = true;
        lastMove_ = now;
        std::snprintf(message_, sizeof(message_), "M %.2f %.2f", forward_ / 100.0, turn_ / 100.0);
        return message_;
    }
    if (moving_) {
        mode_ = Mode::Ready;
        return stop();
    }
    mode_ = motion_ != Text::None ? Mode::Motion : Mode::Ready;
    return nullptr;
}
}  // namespace stick
