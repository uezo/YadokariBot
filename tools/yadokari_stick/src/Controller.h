#pragma once

#include "Joystick.h"
#include "Menu.h"
#include "Microphone.h"
#include <cstdint>
#include <optional>
#include <string_view>

namespace stick {

// Physical axes to screen coordinates. Positive is right/up.
enum AxisFlags : uint8_t { FlipX = 1, FlipY = 2, Swap = 4 };
constexpr uint8_t defaultAxes(Model model) {
    return model == Model::Hat ? FlipX | FlipY : 0;
}
enum class Mode { NoPad, Center, Up, Release, Right, Search, Ready, Drive, Stop,
                  Motion, Menu, Retry, Talk, PttRetry };
struct Buttons {
    // Debounced levels. Edges are tracked across screens and BLE reconnects.
    bool aPressed = false;
    bool bPressed = false;
};

class Controller {
public:
    // Pass in one fresh reading every ~10 ms. Send any returned command immediately.
    const char* tick(uint32_t now, bool linked, Sample pad, Buttons buttons,
                     MicState mic = MicState::Unavailable);
    void sendFailed(uint32_t now, std::string_view command);
    void reportTrim(const TrimReport& report);
    Mode mode() const { return mode_; }
    int turn() const { return turn_; }        // -100..100
    int forward() const { return forward_; }
    void setAxes(uint8_t flags) { axes_ = flags & 7; }
    uint8_t axes() const { return axes_; }
    Menu& menu() { return menu_; }
    const Menu& menu() const { return menu_; }
    Targets& targets() { return menu_.targets(); }
    Text motionLabel() const { return motion_; }
    bool micFailed() const { return micFailed_; }

private:
    enum class Setup { Off, Up, Release, Right };
    bool learnCenter(Sample pad);
    void adjust(int x, int y);
    void mapMotion(int x, int y);
    void disarm(bool clearMotion = true);
    const char* stop();
    const char* confirm(uint32_t now, bool linked);

    Mode mode_ = Mode::NoPad;
    Model model_ = Model::None;
    Setup setup_ = Setup::Off;
    uint8_t axes_ = 0, candidate_ = 0;
    int centerX_ = 0, centerY_ = 0, samples_ = 0;
    int sumX_ = 0, sumY_ = 0;
    int stable_ = 0, resting_ = 0;
    int turn_ = 0, forward_ = 0;
    bool armed_ = false, moving_ = false, pressed_ = false;
    std::optional<uint32_t> retryStop_, retryPttEnd_;
    uint32_t lastMove_ = 0, actionStart_ = 0;
    Menu menu_;
    Buttons previous_{};
    uint32_t clickStart_ = 0;
    bool clickValid_ = false, clickLinked_ = false;
    bool waitMenuCenter_ = false, bPending_ = false;
    bool micFailed_ = false;
    uint32_t micFailedAt_ = 0;
    Text motion_ = Text::None;
    char message_[21]{};
};

}  // namespace stick
