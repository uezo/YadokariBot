#pragma once

#include "../Language.h"

namespace stick::lang {

inline constexpr Dictionary Japanese = [] {
    Dictionary t{"ja"};

    // Status
    t[Text::NoPad]         = "入力なし";
    t[Text::Center]        = "中央で待つ";
    t[Text::Up]            = "上に倒す";
    t[Text::Release]       = "手を離す";
    t[Text::Right]         = "右に倒す";
    t[Text::Search]        = "接続待ち";
    t[Text::Ready]         = "操作OK";
    t[Text::Stop]          = "停止";
    t[Text::Retry]         = "停止再送";
    t[Text::Linked]        = "BLE 接続済";
    t[Text::Scanning]      = "BLE 検索中";
    t[Text::MicOn]         = "マイクON";
    t[Text::MicMuted]      = "ミュート";
    t[Text::MicUnavailable] = "マイクなし";

    // Drive and calibration
    t[Text::Forward]       = "前進";
    t[Text::Reverse]       = "後退";
    t[Text::TurnRight]     = "右旋回";
    t[Text::TurnLeft]      = "左旋回";
    t[Text::OpenMenu]      = "押す メニュー";
    t[Text::HoldToTalk]    = "Bで話す";
    t[Text::SpeakNow]      = "話せます";
    t[Text::WaitForMic]    = "応答待ち";
    t[Text::ReleaseToSend1] = "Bを離すと";
    t[Text::ReleaseToSend2] = "送信";
    t[Text::PttRetry]      = "終了再試行";
    t[Text::CheckHat]      = "HATを確認";
    t[Text::Retrying]      = "再検出中";
    t[Text::DriveStop1]    = "中央に戻すか";
    t[Text::DriveStop2]    = "Aで停止";
    t[Text::StopAction]    = "A 停止";
    t[Text::Calibrating]   = "方向調整";
    t[Text::Cancel]        = "A 中止";

    // Menu and feedback
    t[Text::Menu]          = "メニュー";
    t[Text::Motions]       = "モーション";
    t[Text::Faces]         = "表情";
    t[Text::Led]           = "LED";
    t[Text::Language]      = "言語";
    t[Text::Robots]        = "接続先";
    t[Text::English]       = "English";
    t[Text::Japanese]      = "日本語";
    t[Text::Chinese]       = "简体中文";
    t[Text::Korean]        = "한국어";
    t[Text::Confirm]       = "押して決定";
    t[Text::Back]          = "戻る";
    t[Text::Home]          = "A 操縦";
    t[Text::Offline]       = "BLE 未接続";
    t[Text::Failed]        = "送信失敗";
    t[Text::LedError]      = "LEDエラー";
    t[Text::Applied]       = "適用済み";
    t[Text::Sent]          = "送信済み";

    // Speaker volume
    t[Text::Volume]        = "音量";
    t[Text::VolAdjust]     = "上下で5%ずつ";
    t[Text::VolChecking]   = "確認中";
    t[Text::VolMissing]    = "音量取得不可";
    t[Text::VolMuted]      = "消音中";
    t[Text::VolMismatch]   = "未反映";

    // Leg trim
    t[Text::LegTrim]       = "脚の調整";
    t[Text::FrontLeft]     = "左前";
    t[Text::FrontRight]    = "右前";
    t[Text::RearLeft]      = "左後";
    t[Text::RearRight]     = "右後";
    t[Text::TrimSave]      = "本体に保存";
    t[Text::TrimUndo]      = "保存値に戻す";
    t[Text::TrimGet]       = "再取得";
    t[Text::TrimSaved]     = "保存済み";
    t[Text::TrimUnsaved]   = "未保存";
    t[Text::TrimNeutral]   = "先に中立へ";
    t[Text::TrimDriver]    = "サーボなし";
    t[Text::TrimUnsupported] = "未対応";
    t[Text::TrimMissing]   = "応答なし";
    t[Text::TrimDisabled]  = "選択不可";
    t[Text::TrimRetry]     = "押して再取得";
    t[Text::TrimStep]      = "1°ずつ";
    t[Text::TrimApply]     = "押して反映";

    // Network status
    t[Text::Network]       = "通信状態";
    t[Text::NetUnknown]    = "取得不可";
    t[Text::NetUnset]      = "未設定";
    t[Text::NetOnline]     = "接続済み";
    t[Text::NetNoSsid]     = "SSID未検出";
    t[Text::NetFailed]     = "接続失敗";
    t[Text::NetOffline]    = "切断";
    t[Text::NetWaitWifi]   = "Wi-Fi待ち";

    // Robot selection
    t[Text::OpenRobots]    = "接続先を開く";
    t[Text::NoRobots]      = "候補なし";
    t[Text::Connecting]    = "接続中";
    t[Text::Saved]         = "保存しました";
    t[Text::ConnectFailed] = "接続失敗";
    t[Text::SaveFailed]    = "保存失敗";
    t[Text::Unavailable]   = "未検出";
    t[Text::BleError]      = "BLEエラー";
    t[Text::SaveRobot]     = "接続先を保存";
    t[Text::LinkAndSave]   = "接続して保存";

    // Motions
    t[Text::Dance]         = "ダンス";
    t[Text::Wiggle]        = "うにうに";
    t[Text::Crouch]        = "しゃがみ";
    t[Text::Neutral]       = "中立に戻す";
    t[Text::Prone]         = "伏せ";
    t[Text::Wave]          = "手を振る";
    t[Text::TiltLeft]      = "左に傾く";
    t[Text::TiltRight]     = "右に傾く";
    t[Text::TiltForward]   = "前傾";
    t[Text::TiltBackward]  = "後傾";

    // Faces
    t[Text::Happy]         = "ニコ";
    t[Text::Surprised]     = "びっくり";
    t[Text::Struggling]    = "ぎゃー";
    t[Text::Sleepy]        = "ねむ";
    t[Text::Angry]         = "怒った顔";
    t[Text::Walking]       = "歩行中";
    t[Text::Normal]        = "いつもの顔";

    // LED effects and colors
    t[Text::Gaming]        = "ゲーミング";
    t[Text::Comet]         = "流れ星";
    t[Text::Breathe]       = "深呼吸";
    t[Text::Candle]        = "キャンドル";
    t[Text::AllOff]        = "全消灯";
    t[Text::White]         = "白";
    t[Text::Red]           = "赤";
    t[Text::Orange]        = "オレンジ";
    t[Text::Yellow]        = "黄";
    t[Text::Green]         = "緑";
    t[Text::Cyan]          = "水色";
    t[Text::Blue]          = "青";
    t[Text::Purple]        = "紫";
    t[Text::Pink]          = "ピンク";
    return t;
}();

static_assert(Japanese.complete(), "Missing Japanese translation");

}  // namespace stick::lang
