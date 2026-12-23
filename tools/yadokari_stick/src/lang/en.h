#pragma once

#include "../Language.h"

namespace stick::lang {

inline constexpr Dictionary English = [] {
    Dictionary t{"en"};

    // Status
    t[Text::NoPad]         = "No joystick";
    t[Text::Center]        = "Center stick";
    t[Text::Up]            = "Push up";
    t[Text::Release]       = "Release";
    t[Text::Right]         = "Push right";
    t[Text::Search]        = "Waiting";
    t[Text::Ready]         = "Ready";
    t[Text::Stop]          = "Stopped";
    t[Text::Retry]         = "Retry stop";
    t[Text::Linked]        = "BLE connected";
    t[Text::Scanning]      = "BLE scanning";
    t[Text::MicOn]         = "Mic ON";
    t[Text::MicMuted]      = "Mic muted";
    t[Text::MicUnavailable] = "No mic";

    // Drive and calibration
    t[Text::Forward]       = "Forward";
    t[Text::Reverse]       = "Reverse";
    t[Text::TurnRight]     = "Right";
    t[Text::TurnLeft]      = "Left";
    t[Text::OpenMenu]      = "Click  Menu";
    t[Text::HoldToTalk]    = "Hold B  Talk";
    t[Text::SpeakNow]      = "Speak now";
    t[Text::WaitForMic]    = "Waiting...";
    t[Text::ReleaseToSend1] = "Release B";
    t[Text::ReleaseToSend2] = "to send";
    t[Text::PttRetry]      = "Retrying end";
    t[Text::CheckHat]      = "Check HAT";
    t[Text::Retrying]      = "Retrying...";
    t[Text::DriveStop1]    = "Center stick";
    t[Text::DriveStop2]    = "or A to stop";
    t[Text::StopAction]    = "A  Stop";
    t[Text::Calibrating]   = "Calibrate";
    t[Text::Cancel]        = "A  Cancel";

    // Menu and feedback
    t[Text::Menu]          = "Menu";
    t[Text::Motions]       = "Motions";
    t[Text::Faces]         = "Faces";
    t[Text::Led]           = "LED";
    t[Text::Language]      = "Language";
    t[Text::Robots]        = "Robots";
    t[Text::English]       = "English";
    t[Text::Japanese]      = "日本語";
    t[Text::Chinese]       = "简体中文";
    t[Text::Korean]        = "한국어";
    t[Text::Confirm]       = "Click OK";
    t[Text::Back]          = "Back";
    t[Text::Home]          = "A Home";
    t[Text::Offline]       = "BLE offline";
    t[Text::Failed]        = "Send failed";
    t[Text::LedError]      = "LED error";
    t[Text::Applied]       = "Applied";
    t[Text::Sent]          = "Sent";

    // Speaker volume
    t[Text::Volume]        = "Volume";
    t[Text::VolAdjust]     = "Up/down 5%";
    t[Text::VolChecking]   = "Checking";
    t[Text::VolMissing]    = "Unavailable";
    t[Text::VolMuted]      = "Muted";
    t[Text::VolMismatch]   = "Not applied";

    // Leg trim
    t[Text::LegTrim]       = "Leg trim";
    t[Text::FrontLeft]     = "Front L";
    t[Text::FrontRight]    = "Front R";
    t[Text::RearLeft]      = "Rear L";
    t[Text::RearRight]     = "Rear R";
    t[Text::TrimSave]      = "Save to bot";
    t[Text::TrimUndo]      = "Undo edits";
    t[Text::TrimGet]       = "Refresh";
    t[Text::TrimSaved]     = "Saved";
    t[Text::TrimUnsaved]   = "Not saved";
    t[Text::TrimNeutral]   = "Set neutral";
    t[Text::TrimDriver]    = "No servos";
    t[Text::TrimUnsupported] = "Unsupported";
    t[Text::TrimMissing]   = "No reply";
    t[Text::TrimDisabled]  = "Disabled";
    t[Text::TrimRetry]     = "Click retry";
    t[Text::TrimStep]      = "1° steps";
    t[Text::TrimApply]     = "Click apply";

    // Network status
    t[Text::Network]       = "Network";
    t[Text::NetUnknown]    = "Unavailable";
    t[Text::NetUnset]      = "Not set";
    t[Text::NetOnline]     = "Connected";
    t[Text::NetNoSsid]     = "No SSID";
    t[Text::NetFailed]     = "Failed";
    t[Text::NetOffline]    = "Disconnected";
    t[Text::NetWaitWifi]   = "Needs Wi-Fi";

    // Robot selection
    t[Text::OpenRobots]    = "Open Robots";
    t[Text::NoRobots]      = "No robots yet";
    t[Text::Connecting]    = "Connecting";
    t[Text::Saved]         = "Saved";
    t[Text::ConnectFailed] = "Can't connect";
    t[Text::SaveFailed]    = "Save failed";
    t[Text::Unavailable]   = "Not found";
    t[Text::BleError]      = "BLE error";
    t[Text::SaveRobot]     = "Save robot";
    t[Text::LinkAndSave]   = "Link & save";

    // Motions
    t[Text::Dance]         = "Dance";
    t[Text::Wiggle]        = "Wiggle";
    t[Text::Crouch]        = "Crouch";
    t[Text::Neutral]       = "Neutral";
    t[Text::Prone]         = "Lie down";
    t[Text::Wave]          = "Wave";
    t[Text::TiltLeft]      = "Lean left";
    t[Text::TiltRight]     = "Lean right";
    t[Text::TiltForward]   = "Lean forward";
    t[Text::TiltBackward]  = "Lean back";

    // Faces
    t[Text::Happy]         = "Happy";
    t[Text::Surprised]     = "Surprised";
    t[Text::Struggling]    = "Struggling";
    t[Text::Sleepy]        = "Sleepy";
    t[Text::Angry]         = "Angry";
    t[Text::Walking]       = "Walking";
    t[Text::Normal]        = "Normal";

    // LED effects and colors
    t[Text::Gaming]        = "Gaming";
    t[Text::Comet]         = "Comet";
    t[Text::Breathe]       = "Breathe";
    t[Text::Candle]        = "Candle";
    t[Text::AllOff]        = "All off";
    t[Text::White]         = "White";
    t[Text::Red]           = "Red";
    t[Text::Orange]        = "Orange";
    t[Text::Yellow]        = "Yellow";
    t[Text::Green]         = "Green";
    t[Text::Cyan]          = "Cyan";
    t[Text::Blue]          = "Blue";
    t[Text::Purple]        = "Purple";
    t[Text::Pink]          = "Pink";
    return t;
}();

static_assert(English.complete(), "Missing English translation");

}  // namespace stick::lang
