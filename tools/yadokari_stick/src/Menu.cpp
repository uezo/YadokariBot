#include "Menu.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <string_view>
#include <utility>

namespace stick {
namespace {
// YadokariBot has no catalog API. Keep these alongside the host receiver tests.
constexpr Item categories[] = {
    {Text::Motions, nullptr}, {Text::Faces, nullptr}, {Text::Led, nullptr},
    {Text::Volume, nullptr}, {Text::Network, nullptr}, {Text::LegTrim, nullptr},
    {Text::Language, nullptr}, {Text::Calibrating, nullptr}, {Text::Robots, nullptr}
};
constexpr Item motions[] = {
    {Text::Dance, "D"}, {Text::Wiggle, "W"}, {Text::Crouch, "C"}, {Text::Neutral, "N"},
    {Text::Prone, "POSE prone"}, {Text::Wave, "POSE wave_hand"},
    {Text::TiltLeft, "POSE tilt_left"}, {Text::TiltRight, "POSE tilt_right"},
    {Text::TiltForward, "POSE tilt_forward"}, {Text::TiltBackward, "POSE tilt_backward"}
};
constexpr Item faces[] = {
    {Text::Happy, "FACE happy"}, {Text::Surprised, "FACE surprised"},
    {Text::Struggling, "FACE struggling"}, {Text::Sleepy, "FACE sleepy"},
    {Text::Angry, "FACE angry"}, {Text::Walking, "FACE walking"},
    {Text::Normal, "FACE neutral"}
};
constexpr Item lights[] = {
    {Text::Gaming, "PIX GAMING"}, {Text::Comet, "PIX COMET"},
    {Text::Breathe, "PIX BREATHE"}, {Text::Candle, "PIX CANDLE"}, {Text::AllOff, "PIX OFF"},
    {Text::White, "PIX 111111111111111", 0xFFFFFF}, {Text::Red, "PIX 222222222222222", 0xFF4040},
    {Text::Orange, "PIX 333333333333333", 0xFF9020}, {Text::Yellow, "PIX 444444444444444", 0xFFDF30},
    {Text::Green, "PIX 555555555555555", 0x30EF52}, {Text::Cyan, "PIX 666666666666666", 0x40DFFF},
    {Text::Blue, "PIX 777777777777777", 0x406AFF}, {Text::Purple, "PIX 888888888888888", 0xBD50FF},
    {Text::Pink, "PIX 999999999999999", 0xFF70A0}
};
// The trim editor generates commands from the robot's last report.
constexpr Item adjustments[] = {
    {Text::FrontLeft, nullptr}, {Text::FrontRight, nullptr},
    {Text::RearLeft, nullptr}, {Text::RearRight, nullptr},
    {Text::TrimSave, nullptr}, {Text::TrimUndo, nullptr},
    {Text::Neutral, nullptr}, {Text::TrimGet, nullptr}
};
static_assert(std::size(adjustments) == Trim::Count);
constexpr Item languages[] = {
    {Text::English, nullptr}, {Text::Japanese, nullptr},
    {Text::Chinese, nullptr}, {Text::Korean, nullptr}
};
static_assert(std::size(languages) == static_cast<size_t>(Language::Count));
struct List { Text name; const Item* rows; int count; };
constexpr List pages[] = {
    {Text::None, nullptr, 0},
    {Text::Menu, categories, std::size(categories)},
    {categories[0].label, motions, std::size(motions)},
    {categories[1].label, faces, std::size(faces)},
    {categories[2].label, lights, std::size(lights)},
    {categories[3].label, nullptr, 0},  // volume editor
    {categories[4].label, nullptr, 0},  // read-only network status
    {categories[5].label, adjustments, std::size(adjustments)},
    {categories[6].label, languages, std::size(languages)},
    {categories[7].label, nullptr, 0},  // controller starts direction calibration
    {categories[8].label, nullptr, 0},  // populated by discovery in targets_
    {Text::None, nullptr, 0}            // selected leg's angle editor
};
static_assert(std::size(pages) == static_cast<int>(Menu::Page::LegAngle) + 1);
}

std::optional<int> ledIndex(const char* data, size_t size) {
    if (!data || !size) return std::nullopt;
    const std::string_view value(data, size);
    if (value.substr(0, 4) != "PIX ") return std::nullopt;
    if (value == "PIX ERROR") return -2;
    for (size_t i = 0; i < std::size(lights); ++i) {
        if (value == lights[i].command) return static_cast<int>(i);
    }
    return -1;
}

int Menu::count() const {
    if (page_ == Page::Robots) return std::clamp(targets_.count, 0, Targets::Capacity);
    return pages[static_cast<int>(page_)].count;
}
Text Menu::title() const {
    if (page_ == Page::LegAngle) return adjustments[trim_.leg()].label;
    return pages[static_cast<int>(page_)].name;
}
const Item& Menu::row(int i) const {
    static constexpr Item empty{Text::None, nullptr};
    const auto& list = pages[static_cast<int>(page_)];
    return i >= 0 && i < list.count ? list.rows[i] : empty;
}

void Menu::setLanguage(Language language) {
    language_ = language < Language::Count ? language : Language::English;
}
std::optional<Language> Menu::takeLanguageRequest() {
    return std::exchange(languageRequest_, std::nullopt);
}

void Menu::resetTrim() {
    trim_ = {};
    cursor_[static_cast<int>(Page::Trim)] = 0;
    if (page_ == Page::LegAngle) page_ = Page::Trim;
}

void Menu::change(Page next, int vertical) {
    if (page_ == Page::Volume) volume_ = {};
    if (viewingTrim() && next != Page::LegAngle && next != Page::Trim) resetTrim();
    page_ = next;
    if (page_ == Page::Language) {
        cursor_[static_cast<int>(page_)] = static_cast<int>(language_);
    } else if (page_ == Page::Robots) {
        targets_ = {};
        cursor_[static_cast<int>(page_)] = 0;
    }
    held_ = 0;
    waitCenter_ = std::abs(vertical) > 16;
    notice_ = Notice::None;
}
void Menu::enter(int vertical) { change(Page::Categories, vertical); }
void Menu::close() { change(Page::Closed, 0); }
void Menu::back(int vertical) {
    if (page_ == Page::LegAngle) {
        trim_.discard();
        change(Page::Trim, vertical);
        return;
    }
    change(page_ == Page::Categories ? Page::Closed : Page::Categories, vertical);
}
void Menu::navigate(uint32_t now, int vertical) {
    if (now - noticeSince_ >= 1250) notice_ = Notice::None;
    if (std::abs(vertical) <= 16) {
        waitCenter_ = false;
        held_ = 0;
        return;
    }
    const int n = count();
    if (waitCenter_ || std::abs(vertical) < 35) return;
    if (viewingTrim() && trim_.state() != Trim::State::Ready) {
        waitCenter_ = true;
        return;
    }
    if (page_ == Page::Volume) {
        if (!volume_.editable()) {
            waitCenter_ = true;
            return;
        }
    } else if (!n && page_ != Page::LegAngle) return;
    if (page_ == Page::Robots && targets_.status == Text::Connecting) return;
    const int direction = vertical > 0 ? -1 : 1;
    const bool repeat = direction == held_;
    if (repeat && static_cast<int32_t>(now - repeatAt_) < 0) return;
    held_ = direction;
    repeatAt_ = now + (repeat ? 180 : 440);
    notice_ = Notice::None;
    if (page_ == Page::Volume) {
        volume_.adjust(-direction);
        return;
    }
    if (page_ == Page::LegAngle) {
        trim_.adjust(-direction);
        return;
    }
    if (page_ == Page::Robots && n > 1) targets_.status = Text::None;
    cursor_[static_cast<int>(page_)] = (selection() + direction + n) % n;
}
const char* Menu::confirm(uint32_t now, int vertical, bool linked) {
    if (page_ == Page::Categories) {
        change(static_cast<Page>(static_cast<int>(Page::Motion) + selection()), vertical);
        return nullptr;
    }
    if (page_ == Page::Network) return nullptr;
    waitCenter_ = std::abs(vertical) > 16;
    if (page_ == Page::Volume) return linked ? volume_.confirm(now) : nullptr;
    if (viewingTrim()) {
        if (!linked) return nullptr;
        if (page_ == Page::LegAngle) return trim_.confirm(now, trim_.leg());
        if (selection() < Trim::Save && trim_.enabled(selection())) {
            trim_.edit(selection());
            change(Page::LegAngle, vertical);
            return nullptr;
        }
        return trim_.confirm(now, selection());
    }
    if (page_ == Page::Robots) {
        // The link layer owns connection changes. Never send a control frame here.
        if (selection() < count()) targets_.requested = selection();
        return nullptr;
    }
    noticeSince_ = now;
    if (page_ == Page::Language) {
        // The local preference is available even before the robot connects.
        languageRequest_ = static_cast<Language>(selection());
        return nullptr;
    }
    notice_ = linked ? Notice::Sent : Notice::Offline;
    return linked ? row(selection()).command : nullptr;
}
}  // namespace stick
