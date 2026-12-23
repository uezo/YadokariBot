#pragma once

#include "../Language.h"

namespace stick::lang {

inline constexpr Dictionary Chinese = [] {
    Dictionary t{"zh"};

    // Status
    t[Text::NoPad]         = "未检测到摇杆";
    t[Text::Center]        = "摇杆回中";
    t[Text::Up]            = "向上推";
    t[Text::Release]       = "请松开";
    t[Text::Right]         = "向右推";
    t[Text::Search]        = "等待连接";
    t[Text::Ready]         = "已就绪";
    t[Text::Stop]          = "已停止";
    t[Text::Retry]         = "重发停止指令";
    t[Text::Linked]        = "BLE 已连接";
    t[Text::Scanning]      = "BLE 搜索中";
    t[Text::MicOn]         = "麦克风已开启";
    t[Text::MicMuted]      = "麦克风已静音";
    t[Text::MicUnavailable] = "麦克风不可用";

    // Drive and calibration
    t[Text::Forward]       = "前进";
    t[Text::Reverse]       = "后退";
    t[Text::TurnRight]     = "右转";
    t[Text::TurnLeft]      = "左转";
    t[Text::OpenMenu]      = "按下打开菜单";
    t[Text::HoldToTalk]    = "按住B说话";
    t[Text::SpeakNow]      = "请说话";
    t[Text::WaitForMic]    = "等待响应";
    t[Text::ReleaseToSend1] = "松开B键";
    t[Text::ReleaseToSend2] = "即可发送";
    t[Text::PttRetry]      = "重发结束指令";
    t[Text::CheckHat]      = "检查 HAT";
    t[Text::Retrying]      = "重新检测中";
    t[Text::DriveStop1]    = "摇杆回中";
    t[Text::DriveStop2]    = "或按A停止";
    t[Text::StopAction]    = "A 停止";
    t[Text::Calibrating]   = "方向校准";
    t[Text::Cancel]        = "A 取消";

    // Menu and feedback
    t[Text::Menu]          = "菜单";
    t[Text::Motions]       = "动作";
    t[Text::Faces]         = "表情";
    t[Text::Led]           = "灯效";
    t[Text::Language]      = "语言";
    t[Text::Robots]        = "机器人";
    t[Text::English]       = "English";
    t[Text::Japanese]      = "日本語";
    t[Text::Chinese]       = "简体中文";
    t[Text::Korean]        = "한국어";
    t[Text::Confirm]       = "按下确认";
    t[Text::Back]          = "返回";
    t[Text::Home]          = "A 主页";
    t[Text::Offline]       = "BLE 未连接";
    t[Text::Failed]        = "发送失败";
    t[Text::LedError]      = "LED 异常";
    t[Text::Applied]       = "已生效";
    t[Text::Sent]          = "已发送";

    // Speaker volume
    t[Text::Volume]        = "音量";
    t[Text::VolAdjust]     = "上下调节5%";
    t[Text::VolChecking]   = "读取中";
    t[Text::VolMissing]    = "无法获取音量";
    t[Text::VolMuted]      = "已静音";
    t[Text::VolMismatch]   = "未生效";

    // Leg trim
    t[Text::LegTrim]       = "腿部校准";
    t[Text::FrontLeft]     = "左前";
    t[Text::FrontRight]    = "右前";
    t[Text::RearLeft]      = "左后";
    t[Text::RearRight]     = "右后";
    t[Text::TrimSave]      = "保存到机器人";
    t[Text::TrimUndo]      = "恢复保存值";
    t[Text::TrimGet]       = "重新读取";
    t[Text::TrimSaved]     = "已保存";
    t[Text::TrimUnsaved]   = "未保存";
    t[Text::TrimNeutral]   = "请先恢复站姿";
    t[Text::TrimDriver]    = "舵机未连接";
    t[Text::TrimUnsupported] = "暂不支持";
    t[Text::TrimMissing]   = "无响应";
    t[Text::TrimDisabled]  = "不可用";
    t[Text::TrimRetry]     = "按下重试";
    t[Text::TrimStep]      = "每次1°";
    t[Text::TrimApply]     = "按下应用";

    // Network status
    t[Text::Network]       = "网络状态";
    t[Text::NetUnknown]    = "无法获取";
    t[Text::NetUnset]      = "未设置";
    t[Text::NetOnline]     = "已连接";
    t[Text::NetNoSsid]     = "未找到 SSID";
    t[Text::NetFailed]     = "连接失败";
    t[Text::NetOffline]    = "已断开";
    t[Text::NetWaitWifi]   = "等待 Wi-Fi";

    // Robot selection
    t[Text::OpenRobots]    = "选择机器人";
    t[Text::NoRobots]      = "未找到机器人";
    t[Text::Connecting]    = "连接中";
    t[Text::Saved]         = "已保存";
    t[Text::ConnectFailed] = "连接失败";
    t[Text::SaveFailed]    = "保存失败";
    t[Text::Unavailable]   = "未找到";
    t[Text::BleError]      = "BLE 异常";
    t[Text::SaveRobot]     = "保存机器人";
    t[Text::LinkAndSave]   = "连接并保存";

    // Motions
    t[Text::Dance]         = "跳舞";
    t[Text::Wiggle]        = "扭一扭";
    t[Text::Crouch]        = "蹲下";
    t[Text::Neutral]       = "恢复站姿";
    t[Text::Prone]         = "趴下";
    t[Text::Wave]          = "挥手";
    t[Text::TiltLeft]      = "左倾";
    t[Text::TiltRight]     = "右倾";
    t[Text::TiltForward]   = "前倾";
    t[Text::TiltBackward]  = "后仰";

    // Faces
    t[Text::Happy]         = "开心";
    t[Text::Surprised]     = "惊讶";
    t[Text::Struggling]    = "挣扎";
    t[Text::Sleepy]        = "犯困";
    t[Text::Angry]         = "生气";
    t[Text::Walking]       = "行走中";
    t[Text::Normal]        = "默认表情";

    // LED effects and colors
    t[Text::Gaming]        = "彩虹灯";
    t[Text::Comet]         = "流星";
    t[Text::Breathe]       = "呼吸灯";
    t[Text::Candle]        = "烛光";
    t[Text::AllOff]        = "全部关闭";
    t[Text::White]         = "白色";
    t[Text::Red]           = "红色";
    t[Text::Orange]        = "橙色";
    t[Text::Yellow]        = "黄色";
    t[Text::Green]         = "绿色";
    t[Text::Cyan]          = "青色";
    t[Text::Blue]          = "蓝色";
    t[Text::Purple]        = "紫色";
    t[Text::Pink]          = "粉色";
    return t;
}();

static_assert(Chinese.complete(), "Missing Chinese translation");

}  // namespace stick::lang
