#pragma once

#include <cstddef>
#include <cstdint>

namespace stick {

// Stored in Stick preferences. Keep the numeric values stable.
enum class Language : uint8_t { English = 0, Japanese = 1, Chinese = 2, Korean = 3, Count };

// Only display text uses these keys. Robot commands are language-independent.
enum class Text : uint8_t {
    None,
    NoPad, Center, Up, Release, Right, Search, Ready, Stop, Retry, Linked,
    Scanning, MicOn, MicMuted, MicUnavailable,
    HoldToTalk, SpeakNow, WaitForMic, ReleaseToSend1, ReleaseToSend2, PttRetry,
    Forward, Reverse, TurnRight, TurnLeft, OpenMenu, CheckHat,
    Retrying, DriveStop1, DriveStop2, StopAction, Cancel,
    Menu, Motions, Faces, Led, Language, Calibrating, Robots, English, Japanese, Chinese, Korean,
    Confirm, Back, Home, Offline, Failed,
    LedError, Applied, Sent,
    Volume, VolAdjust, VolChecking, VolMissing, VolMuted, VolMismatch,
    LegTrim, FrontLeft, FrontRight, RearLeft, RearRight,
    TrimSave, TrimUndo, TrimGet, TrimSaved, TrimUnsaved, TrimNeutral,
    TrimDriver, TrimUnsupported, TrimMissing, TrimDisabled, TrimRetry,
    TrimStep, TrimApply,
    Network, NetUnknown, NetUnset, NetOnline, NetNoSsid, NetFailed, NetOffline,
    NetWaitWifi,
    OpenRobots, NoRobots, Connecting, Saved, ConnectFailed, SaveFailed,
    Unavailable, BleError, SaveRobot, LinkAndSave,
    Dance, Wiggle, Crouch, Neutral, Prone, Wave, TiltLeft, TiltRight, TiltForward,
    TiltBackward,
    Happy, Surprised, Struggling, Sleepy, Angry, Walking, Normal,
    Gaming, Comet, Breathe, Candle, AllOff, White, Red, Orange, Yellow, Green,
    Cyan, Blue, Purple, Pink,
    Count
};

struct Dictionary {
    const char* code;
    const char* strings[static_cast<size_t>(Text::Count)]{""};

    constexpr const char* operator[](Text key) const {
        return strings[static_cast<size_t>(key)];
    }
    constexpr const char*& operator[](Text key) {
        return strings[static_cast<size_t>(key)];
    }

    constexpr bool complete() const {
        // Text::None deliberately maps to the empty string.
        for (size_t i = 1; i < static_cast<size_t>(Text::Count); ++i) {
            if (!strings[i] || !strings[i][0]) return false;
        }
        return true;
    }
};

}  // namespace stick
