#pragma once

#include "BodyAdapter.h"
#include "Defaults.h"
#include "CrawlGait.h"

#include <cstdint>

namespace yadokaribot {

enum class MotionPriority : uint8_t {
    Autonomous = 0,
    Conversation = 1,
    ManualControl = 2,
    Reflex = 3
};

enum class MotionAction : uint8_t {
    Neutral = 0,
    Move,       // vx (-1..1), omega (-1..1)
    Crouch,     // intensity = depth (0..1)
    Wiggle,     // intensity (0..1)
    Dance,      // intensity (0..1)
    Struggle,   // intensity (0..1), e.g., flipped reflex
    DirectJoints,
    Prone,
    WaveHand,
    TiltRight,
    TiltLeft,
    TiltForward,
    TiltBackward,
    Talking,    // randomized leans and waves
    SmallGesture
};

enum class SmallGesture : uint8_t { Twitch, Fidget, Stretch, Tuck, Breathe };

// Resolved on the receiver task. The name points into the bot's static motion table.
struct ConversationMotion {
    const char* name = nullptr;
    MotionAction action = MotionAction::Neutral;
    float vx = 0;
    float omega = 0;
    uint32_t durationMs = 0;
};

struct MotionRequest {
    bool active = false;
    MotionAction action = MotionAction::Neutral;
    float vx = 0.0f;
    float omega = 0.0f;
    float intensity = 1.0f;
    float directAngles[8] = {};
    uint8_t directCount = 0;  // Leading joints from setJointAngles().
    uint8_t extraJointMask = 0;  // Individual targets beyond that prefix.
    uint32_t updatedAtMs = 0;
    uint32_t manualHoldMs = 0;  // Zero uses the configured manual input timeout.
    SmallGesture gesture = SmallGesture::Twitch;
    bool rightFirst = false;
};

class MotionController {
public:
    static constexpr uint8_t kPriorityCount = static_cast<uint8_t>(MotionPriority::Reflex) + 1;
    static constexpr uint32_t kManualPoseDurationMs = 10000;

    MotionController() = default;

    void attachBody(BodyAdapter* body) { body_ = body; }
    void configure(uint32_t manualTimeoutMs, uint32_t updateIntervalMs, float neutralDeg = defaults::kServoNeutralDeg,
                   uint32_t conversationMoveTimeoutMs = defaults::kConversationMoveTimeoutMs);
    void setMinCycleMs(uint16_t walkMs, uint16_t turnMs) { crawl_.setMinCycleMs(walkMs, turnMs); }

    // High-level semantic action API
    // Stops manual movement by default. Pass Autonomous to set the idle posture.
    void standNeutral(MotionPriority prio = MotionPriority::ManualControl);
    void move(float vx, float omega, MotionPriority prio = MotionPriority::ManualControl);
    void walkForward(float speed = 1.0f, MotionPriority prio = MotionPriority::ManualControl);
    void walkBackward(float speed = 1.0f, MotionPriority prio = MotionPriority::ManualControl);
    void turnLeft(float speed = 1.0f, MotionPriority prio = MotionPriority::ManualControl);
    void turnRight(float speed = 1.0f, MotionPriority prio = MotionPriority::ManualControl);
    void crouch(float depth = 1.0f, MotionPriority prio = MotionPriority::ManualControl);
    void wiggle(float intensity = 0.5f, MotionPriority prio = MotionPriority::Autonomous);
    // One shot from idle. A higher-priority request permanently cancels it.
    bool startSmallGesture(SmallGesture gesture, bool rightFirst = false);
    bool isSmallGestureActive() const;  // Includes the request before its first update.
    void cancelSmallGesture();
    // Refreshing intensity preserves the current gesture. Clear the priority to settle.
    void talk(float intensity = 0.5f, MotionPriority prio = MotionPriority::Conversation);
    // Speech gestures yield to explicit motions, which have their own lifetime.
    static bool resolveMotion(const char* name, ConversationMotion& out);
    bool startConversationMotion(const ConversationMotion& motion);
    // Release the speech gesture without stopping playback or an explicit movement.
    void endSpeechGesture();
    void dance(float intensity = 1.0f, MotionPriority prio = MotionPriority::ManualControl);
    void pose(MotionAction action, MotionPriority prio = MotionPriority::ManualControl);
    bool pose(const char* name, MotionPriority prio = MotionPriority::ManualControl);
    void struggle(float intensity = 1.0f, MotionPriority prio = MotionPriority::Reflex);

    // At one priority, setJointAngle adds or updates one target. setJointAngles
    // replaces the request with the first count joints. Other joints stay untouched.
    void setJointAngle(uint8_t jointId, float deg, MotionPriority prio = MotionPriority::ManualControl);
    void setJointAngles(const float* degs, uint8_t count, MotionPriority prio = MotionPriority::ManualControl,
                        uint32_t manualHoldMs = 0);

    void clearPriority(MotionPriority prio);
    void setAudioAmplitude(float amplitude);

    MotionPriority activePriority() const { return activePriority_; }
    MotionAction activeAction() const { return activeAction_; }
    uint32_t lastCycleMs() const { return crawl_.lastCycleMs(); }
    bool hasManualRequest() const {
        return slots_[static_cast<uint8_t>(MotionPriority::ManualControl)].active;
    }
    // A reflex cancels manual control and ignores new manual requests until cleared.
    bool hasReflexRequest() const {
        return slots_[static_cast<uint8_t>(MotionPriority::Reflex)].active;
    }
    bool hasConversationMotion() const;
    // Also checks pending requests and the last commanded angles during a return to neutral.
    bool isAtNeutral() const;
    // An explicit stop can be neutral while still reserving control of the legs.
    bool isIdle() const;

    void update(uint32_t nowMs);

private:
    int selectedSlot() const;
    static float clampUnit(float v, float lo, float hi);
    void setSlot(MotionPriority prio, const MotionRequest& req);
    void applyAction(const MotionRequest& req, uint32_t nowMs, uint32_t elapsedMs, const float current[8]);

    struct TalkingMotion {
        void begin() { durationMs = 0; }
        void render(uint32_t nowMs, float intensity, float neutral, const float current[4], float target[4]);
        void release(uint32_t nowMs, const float current[4]);
        void blendOut(uint32_t nowMs, float neutral, float target[4]);
        bool releasing = false;

    private:
        void choose(uint32_t nowMs, float intensity, bool first, float neutral, const float current[4]);

        float from[4] = {}, to[4] = {};
        uint32_t startMs = 0, durationMs = 0, transitionMs = 0;
        int hand = -1;
        float amplitude = 0;
        uint32_t periodMs = 0, cycles = 0;
        uint32_t lastWaveMs = 0;
        bool waveCooldown = false;
    } talking_;

    CrawlGait crawl_;
    BodyAdapter* body_ = nullptr;
    MotionRequest slots_[kPriorityCount];
    MotionPriority activePriority_ = MotionPriority::Autonomous;
    MotionAction activeAction_ = MotionAction::Neutral;

    uint32_t manualTimeoutMs_ = defaults::kManualTimeoutMs;
    uint32_t conversationMoveTimeoutMs_ = defaults::kConversationMoveTimeoutMs;
    uint32_t conversationDurationMs_ = 0;  // Zero holds the pose until replaced or canceled.
    uint32_t updateIntervalMs_ = defaults::kMotionUpdateIntervalMs;
    uint32_t lastUpdateMs_ = 0;
    uint32_t wiggleStartMs_ = 0;
    float neutralDeg_ = defaults::kServoNeutralDeg;
    float maxStepDeg_ = 8.0f;  // Slew-rate limit per 20ms tick to reduce servo inrush current
    float audioAmplitude_ = 0.0f;
};

}  // namespace yadokaribot
