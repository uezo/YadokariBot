#include "Screen.h"
#include "DisplayFonts.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace stick {
namespace {
M5Canvas buffer;
constexpr uint32_t ink = 0x081423, grid = 0x355875, paper = 0xF5FAFF;
constexpr uint32_t coral = 0xFF6040, mint = 0x40F8B0, sun = 0xFFCF5A;
constexpr uint32_t soft = 0xA6C9E8;

struct Label {
    Text text;
    uint32_t color;
};

Label linkLabel(LinkState state) {
    switch (state) {
        case LinkState::Unconfigured:  return {Text::NetUnset, soft};
        case LinkState::Connecting:    return {Text::Connecting, sun};
        case LinkState::Connected:     return {Text::NetOnline, mint};
        case LinkState::NoSsid:        return {Text::NetNoSsid, coral};
        case LinkState::Failed:        return {Text::NetFailed, coral};
        case LinkState::Disconnected:  return {Text::NetOffline, coral};
        case LinkState::WaitingForWifi:return {Text::NetWaitWifi, sun};
        default:                       return {Text::NetUnknown, 0x92A1B2u};
    }
}

// The Plus also has space for a shape next to each label.
void drawLink(lgfx::LGFXBase& lcd, int x, int y, const char* name, uint32_t color) {
    if (lcd.width() >= 120) {
        if (color == mint) lcd.fillCircle(x + 2, y + 3, 2, color);
        else if (color == sun) lcd.drawCircle(x + 2, y + 3, 2, color);
        else if (color == coral) {
            lcd.drawLine(x, y + 1, x + 4, y + 5, color);
            lcd.drawLine(x, y + 5, x + 4, y + 1, color);
        } else lcd.drawFastHLine(x, y + 3, 5, color);
        x += 7;
    }
    lcd.setTextColor(color);
    lcd.drawString(name, x, y);
}

// Draw the stick directions as pixels so they survive the font subsetting.
void drawMenuExit(lgfx::LGFXBase& lcd, const Dictionary& ui) {
    const bool large = lcd.width() >= 120;
    const int y = lcd.height() - (large ? 24 : 17);
    const int mid = y + (large ? 8 : 6);
    const int arrow = large ? 12 : 9, gap = large ? 15 : 7;
    const int back = lcd.textWidth(ui[Text::Back]);
    const int x = (lcd.width() - arrow - back - gap - lcd.textWidth(ui[Text::Home])) / 2;
    const int tip = large ? 4 : 3;
    lcd.drawFastHLine(x, mid, arrow - 2, paper);
    lcd.drawLine(x, mid, x + tip, mid - tip, paper);
    lcd.drawLine(x, mid, x + tip, mid + tip, paper);
    lcd.setTextColor(paper);
    lcd.drawString(ui[Text::Back], x + arrow, y);
    lcd.drawString(ui[Text::Home], x + arrow + back + gap, y);
}

void drawSelect(lgfx::LGFXBase& lcd, const Dictionary& ui, int y, Text action = Text::Confirm) {
    const bool large = lcd.width() >= 120;
    const int arrow = large ? 16 : 12, tip = large ? 3 : 2;
    const int x = (lcd.width() - arrow - lcd.textWidth(ui[action])) / 2;
    const int top = y + 2, bottom = y + (large ? 13 : 9);
    lcd.drawFastVLine(x + tip, top, bottom - top + 1, soft);
    for (int dir : {-1, 1}) {
        lcd.drawLine(x + tip, top, x + tip + dir * tip, top + tip, soft);
        lcd.drawLine(x + tip, bottom, x + tip + dir * tip, bottom - tip, soft);
    }
    lcd.setTextColor(soft);
    lcd.drawString(ui[action], x + arrow, y);
}

void drawIndex(lgfx::LGFXBase& lcd, const Menu& menu, int heading) {
    const bool large = lcd.width() >= 120;
    char index[12];
    std::snprintf(index, sizeof index, "%d/%d", menu.selection() + 1, menu.count());
    lcd.setTextColor(soft);
    lcd.setFont(&fonts::Font0);
    lcd.drawRightString(index, lcd.width() - (large ? 6 : 2), heading + (large ? 5 : 3));
    lcd.setFont(displayFont(menu.language(), large));
}

void drawNetwork(lgfx::LGFXBase& lcd, const Dictionary& ui, bool linked, Network network) {
    const int w = lcd.width();
    const bool large = w >= 120;
    const int margin = large ? 6 : 2;
    lcd.setTextColor(paper);
    lcd.drawString(ui[Text::Network], margin, large ? 28 : 17);
    auto card = [&](int y, const char* name, LinkState state) {
        const auto status = linkLabel(state);
        lcd.fillRoundRect(margin, y, w - margin * 2, large ? 60 : 40, large ? 6 : 3, 0x122C45u);
        lcd.setTextColor(paper);
        lcd.drawCenterString(name, w/2, y + (large ? 9 : 5));
        lcd.setTextColor(status.color);
        lcd.drawCenterString(ui[status.text], w/2, y + (large ? 34 : 22));
    };
    card(large ? 53 : 34, "Wi-Fi", network.wifi);
    card(large ? 121 : 78, "WebSocket", network.ws);
    const int bottom = large ? 189 : 123;
    lcd.drawFastHLine(margin, bottom, w - margin * 2, grid);
    lcd.setTextColor(linked ? mint : sun);
    lcd.drawCenterString(ui[linked ? Text::Linked : Text::Offline], w/2, bottom + (large ? 6 : 3));
    drawMenuExit(lcd, ui);
}

Label trimStatus(const Trim& trim, bool linked) {
    if (!linked) return {Text::Offline, sun};
    if (trim.state() == Trim::State::Loading || trim.state() == Trim::State::Waiting) {
        return {Text::VolChecking, sun};
    }
    switch (trim.status()) {
        case 'S': return {Text::TrimSaved, mint};
        case 'D': return {Text::TrimUnsaved, sun};
        case 'E': return {Text::SaveFailed, coral};
        case 'B': return {Text::TrimNeutral, sun};
        case 'I': return {Text::TrimUnsupported, coral};
        case 'U': return {Text::TrimDriver, coral};
        default:  return {Text::TrimMissing, coral};
    }
}

// Robot viewed from above, facing the top of the display.
void drawLegPosition(lgfx::LGFXBase& lcd, int cx, int cy, int leg, uint32_t color) {
    const bool large = lcd.width() >= 120;
    const int body = large ? 12 : 7, reach = large ? 23 : 14;
    const int tip = large ? 5 : 3;
    lcd.fillRoundRect(cx - body, cy - body, 2*body + 1, 2*body + 1, tip, grid);
    lcd.fillTriangle(cx, cy - tip, cx - tip, cy + tip/2, cx + tip, cy + tip/2, paper);
    for (int i = 0; i < 4; ++i) {
        const int side = i % 2 ? 1 : -1;
        const int x = cx + side * reach, y = cy + (i < 2 ? tip - body : body - tip);
        lcd.drawFastHLine(std::min(x, cx + side * body), y, reach - body + 1, grid);
        lcd.fillCircle(x, y, i == leg ? tip : tip - 1, i == leg ? color : soft);
    }
}

void drawLegAngle(lgfx::LGFXBase& lcd, const Menu& menu, bool linked, const Dictionary& ui) {
    const auto& trim = menu.trim();
    const int w = lcd.width(), cx = w/2;
    const bool large = w >= 120;
    const int margin = large ? 6 : 2, bottom = large ? 189 : 123;
    const bool known = linked && trim.known();
    const bool ready = known && trim.state() == Trim::State::Ready;
    const bool editing = ready && trim.changed();
    const auto color = !ready ? soft : editing ? sun : mint;

    lcd.setTextColor(paper);
    lcd.drawString(ui[menu.title()], margin, large ? 28 : 17);
    lcd.fillRoundRect(margin, large ? 53 : 34, w - margin*2, large ? 128 : 84,
                      large ? 6 : 3, 0x122C45u);
    drawLegPosition(lcd, cx, large ? 75 : 47, trim.leg(), color);
    char label[12] = "--";
    if (known) std::snprintf(label, sizeof label, "%+d°", trim.draft());
    lcd.setTextColor(color);
    lcd.setTextSize(2);
    lcd.drawCenterString(label, cx, large ? 97 : 60);
    lcd.setTextSize(1);

    // One step per degree, with zero at the center and the original angle in white.
    const int scale = large ? 3 : 2, span = 15 * scale;
    const int y = large ? 141 : 91, height = large ? 9 : 6;
    lcd.fillRoundRect(cx - span, y, 2*span + 1, height, 3, grid);
    if (known) {
        const int offset = trim.draft() * scale;
        lcd.fillRect(cx + std::min(0, offset), y, std::abs(offset) + 1, height, color);
        lcd.drawFastVLine(cx, y - 2, height + 4, soft);
        lcd.drawFastVLine(cx + offset, y - 2, height + 4, color);
        if (editing) lcd.drawFastVLine(cx + trim.actual() * scale, y - 3, height + 6, paper);
    }

    const int hintY = large ? 160 : 104;
    auto status = trimStatus(trim, linked);
    if (ready) {
        drawSelect(lcd, ui, hintY, Text::TrimStep);
        if (editing) status = {Text::TrimApply, sun};
        else if (trim.applied()) status = {Text::Applied, mint};
    } else if (linked && trim.state() == Trim::State::Missing) {
        lcd.setTextColor(status.color);
        lcd.drawCenterString(ui[status.text], cx, hintY);
        status = {Text::TrimRetry, soft};
    }
    lcd.drawFastHLine(margin, bottom, w - 2 * margin, grid);
    lcd.setTextColor(status.color);
    lcd.drawCenterString(ui[status.text], cx, bottom + (large ? 6 : 3));
    drawMenuExit(lcd, ui);
}

void speaker(lgfx::LGFXBase& lcd, int x, int y, int s, int percent, uint32_t color) {
    lcd.fillRect(x - 9*s, y - 2*s, 6*s, 4*s + 1, color);
    lcd.fillTriangle(x - 7*s, y, x - s, y - 6*s, x - s, y + 6*s, color);
    if (percent == 0) {
        lcd.drawLine(x + 3*s, y - 3*s, x + 9*s, y + 3*s, color);
        lcd.drawLine(x + 3*s, y + 3*s, x + 9*s, y - 3*s, color);
    } else {
        for (int i = 0; i < 3; ++i) {
            const int radius = (4 + 3*i)*s;
            const auto wave = percent > i * 33 ? color : grid;
            lcd.fillArc(x - s, y, radius, radius - s, 320, 40, wave);
        }
    }
}

void drawVolume(lgfx::LGFXBase& lcd, const Dictionary& ui, bool linked, const Volume& volume) {
    using State = Volume::State;
    const int w = lcd.width(), cx = w/2;
    const bool large = w >= 120;
    const int margin = large ? 6 : 2, bottom = large ? 189 : 123;
    const int value = linked ? volume.value() : -1;
    const bool editing = value >= 0 && volume.changed();
    const auto color = value < 0 ? soft : editing ? sun : mint;
    lcd.setTextColor(paper);
    lcd.drawString(ui[Text::Volume], margin, large ? 28 : 17);
    lcd.fillRoundRect(margin, large ? 53 : 34, w - margin*2, large ? 128 : 84,
                      large ? 6 : 3, 0x122C45u);
    speaker(lcd, cx, large ? 79 : 49, large ? 2 : 1, value, color);
    char label[16] = "--";
    if (value >= 0) std::snprintf(label, sizeof label, "%d%%", value);
    lcd.setTextColor(color);
    lcd.setTextSize(2);
    lcd.drawCenterString(label, cx, large ? 100 : 62);
    lcd.setTextSize(1);
    const int width = large ? 100 : 60, left = cx - width/2;
    const int y = large ? 144 : 94, height = large ? 9 : 6;
    lcd.fillRoundRect(left, y, width, height, 3, grid);
    if (value > 0) lcd.fillRect(left, y, (value*width + 50)/100, height, color);
    if (editing) {
        const int mark = left + (volume.actual() * width + 50)/100;
        lcd.drawFastVLine(mark, y - 3, height + 6, paper);
    }

    Text status = Text::VolAdjust;
    uint32_t hint = soft;
    if (!linked) { status = Text::Offline; hint = sun; }
    else switch (volume.state()) {
        case State::Loading:
        case State::Checking: status = Text::VolChecking; hint = sun; break;
        case State::Missing:  status = Text::VolMissing; hint = sun; break;
        case State::Failed:   status = Text::Failed; hint = coral; break;
        case State::Mismatch: status = Text::VolMismatch; hint = coral; break;
        case State::Applied:  status = Text::Applied; hint = mint; break;
        case State::Ready:
            if (editing) {
                std::snprintf(label, sizeof label, "%d%% -> %d%%", volume.actual(), value);
                hint = sun;
            } else if (value == 0) status = Text::VolMuted;
            break;
    }
    lcd.drawFastHLine(margin, bottom, w - margin*2, grid);
    lcd.setTextColor(hint);
    const bool preview = editing && volume.state() == State::Ready;
    lcd.drawCenterString(preview ? label : ui[status], cx, bottom + (large ? 6 : 3));
    if (preview) {
        lcd.setTextColor(paper);
        lcd.drawCenterString(ui[Text::Confirm], cx, large ? 160 : 104);
    }
    drawMenuExit(lcd, ui);
}

void crab(lgfx::LGFXBase& lcd, int cx, int cy, int scale) {
    // A tiny hermit crab with a striped shell. Its position follows the stick.
    static const char* art[] = {
        "     oooo    ",
        "    oyyooo   ",
        "   oyyoyyoo  ",
        "   oyyooyoo  ",
        "  wwoyyooww  ",
        "  wkoooookw  ",
        "r rrrooorrr r",
        "rr rrrrrrr rr",
        " rrrrkkkrrrr ",
        "  rrrrrrrrr  ",
        " rr  r r  rr ",
        "r   r   r   r"
    };
    for (int row = 0; row < 12; ++row) {
        for (int col = 0; col < 13; ++col) {
            const char p = art[row][col];
            if (p == ' ') continue;
            const auto color = p == 'k' ? ink : p == 'w' ? paper : p == 'o' ? 0xC05D24u :
                               p == 'y' ? sun : coral;
            lcd.fillRect(cx + (col - 6) * scale, cy + (row - 6) * scale, scale, scale, color);
        }
    }
}

void microphone(lgfx::LGFXBase& lcd, int x, int y, int scale) {
    lcd.fillRoundRect(x - 2*scale, y - 7*scale, 4*scale + 1, 9*scale, 2*scale, mint);
    lcd.fillArc(x, y - scale, 5*scale, 4*scale, 0, 180, mint);
    lcd.fillRect(x - scale/2, y + 4*scale, scale, 2*scale, mint);
    lcd.fillRect(x - 3*scale, y + 6*scale, 6*scale + 1, scale, mint);
}

Text message(Mode mode) {
    switch (mode) {
        case Mode::NoPad:   return Text::NoPad;
        case Mode::Center:  return Text::Center;
        case Mode::Up:      return Text::Up;
        case Mode::Release: return Text::Release;
        case Mode::Right:   return Text::Right;
        case Mode::Search:  return Text::Search;
        case Mode::Ready:   return Text::Ready;
        case Mode::PttRetry: return Text::PttRetry;
        case Mode::Stop:    return Text::Stop;
        case Mode::Retry:   return Text::Retry;
        default:            return Text::None;
    }
}

void drawTarget(lgfx::LGFXBase& lcd, const Target& target, const Dictionary& ui, Language language,
                int y, bool selected) {
    const int w = lcd.width();
    const bool large = w >= 120;
    const bool missing = !target.visible && !target.connected;
    const auto bg = selected ? mint : 0x122C45u;
    const auto fg = selected ? ink : (missing ? soft : paper);
    const int margin = large ? 6 : 2;
    lcd.fillRoundRect(margin, y, w - margin*2, large ? 32 : 27, large ? 5 : 3, bg);
    lcd.setFont(displayFont(language, false));
    lcd.setTextColor(fg);
    // Keep all 48 bits visible even on the 80-pixel display.
    char address[sizeof target.address]{};
    size_t n = 0;
    for (char c : target.address) {
        if (!c || n == sizeof address - 1) break;
        if (large || c != ':') address[n++] = c;
    }
    lcd.drawCenterString(address, w/2, y + (large ? 3 : 1));

    // The dot (current link) and bookmark (saved address) are independent.
    const int x = large ? 19 : 8;
    const int mid = y + (large ? 22 : 19);
    if (target.connected) lcd.fillCircle(x, mid, 3, selected ? ink : mint);
    if (target.saved) {
        const int mark = x + (large ? 13 : 10);
        lcd.fillRect(mark - 3, mid - 4, 7, 9, selected ? ink : sun);
        lcd.fillTriangle(mark - 2, mid + 4, mark, mid + 2, mark + 2, mid + 4, bg);
    }
    char signal[16] = "-- dBm";
    if (target.rssi) std::snprintf(signal, sizeof signal, "%d dBm", target.rssi);
    lcd.setTextColor(selected ? ink : (missing ? sun : soft));
    lcd.drawRightString(missing ? ui[Text::Unavailable] : signal,
                        w - (large ? 16 : 4), mid - 6);
    if (large) lcd.setFont(displayFont(language, true));
}

void drawMenu(lgfx::LGFXBase& lcd, const Menu& menu, bool linked, const Dictionary& ui, int led) {
    const int w = lcd.width();
    const bool large = w >= 120;
    const bool root = menu.page() == Menu::Page::Categories;
    const bool lights = menu.page() == Menu::Page::Led;
    const bool language = menu.page() == Menu::Page::Language;
    const bool robots = menu.page() == Menu::Page::Robots;
    const bool legList = menu.page() == Menu::Page::Trim;
    const int cursor = menu.selection(), count = menu.count();
    const int margin = large ? 6 : 2;
    const int heading = large ? (root ? 26 : 28) : 17;
    // Keep eight category rows legible and scroll the rest.
    const int top = root ? (large ? 45 : 17) : (large ? 53 : 36);
    const int bottom = large ? 189 : 123;
    const int slots = robots ? (large ? 4 : 3) : (root ? 8 : 5);
    const int reserved = legList ? (large ? 23 : 17) : 0;
    const int step = (bottom - top - reserved) / slots;
    // Keep all four angles visible while choosing a leg.
    const int first = std::clamp(cursor - (legList ? 3 : slots / 2), 0, std::max(0, count - slots));
    lcd.setTextColor(paper);
    if (!root || large) lcd.drawString(ui[menu.title()], margin, heading);
    if (count && (large || (!root && menu.page() != Menu::Page::Motion))) {
        drawIndex(lcd, menu, heading);
    }
    if (root && count > slots) {
        const int height = step * slots;
        const int x = w - margin / 2;
        lcd.drawFastVLine(x, top, height, grid);
        lcd.drawFastVLine(x, top + first * height / count, height * slots / count, soft);
    }
    if (robots && !count) {
        const int mid = (top + bottom) / 2;
        lcd.drawCircle(w/2, mid - 12, 13, grid);
        lcd.drawCircle(w/2, mid - 12, 8, soft);
        lcd.fillCircle(w/2, mid - 12, 3, mint);
        lcd.setTextColor(paper);
        lcd.drawCenterString(ui[Text::NoRobots], w/2, mid + 10);
    }
    for (int line = 0; line < slots && first + line < count; ++line) {
        const int i = first + line;
        const int y = top + step * line;
        const bool selected = i == cursor;
        if (robots) {
            drawTarget(lcd, menu.targets().rows[i], ui, menu.language(), y, selected);
            continue;
        }
        const auto& item = menu.row(i);
        const int rowHeight = step - (root && !large ? 1 : 2);
        const int mid = y + rowHeight / 2;
        const bool enabled = !legList || (linked && menu.trim().enabled(i));
        const auto fg = !enabled ? soft : selected ? ink : paper;
        if (selected || root) {
            lcd.fillRoundRect(margin, y, w - margin*2, rowHeight, large ? 5 : 3,
                              selected ? (enabled ? mint : grid) : 0x122C45u);
        }
        const int x = legList ? (large ? 11 : 4) : (large ? 14 : 5);
        if (item.color) {
            const int size = large ? 11 : 7;
            lcd.fillRoundRect(x, mid - size/2, size, size, 2, item.color);
            lcd.drawRoundRect(x, mid - size/2, size, size, 2, selected ? grid : soft);
        }
        lcd.setTextColor(fg);
        if (language) lcd.setFont(displayFont(static_cast<Language>(i), large));
        lcd.drawString(ui[item.label], x + (item.color ? (large ? 18 : 11) : 0), mid - (large ? 8 : 6));
        if (legList && i < 4) {
            char value[12] = "--";
            if (linked && menu.trim().known()) {
                std::snprintf(value, sizeof value, "%+d°", menu.trim().value(i));
            }
            lcd.setTextColor(selected ? fg : soft);
            lcd.drawRightString(value, w - x, mid - (large ? 8 : 6));
        }
        const int right = w - (large ? 16 : 7);
        if (root) {
            lcd.drawLine(right - 3, mid - 4, right, mid, fg);
            lcd.drawLine(right, mid, right - 3, mid + 4, fg);
        } else if ((lights && linked && i == led) ||
                   (language && i == static_cast<int>(menu.language()))) {
            lcd.fillCircle(right, mid, large ? 4 : 3, selected ? ink : mint);
        }
    }
    if (language) lcd.setFont(displayFont(menu.language(), large));
    lcd.drawFastHLine(margin, bottom, w - margin * 2, grid);
    Text hint = Text::Confirm;
    uint32_t hintColor = soft;
    if (legList) {
        const auto& trim = menu.trim();
        const auto status = trimStatus(trim, linked);
        lcd.setTextColor(status.color);
        lcd.drawCenterString(ui[status.text], w/2, bottom - (large ? 22 : 15));
        if (!linked) hint = Text::OpenRobots;
        else if (trim.state() == Trim::State::Missing) hint = Text::TrimRetry;
        else if (trim.state() != Trim::State::Ready) hint = Text::None;
        else if (!trim.enabled(cursor)) hint = Text::TrimDisabled;
    } else if (robots) {
        hint = menu.targets().status;
        if (hint == Text::None) {
            hint = Text::Scanning;
            if (count) {
                const auto& target = menu.targets().rows[cursor];
                if (target.connected) {
                    hint = target.saved ? Text::Linked : Text::SaveRobot;
                    hintColor = mint;
                } else if (target.visible) {
                    hint = Text::LinkAndSave;
                }
            }
        } else if (hint == Text::Saved) hintColor = mint;
        else if (hint == Text::Connecting || hint == Text::Unavailable) hintColor = sun;
        else hintColor = coral;
    } else if (language) {
        if (menu.notice() == Menu::Notice::Saved) {
            hint = Text::Saved;
            hintColor = mint;
        } else if (menu.notice() == Menu::Notice::SaveFailed) {
            hint = Text::SaveFailed;
            hintColor = coral;
        }
    } else if (!linked && !(root && (menu.row(cursor).label == Text::Language ||
                                     menu.row(cursor).label == Text::Calibrating ||
                                     menu.row(cursor).label == Text::Robots))) {
        hint = root ? Text::OpenRobots : Text::Offline;
        hintColor = sun;
    } else if (menu.notice() == Menu::Notice::Failed) {
        hint = Text::Failed;
        hintColor = coral;
    } else if (lights && led == -2) {
        hint = Text::LedError;
        hintColor = coral;
    } else if (menu.notice() == Menu::Notice::Sent) {
        hint = lights && led == cursor ? Text::Applied : Text::Sent;
        hintColor = mint;
    }
    const int hintY = bottom + (large ? 6 : 3);
    if (hint == Text::Confirm || hint == Text::TrimDisabled) drawSelect(lcd, ui, hintY, hint);
    else if (hint != Text::None) {
        lcd.setTextColor(hintColor);
        lcd.drawCenterString(ui[hint], w/2, hintY);
    }
    drawMenuExit(lcd, ui);
}
}  // namespace

void beginScreen() {
    M5.Display.setRotation(0);  // Joystick above the display, USB at the bottom.
    M5.Display.setBrightness(128);
    buffer.setColorDepth(8);
    buffer.setPsram(false);
    buffer.createSprite(M5.Display.width(), M5.Display.height());
}

void drawScreen(const Controller& control, Model model, bool linked, uint32_t now,
                const Dictionary& ui, int led, MicState mic, Network network) {
    static int battery = -1;
    static uint32_t lastRead = 0;
    if (!lastRead || now - lastRead >= 10000) {
        battery = M5.Power.getBatteryLevel();
        lastRead = now;
    }
    lgfx::LGFXBase& lcd = buffer.getBuffer() ? static_cast<lgfx::LGFXBase&>(buffer) :
                                             static_cast<lgfx::LGFXBase&>(M5.Display);
    const int w = lcd.width(), h = lcd.height(), cx = w / 2;
    const bool large = w >= 120;
    const int cy = large ? 98 : 65, radius = large ? 45 : 27;
    const auto mode = control.mode();
    if (!linked) network = {};
    const bool warning = mode == Mode::NoPad || mode == Mode::Retry || mode == Mode::Stop ||
                         mode == Mode::PttRetry;
    // The press alone cannot confirm that the robot has enabled its microphone.
    const bool live = mode == Mode::Talk && linked && mic == MicState::On;
    const int f = control.forward(), t = control.turn();
    lcd.fillScreen(ink);
    lcd.setFont(&fonts::Font0);
    lcd.setTextColor(paper);
    lcd.setTextSize(1);
    const int pad = large ? 7 : 4;
    drawLink(lcd, large ? 3 : 1, pad, "BLE", linked ? mint : sun);
    drawLink(lcd, large ? 32 : 22, pad, "WiFi", linkLabel(network.wifi).color);
    drawLink(lcd, large ? 67 : 48, pad, "WS", linkLabel(network.ws).color);
    const int bx = large ? w - 45 : w - 18;
    lcd.setTextColor(soft);
    lcd.drawRoundRect(bx, pad, 14, 8, 2, soft);
    lcd.fillRect(bx + 14, pad + 2, 2, 4, soft);
    if (battery >= 0) lcd.fillRect(bx + 2, pad + 2, (battery + 5) / 10, 4, battery <= 15 ? coral : mint);
    if (large && battery >= 0) {
        char level[8];
        std::snprintf(level, sizeof level, "%d%%", battery);
        lcd.drawRightString(level, w - 3, pad);
    }

    lcd.setFont(displayFont(control.menu().language(), large));
    if (mode == Mode::Menu) {
        if (control.menu().page() == Menu::Page::Network) drawNetwork(lcd, ui, linked, network);
        else if (control.menu().page() == Menu::Page::Volume) drawVolume(lcd, ui, linked, control.menu().volume());
        else if (control.menu().page() == Menu::Page::LegAngle) drawLegAngle(lcd, control.menu(), linked, ui);
        else drawMenu(lcd, control.menu(), linked, ui, led);
        if (buffer.getBuffer()) buffer.pushSprite(&M5.Display, 0, 0);
        return;
    }
    const Text status = !linked ? Text::Scanning :
                        mic == MicState::On ? Text::MicOn :
                        mic == MicState::Muted ? Text::MicMuted :
                        mic == MicState::Pending ? Text::Linked : Text::MicUnavailable;
    lcd.setTextColor(!linked || mic == MicState::Unavailable ? sun :
                     mic == MicState::Muted ? soft : mint);
    lcd.drawCenterString(ui[status], cx, large ? 26 : 17);
    lcd.fillCircle(cx, cy, radius, 0x122C45u);
    lcd.drawCircle(cx, cy, radius, grid);
    lcd.drawFastHLine(cx - radius + 3, cy, radius * 2 - 5, grid);
    lcd.drawFastVLine(cx, cy - radius + 3, radius * 2 - 5, grid);
    lcd.fillTriangle(cx-3, cy-radius+4, cx+3, cy-radius+4, cx, cy-radius-1, soft);
    if (mode == Mode::Up || mode == Mode::Right) {
        if (mode == Mode::Up) {
            lcd.fillTriangle(cx-10, cy-2, cx+10, cy-2, cx, cy-14, sun);
            lcd.fillRect(cx-4, cy-2, 9, 16, sun);
        } else {
            lcd.fillTriangle(cx+2, cy-10, cx+2, cy+10, cx+14, cy, sun);
            lcd.fillRect(cx-13, cy-4, 16, 9, sun);
        }
    } else if (live) {
        microphone(lcd, cx, cy, large ? 3 : 2);
    } else if (warning) {
        lcd.fillRoundRect(cx-9, cy-9, 19, 19, 3, coral);
    } else {
        const int reach = radius - (large ? 16 : 9);
        crab(lcd, cx + t * reach / 100, cy - f * reach / 100, large ? 2 : 1);
    }
    lcd.setTextColor(warning ? coral : live ? mint : paper);
    const int labelY = large ? 151 : 98;
    if (mode == Mode::Drive || (mode == Mode::Search && (f || t))) {
        const Text direction = std::abs(f) >= std::abs(t) ? (f > 0 ? Text::Forward : Text::Reverse)
                                                         : (t > 0 ? Text::TurnRight : Text::TurnLeft);
        char label[32];
        std::snprintf(label, sizeof label, "%s %d%%", ui[direction], std::max(std::abs(f), std::abs(t)));
        lcd.drawCenterString(label, cx, labelY);
    } else if (mode == Mode::Talk) {
        const Text prompt = live ? Text::SpeakNow :
                            linked && mic == MicState::Pending ? Text::WaitForMic : Text::Release;
        lcd.drawCenterString(ui[prompt], cx, labelY);
    } else {
        lcd.drawCenterString(ui[mode == Mode::Motion ? control.motionLabel() : message(mode)], cx, labelY);
    }
    const int split = large ? 180 : 117;
    lcd.drawFastHLine(pad, split, w - 2 * pad, grid);
    const char* first = ui[Text::OpenMenu];
    const char* second = ui[linked && mic == MicState::Muted ? Text::HoldToTalk : Text::StopAction];
    if (model == Model::None) {
        first = ui[Text::CheckHat];
        second = ui[Text::Retrying];
    } else if (mode == Mode::PttRetry || control.micFailed()) {
        first = ui[Text::Failed];
        second = ui[Text::None];
    } else if (live) {
        first = ui[Text::ReleaseToSend1];
        second = ui[Text::ReleaseToSend2];
    } else if (mode == Mode::Talk) {
        first = second = ui[Text::None];
    } else if (mode == Mode::Drive) {
        first = ui[Text::DriveStop1];
        second = ui[Text::DriveStop2];
    } else if (mode == Mode::Motion) {
        second = ui[Text::StopAction];
    } else if (mode == Mode::Up || mode == Mode::Right) {
        first = ui[Text::Calibrating];
        second = ui[Text::Cancel];
    } else if (mode == Mode::Search) {
        first = ui[Text::OpenMenu];
        second = ui[Text::OpenRobots];
    }
    lcd.setTextColor(soft);
    lcd.drawCenterString(first, cx, h - (large ? 50 : 37));
    lcd.drawCenterString(second, cx, h - (large ? 26 : 19));
    if (buffer.getBuffer()) buffer.pushSprite(&M5.Display, 0, 0);
}
}  // namespace stick
