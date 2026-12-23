#pragma once

#include "../Language.h"

namespace stick::lang {

inline constexpr Dictionary Korean = [] {
    Dictionary t{"ko"};

    // Status
    t[Text::NoPad]         = "스틱 없음";
    t[Text::Center]        = "중앙에 두기";
    t[Text::Up]            = "위로 밀기";
    t[Text::Release]       = "손 떼기";
    t[Text::Right]         = "우측으로 밀기";
    t[Text::Search]        = "연결 대기";
    t[Text::Ready]         = "준비 완료";
    t[Text::Stop]          = "정지";
    t[Text::Retry]         = "정지 재시도";
    t[Text::Linked]        = "BLE 연결됨";
    t[Text::Scanning]      = "BLE 검색 중";
    t[Text::MicOn]         = "마이크 켜짐";
    t[Text::MicMuted]      = "음소거";
    t[Text::MicUnavailable] = "마이크 없음";

    // Drive and calibration
    t[Text::Forward]       = "전진";
    t[Text::Reverse]       = "후진";
    t[Text::TurnRight]     = "우회전";
    t[Text::TurnLeft]      = "좌회전";
    t[Text::OpenMenu]      = "눌러서 메뉴";
    t[Text::HoldToTalk]    = "B 눌러 말하기";
    t[Text::SpeakNow]      = "말하세요";
    t[Text::WaitForMic]    = "응답 대기 중";
    t[Text::ReleaseToSend1] = "B를 놓으면";
    t[Text::ReleaseToSend2] = "전송";
    t[Text::PttRetry]      = "종료 재시도";
    t[Text::CheckHat]      = "HAT 확인";
    t[Text::Retrying]      = "재시도 중";
    t[Text::DriveStop1]    = "스틱을 놓거나";
    t[Text::DriveStop2]    = "A로 정지";
    t[Text::StopAction]    = "A  정지";
    t[Text::Calibrating]   = "방향 조정";
    t[Text::Cancel]        = "A  취소";

    // Menu and feedback
    t[Text::Menu]          = "메뉴";
    t[Text::Motions]       = "동작";
    t[Text::Faces]         = "표정";
    t[Text::Led]           = "LED";
    t[Text::Language]      = "언어";
    t[Text::Robots]        = "로봇";
    t[Text::English]       = "English";
    t[Text::Japanese]      = "日本語";
    t[Text::Chinese]       = "简体中文";
    t[Text::Korean]        = "한국어";
    t[Text::Confirm]       = "눌러 선택";
    t[Text::Back]          = "뒤로";
    t[Text::Home]          = "A 홈";
    t[Text::Offline]       = "BLE 미연결";
    t[Text::Failed]        = "전송 실패";
    t[Text::LedError]      = "LED 오류";
    t[Text::Applied]       = "적용됨";
    t[Text::Sent]          = "전송 완료";

    // Speaker volume
    t[Text::Volume]        = "음량";
    t[Text::VolAdjust]     = "위아래 5%씩";
    t[Text::VolChecking]   = "확인 중";
    t[Text::VolMissing]    = "음량 미확인";
    t[Text::VolMuted]      = "음소거";
    t[Text::VolMismatch]   = "적용 안 됨";

    // Leg trim
    t[Text::LegTrim]       = "다리 조정";
    t[Text::FrontLeft]     = "좌측 앞";
    t[Text::FrontRight]    = "우측 앞";
    t[Text::RearLeft]      = "좌측 뒤";
    t[Text::RearRight]     = "우측 뒤";
    t[Text::TrimSave]      = "로봇에 저장";
    t[Text::TrimUndo]      = "저장값 복원";
    t[Text::TrimGet]       = "다시 읽기";
    t[Text::TrimSaved]     = "저장됨";
    t[Text::TrimUnsaved]   = "미저장";
    t[Text::TrimNeutral]   = "기본 자세로";
    t[Text::TrimDriver]    = "서보 없음";
    t[Text::TrimUnsupported] = "지원 안 됨";
    t[Text::TrimMissing]   = "응답 없음";
    t[Text::TrimDisabled]  = "선택 불가";
    t[Text::TrimRetry]     = "눌러 재시도";
    t[Text::TrimStep]      = "1°씩";
    t[Text::TrimApply]     = "눌러 적용";

    // Network status
    t[Text::Network]       = "네트워크";
    t[Text::NetUnknown]    = "확인 불가";
    t[Text::NetUnset]      = "미설정";
    t[Text::NetOnline]     = "연결됨";
    t[Text::NetNoSsid]     = "SSID 없음";
    t[Text::NetFailed]     = "연결 실패";
    t[Text::NetOffline]    = "연결 끊김";
    t[Text::NetWaitWifi]   = "Wi-Fi 대기";

    // Robot selection
    t[Text::OpenRobots]    = "로봇 목록";
    t[Text::NoRobots]      = "로봇 없음";
    t[Text::Connecting]    = "연결 중";
    t[Text::Saved]         = "저장됨";
    t[Text::ConnectFailed] = "연결 실패";
    t[Text::SaveFailed]    = "저장 실패";
    t[Text::Unavailable]   = "못 찾음";
    t[Text::BleError]      = "BLE 오류";
    t[Text::SaveRobot]     = "로봇 저장";
    t[Text::LinkAndSave]   = "연결 후 저장";

    // Motions
    t[Text::Dance]         = "춤추기";
    t[Text::Wiggle]        = "흔들기";
    t[Text::Crouch]        = "웅크리기";
    t[Text::Neutral]       = "기본 자세";
    t[Text::Prone]         = "엎드리기";
    t[Text::Wave]          = "손 흔들기";
    t[Text::TiltLeft]      = "좌로 기울기";
    t[Text::TiltRight]     = "우로 기울기";
    t[Text::TiltForward]   = "앞으로 숙임";
    t[Text::TiltBackward]  = "뒤로 젖힘";

    // Faces
    t[Text::Happy]         = "기쁨";
    t[Text::Surprised]     = "놀람";
    t[Text::Struggling]    = "힘겨움";
    t[Text::Sleepy]        = "졸림";
    t[Text::Angry]         = "화남";
    t[Text::Walking]       = "걷는 중";
    t[Text::Normal]        = "기본 표정";

    // LED effects and colors
    t[Text::Gaming]        = "게이밍";
    t[Text::Comet]         = "별똥별";
    t[Text::Breathe]       = "숨쉬기";
    t[Text::Candle]        = "촛불";
    t[Text::AllOff]        = "모두 끄기";
    t[Text::White]         = "흰색";
    t[Text::Red]           = "빨강";
    t[Text::Orange]        = "주황";
    t[Text::Yellow]        = "노랑";
    t[Text::Green]         = "초록";
    t[Text::Cyan]          = "하늘색";
    t[Text::Blue]          = "파랑";
    t[Text::Purple]        = "보라";
    t[Text::Pink]          = "분홍";
    return t;
}();

static_assert(Korean.complete(), "Missing Korean translation");

}  // namespace stick::lang
