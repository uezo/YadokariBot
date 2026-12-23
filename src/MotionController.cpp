#include "MotionController.h"
#include "LegTrim.h"

#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <random>
#include <strings.h>

namespace yadokaribot {

namespace {
struct BodyPose {
    const char* name;
    float splay[4];  // FL, FR, RL, RR. Positive angles shorten vertical reach.
};

// On the 35-degree mounts, 52 degrees of outward splay puts the front toes
// almost straight ahead of their shafts and the rear toes almost straight back.
constexpr BodyPose kBodyPoses[] = {
    {"prone",         {52, 52, 52, 52}},
    {"wave_hand",     { 0,  0, 22,-12}},  // Three planted feet from the gait's right-front return.
    {"tilt_right",    { 0, 44,  0, 44}},
    {"tilt_left",     {44,  0, 44,  0}},
    {"tilt_forward",  {44, 44,  0,  0}},
    {"tilt_backward", { 0,  0, 44, 44}},
};
constexpr size_t kFirstPose = static_cast<size_t>(MotionAction::Prone);
constexpr size_t kPoseCount = sizeof(kBodyPoses) / sizeof(kBodyPoses[0]);
static_assert(kFirstPose + kPoseCount == static_cast<size_t>(MotionAction::TiltBackward) + 1);

// Positive toe rises (mm) lower the front and right edges of the shell.
void tiltAngles(float neutral, float frontRise, float rightRise, float target[4]) {
    const float riseMm[] = {frontRise - rightRise, frontRise + rightRise,
                            -frontRise - rightRise, -frontRise + rightRise};

    // The CAD toe is 30.5 mm out and 6.6 mm fore/aft of the tilted
    // shaft. Its vertical reach is 17.90 * cos(splay + 12.21 deg).
    // Start around 26 deg of outward splay, on the monotonic branch.
    constexpr float midReachCos = 0.7858f;  // cos(26 + 12.21 deg)
    for (uint8_t i = 0; i < 4; ++i) {
        const float splay = std::acos(midReachCos - riseMm[i] / 17.90f) * 57.29578f - 12.21f;
        target[i] = neutral + kSplaySign[i] * splay;
    }
}

float ease(uint32_t elapsed, uint32_t duration) {
    if (elapsed >= duration) return 1.0f;
    const float u = static_cast<float>(elapsed) / duration;
    return u * u * (3.0f - 2.0f * u);
}

// Each leg makes one smooth out-and-back stroke from logical neutral.
// Start delays ascend in FL, FR, RL, RR order, mirrored for a right lead.
struct GesturePlan {
    float splay;
    uint8_t legs;
    uint32_t strokeMs;
    uint32_t delayMs[4];

    constexpr uint32_t durationMs() const { return delayMs[legs - 1] + strokeMs; }
};
constexpr GesturePlan kGestures[] = {
    { 12, 1,  300, {0}},                 // Twitch
    { 16, 2,  480, {0, 320}},            // Fidget
    { 18, 4,  600, {0, 300, 600, 900}},  // Stretch
    {-10, 2,  700, {0, 0}},              // Tuck
    { 10, 4, 1680, {0, 0, 320, 320}},    // Breathe
};
static_assert(std::size(kGestures) == static_cast<size_t>(SmallGesture::Breathe) + 1);

constexpr uint32_t kLiftMs = 240;
constexpr uint32_t kLandMs = 300;
constexpr uint32_t kReleaseMs = 600;
constexpr uint32_t kWaveCooldownMs = 1400;
constexpr float kWaveCenterDeg = 41.0f;

// A single wave request includes four strokes before the foot lands. Manual waves repeat.
constexpr uint32_t kWaveSettleMs = 220, kWaveLiftMs = 260, kWavePeriodMs = 520;
constexpr uint32_t kWaveCycles = 4;
constexpr uint32_t kWaveStartMs = kWaveSettleMs + kWaveLiftMs;
constexpr uint32_t kWaveLandStartMs = kWaveStartMs + kWaveCycles * kWavePeriodMs;
constexpr uint32_t kWaveOnceMs = kWaveLandStartMs + kWaveLiftMs;
constexpr uint32_t kWigglePeriodMs = 2400;
constexpr uint32_t kDanceBeatMs = 350;
constexpr uint32_t kDancePeriodMs = 8 * kDanceBeatMs + 200;
}

float MotionController::clampUnit(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void MotionController::configure(uint32_t manualTimeoutMs, uint32_t updateIntervalMs, float neutralDeg,
                                 uint32_t conversationMoveTimeoutMs) {
    manualTimeoutMs_ = manualTimeoutMs;
    conversationMoveTimeoutMs_ = conversationMoveTimeoutMs ? conversationMoveTimeoutMs
                                                          : defaults::kConversationMoveTimeoutMs;
    updateIntervalMs_ = updateIntervalMs > 0 ? updateIntervalMs : defaults::kMotionUpdateIntervalMs;
    neutralDeg_ = neutralDeg;
}

void MotionController::setSlot(MotionPriority prio, const MotionRequest& req) {
    uint8_t idx = static_cast<uint8_t>(prio);
    if (idx >= kPriorityCount) return;
    // Only a fresh command after recovery may restart manual movement.
    if (prio == MotionPriority::ManualControl && hasReflexRequest()) return;
    if (prio == MotionPriority::Reflex) clearPriority(MotionPriority::ManualControl);
    if (prio == MotionPriority::Conversation) {
        if (req.action == MotionAction::Talking && hasConversationMotion()) return;
        conversationDurationMs_ = 0;
    } else if (prio > MotionPriority::Conversation && hasConversationMotion()) {
        // A preempted move or pose must never resume after manual control or a reflex.
        clearPriority(MotionPriority::Conversation);
    }
    if (prio > MotionPriority::Autonomous) cancelSmallGesture();
    slots_[idx] = req;
    slots_[idx].active = true;
    slots_[idx].updatedAtMs = millis();
}

void MotionController::clearPriority(MotionPriority prio) {
    uint8_t idx = static_cast<uint8_t>(prio);
    if (idx >= kPriorityCount) return;
    // Clearing the only slot mid-stroke would leave the last angles latched.
    if (prio == MotionPriority::Autonomous && isSmallGestureActive()) {
        cancelSmallGesture();
        return;
    }
    slots_[idx].active = false;
}

void MotionController::standNeutral(MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Neutral;
    setSlot(prio, req);
}

void MotionController::move(float vx, float omega, MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Move;
    req.vx = clampUnit(vx, -1.0f, 1.0f);
    req.omega = clampUnit(omega, -1.0f, 1.0f);
    setSlot(prio, req);
}

void MotionController::walkForward(float speed, MotionPriority prio) {
    move(clampUnit(speed, 0.0f, 1.0f), 0.0f, prio);
}

void MotionController::walkBackward(float speed, MotionPriority prio) {
    move(-clampUnit(speed, 0.0f, 1.0f), 0.0f, prio);
}

void MotionController::turnLeft(float speed, MotionPriority prio) {
    move(0.0f, -clampUnit(speed, 0.0f, 1.0f), prio);
}

void MotionController::turnRight(float speed, MotionPriority prio) {
    move(0.0f, clampUnit(speed, 0.0f, 1.0f), prio);
}

void MotionController::crouch(float depth, MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Crouch;
    req.manualHoldMs = kManualPoseDurationMs;
    req.intensity = clampUnit(depth, 0.0f, 1.0f);
    setSlot(prio, req);
}

void MotionController::wiggle(float intensity, MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Wiggle;
    req.manualHoldMs = kManualPoseDurationMs;
    req.intensity = clampUnit(intensity, 0.0f, 1.0f);
    setSlot(prio, req);
}

bool MotionController::startSmallGesture(SmallGesture gesture, bool rightFirst) {
    if (static_cast<size_t>(gesture) >= std::size(kGestures) || !isIdle() || body_->jointCount() < 4) return false;
    MotionRequest req;
    req.action = MotionAction::SmallGesture;
    req.gesture = gesture;
    req.rightFirst = rightFirst;
    setSlot(MotionPriority::Autonomous, req);
    return true;
}

bool MotionController::isSmallGestureActive() const {
    const auto& slot = slots_[static_cast<uint8_t>(MotionPriority::Autonomous)];
    return slot.active && slot.action == MotionAction::SmallGesture;
}

void MotionController::cancelSmallGesture() {
    auto& slot = slots_[static_cast<uint8_t>(MotionPriority::Autonomous)];
    if (slot.action == MotionAction::SmallGesture) slot.action = MotionAction::Neutral;
}

void MotionController::talk(float intensity, MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Talking;
    req.intensity = clampUnit(intensity, 0.0f, 1.0f);
    setSlot(prio, req);
}

bool MotionController::resolveMotion(const char* name, ConversationMotion& out) {
    if (!name || !*name) return false;
    static constexpr ConversationMotion motions[] = {
        {"forward",    MotionAction::Move,  1,  0},
        {"backward",   MotionAction::Move, -1,  0},
        {"turn_left",  MotionAction::Move,  0, -1},
        {"turn_right", MotionAction::Move,  0,  1},
        {"crouch",     MotionAction::Crouch},
        {"prone",      MotionAction::Prone},
        {"wave_hand",  MotionAction::WaveHand},
        {"dance",      MotionAction::Dance},
        {"wiggle",     MotionAction::Wiggle},
        {"stop",       MotionAction::Neutral},
    };
    for (const auto& motion : motions) {
        if (strcasecmp(name, motion.name) == 0) {
            out = motion;
            return true;
        }
    }
    return false;
}

bool MotionController::hasConversationMotion() const {
    const auto& slot = slots_[static_cast<uint8_t>(MotionPriority::Conversation)];
    return slot.active && slot.action != MotionAction::Talking && slot.action != MotionAction::Neutral;
}

void MotionController::endSpeechGesture() {
    if (!hasConversationMotion()) clearPriority(MotionPriority::Conversation);
}

bool MotionController::startConversationMotion(const ConversationMotion& motion) {
    if (!motion.name || !*motion.name) return false;
    if (motion.action == MotionAction::Neutral) {
        // A stop also replaces a speech gesture hidden under manual control or a reflex.
        standNeutral(MotionPriority::Conversation);
        return true;
    }
    if (hasManualRequest() || hasReflexRequest()) return false;
    MotionRequest req;
    req.action = motion.action;
    uint32_t durationMs = motion.durationMs;
    switch (req.action) {
        case MotionAction::Move: {
            const float vx = motion.vx, omega = motion.omega;
            if (!std::isfinite(vx) || !std::isfinite(omega) || (vx == 0 && omega == 0)) return false;
            move(vx, omega, MotionPriority::Conversation);
            conversationDurationMs_ = durationMs ? std::min(durationMs, conversationMoveTimeoutMs_)
                                                 : conversationMoveTimeoutMs_;
            return true;
        }
        case MotionAction::Wiggle:
            req.intensity = 0.7f;
            durationMs = kWigglePeriodMs;
            break;
        case MotionAction::WaveHand:
            durationMs = kWaveOnceMs;
            break;
        case MotionAction::Dance:
            durationMs = kDancePeriodMs;
            break;
        case MotionAction::Crouch:
        case MotionAction::Prone:
            break;  // No duration means hold the posture.
        default:
            return false;
    }
    setSlot(MotionPriority::Conversation, req);
    conversationDurationMs_ = durationMs;
    return true;
}

void MotionController::dance(float intensity, MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Dance;
    req.manualHoldMs = kManualPoseDurationMs;
    req.intensity = clampUnit(intensity, 0.0f, 1.0f);
    setSlot(prio, req);
}

void MotionController::pose(MotionAction action, MotionPriority prio) {
    if (action < MotionAction::Prone || action > MotionAction::TiltBackward) return;
    MotionRequest req;
    req.action = action;
    req.manualHoldMs = kManualPoseDurationMs;
    setSlot(prio, req);
}

bool MotionController::pose(const char* name, MotionPriority prio) {
    if (!name) return false;
    for (size_t i = 0; i < kPoseCount; ++i) {
        if (std::strcmp(name, kBodyPoses[i].name) == 0) {
            pose(static_cast<MotionAction>(kFirstPose + i), prio);
            return true;
        }
    }
    return false;
}

void MotionController::struggle(float intensity, MotionPriority prio) {
    MotionRequest req;
    req.action = MotionAction::Struggle;
    req.intensity = clampUnit(intensity, 0.0f, 1.0f);
    setSlot(prio, req);
}

void MotionController::setJointAngle(uint8_t jointId, float deg, MotionPriority prio) {
    uint8_t idx = static_cast<uint8_t>(prio);
    if (idx >= kPriorityCount || jointId >= 8 || (body_ && jointId >= body_->jointCount())) return;

    MotionRequest slot = slots_[idx];
    if (!slot.active || slot.action != MotionAction::DirectJoints) slot = {};
    slot.action = MotionAction::DirectJoints;
    slot.directAngles[jointId] = deg;
    if (jointId >= slot.directCount) slot.extraJointMask |= 1u << jointId;
    slot.manualHoldMs = 0;
    setSlot(prio, slot);
}

void MotionController::setJointAngles(const float* degs, uint8_t count, MotionPriority prio,
                                      uint32_t manualHoldMs) {
    if (!degs || count == 0) return;
    MotionRequest req;
    req.action = MotionAction::DirectJoints;
    req.manualHoldMs = manualHoldMs;
    req.directCount = count > 8 ? 8 : count;
    for (uint8_t i = 0; i < req.directCount; ++i) {
        req.directAngles[i] = degs[i];
    }
    setSlot(prio, req);
}

void MotionController::setAudioAmplitude(float amplitude) {
    audioAmplitude_ = clampUnit(amplitude, 0.0f, 1.0f);
    if (audioAmplitude_ > 0.0f) cancelSmallGesture();
}

void MotionController::TalkingMotion::choose(uint32_t nowMs, float intensity, bool first,
                                           float neutral, const float current[4]) {
    // Draw once per gesture. The clock is independent of request refreshes.
    std::minstd_rand random(nowMs);
    startMs = nowMs;
    std::copy_n(current, 4, from);
    transitionMs = 320 + random() % 161;
    durationMs = first ? 700 + random() % 301 : 900 + random() % 551;
    hand = -1;
    if (waveCooldown && nowMs - lastWaveMs >= kWaveCooldownMs) waveCooldown = false;

    // 16% forward, 8% back, 18% sideways, 14% diagonal, 4% rest, 40% wave.
    // Always open with a lean so even a short response has a distinct gesture.
    const unsigned choice = random() % (first ? 56 : waveCooldown ? 60 : 100);
    if (choice >= 60) {
        hand = choice < 80 ? 1 : 0;
        const auto& support = kBodyPoses[static_cast<size_t>(MotionAction::WaveHand) - kFirstPose];
        for (int i = 0; i < 4; ++i) {
            // Mirror the support pose before applying per-servo directions.
            to[i] = neutral + kSplaySign[i] * support.splay[hand == 1 ? i : (i ^ 1)];
        }
        // Widen the arc downwards while preserving the 52-degree peak.
        amplitude = 9.0f + (random() % 151) * 0.01f + 0.5f * intensity;
        periodMs = 430 + random() % 131;
        cycles = (random() % 3 == 0) ? 1 : 2;
        durationMs = transitionMs + kLiftMs + cycles * periodMs + kLandMs + 100;
        return;
    }

    // Limit the maximum corner rise to 3.3 mm in every direction. This keeps
    // even the longest leg on the outward branch of the four-foot geometry.
    const float riseMm = 2.0f + (random() % 1001) * 0.001f + 0.3f * intensity;
    float front = 0, right = 0;
    if (choice < 24) front = choice < 16 ? riseMm : -riseMm;
    else if (choice < 42) right = (random() % 2) ? riseMm : -riseMm;
    else if (choice < 56) {
        front = (random() % 2) ? 0.5f * riseMm : -0.5f * riseMm;
        right = (random() % 2) ? 0.5f * riseMm : -0.5f * riseMm;
    }
    tiltAngles(neutral, front, right, to);
}

void MotionController::TalkingMotion::render(uint32_t nowMs, float intensity, float neutral,
                                            const float current[4], float target[4]) {
    // If another request arrives mid-landing, let blendOut finish planting the
    // foot before the opening lean can move the three supporting legs.
    if (releasing && hand >= 0) return;
    if (nowMs - startMs >= durationMs) {
        choose(nowMs, intensity, durationMs == 0, neutral, current);
        releasing = false;
    }
    if (hand >= 0) {
        lastWaveMs = nowMs;
        waveCooldown = true;
    }

    const uint32_t elapsed = nowMs - startMs;
    const float mix = ease(elapsed, transitionMs);
    for (int i = 0; i < 4; ++i) target[i] = from[i] + (to[i] - from[i]) * mix;
    if (hand < 0 || elapsed <= transitionMs) return;

    // Keep all three supporting legs planted until the waving foot is down.
    const uint32_t t = elapsed - transitionMs;
    const float peak = kWaveCenterDeg + amplitude;
    float lift;
    if (t < kLiftMs) {
        lift = peak * ease(t, kLiftMs);
    } else if (t < kLiftMs + cycles * periodMs) {
        const float phase = (t - kLiftMs) * (6.2831853f / periodMs);
        lift = kWaveCenterDeg + amplitude * std::cos(phase);
    } else {
        lift = peak * (1.0f - ease(t - kLiftMs - cycles * periodMs, kLandMs));
    }
    target[hand] = neutral + kSplaySign[hand] * lift;
}

void MotionController::TalkingMotion::release(uint32_t nowMs, const float current[4]) {
    if (releasing) return;
    if (nowMs - startMs <= transitionMs) hand = -1;  // Still shifting weight.
    transitionMs = hand < 0 ? kReleaseMs : kReleaseMs - kLandMs;
    releasing = true;
    startMs = nowMs;
    std::copy_n(current, 4, from);
}

void MotionController::TalkingMotion::blendOut(uint32_t nowMs, float neutral, float target[4]) {
    const uint32_t t = nowMs - startMs;
    if (hand >= 0) {
        std::copy_n(from, 4, target);
        target[hand] += (neutral - from[hand]) * ease(t, kLandMs);
        if (t >= kLandMs) {
            from[hand] = neutral;
            hand = -1;
            startMs = nowMs;
        }
        return;
    }
    const float mix = ease(t, transitionMs);
    for (int i = 0; i < 4; ++i) target[i] = from[i] + (target[i] - from[i]) * mix;
    if (t >= transitionMs) releasing = false;
}

int MotionController::selectedSlot() const {
    for (int i = kPriorityCount - 1; i >= 0; --i) {
        if (slots_[i].active) return i;
    }
    return -1;
}

bool MotionController::isAtNeutral() const {
    if (!body_ || !body_->isReady() || hasReflexRequest() || activeAction_ != MotionAction::Neutral ||
        talking_.releasing) return false;
    const int chosen = selectedSlot();
    if (chosen >= 0 && slots_[chosen].action != MotionAction::Neutral) return false;
    for (uint8_t i = 0; i < body_->jointCount(); ++i) {
        if (body_->getJointAngle(i) != neutralDeg_) return false;
    }
    return true;
}

bool MotionController::isIdle() const {
    return activePriority_ == MotionPriority::Autonomous && audioAmplitude_ == 0.0f &&
           selectedSlot() <= static_cast<int>(MotionPriority::Autonomous) && isAtNeutral();
}

void MotionController::update(uint32_t nowMs) {
    const uint32_t elapsedMs = nowMs - lastUpdateMs_;
    if (elapsedMs < updateIntervalMs_) return;
    lastUpdateMs_ = nowMs;

    // Button poses have their own hold time. Drive and slider inputs use the watchdog.
    auto& manualSlot = slots_[static_cast<uint8_t>(MotionPriority::ManualControl)];
    const uint32_t timeoutMs = manualSlot.manualHoldMs ? manualSlot.manualHoldMs : manualTimeoutMs_;
    if (manualSlot.active && timeoutMs > 0 && (nowMs - manualSlot.updatedAtMs) >= timeoutMs) {
        manualSlot.active = false;
    }

    auto& conversation = slots_[static_cast<uint8_t>(MotionPriority::Conversation)];
    if (conversation.active && conversationDurationMs_ && nowMs - conversation.updatedAtMs >= conversationDurationMs_) {
        conversation.active = false;
    }

    if (isSmallGestureActive()) {
        const auto& slot = slots_[static_cast<uint8_t>(MotionPriority::Autonomous)];
        if (nowMs - slot.updatedAtMs >= kGestures[static_cast<size_t>(slot.gesture)].durationMs()) {
            cancelSmallGesture();
        }
    }

    const int chosen = selectedSlot();
    const auto priority = chosen < 0 ? MotionPriority::Autonomous : static_cast<MotionPriority>(chosen);
    const auto action = chosen < 0 ? MotionAction::Neutral : slots_[chosen].action;
    if (action != MotionAction::Move) crawl_.reset();
    // The adapter owns the last successful logical commands. A rejected write
    // must not advance the next ramp, including when a gesture is interrupted.
    float current[8];
    std::fill_n(current, 8, neutralDeg_);
    if (body_ && body_->isReady()) {
        const auto count = std::min<uint8_t>(body_->jointCount(), 8);
        for (uint8_t i = 0; i < count; ++i) current[i] = body_->getJointAngle(i);
    }
    const bool changed = action != activeAction_ || priority != activePriority_;
    if (changed) {
        // Only blend back to idle. Manual commands and reflexes take over immediately.
        if (action == MotionAction::Talking) {
            talking_.begin();
        } else if (activeAction_ == MotionAction::Talking && priority == MotionPriority::Autonomous &&
                   (action == MotionAction::Neutral || action == MotionAction::Wiggle)) {
            talking_.release(nowMs, current);
        } else {
            talking_.releasing = false;
        }
        if (action == MotionAction::Wiggle) wiggleStartMs_ = nowMs;
    }
    activePriority_ = priority;
    activeAction_ = action;
    if (chosen >= 0) applyAction(slots_[chosen], nowMs, elapsedMs, current);
    else if (talking_.releasing) applyAction(MotionRequest{}, nowMs, elapsedMs, current);
}

void MotionController::applyAction(const MotionRequest& req, uint32_t nowMs, uint32_t elapsedMs,
                                   const float current[8]) {
    if (!body_ || !body_->isReady()) return;

    float t = nowMs * 0.001f;
    const float lo = body_->minDeg(), hi = body_->maxDeg();
    if (!(lo <= hi)) return;
    // Limit the destination before ramping from the last accepted command.
    const auto nextAngle = [&](uint8_t i, float requested) {
        const float destination = std::clamp(requested, lo, hi);
        return std::clamp(destination, current[i] - maxStepDeg_, current[i] + maxStepDeg_);
    };
    const float c = std::clamp(neutralDeg_, lo, hi);
    float target[8] = {c, c, c, c, c, c, c, c};
    uint8_t count = 4;

    switch (req.action) {
        case MotionAction::Neutral: {
            float audioBump = audioAmplitude_ * 8.0f * std::sin(t * 10.0f);
            target[0] = c + audioBump;
            target[1] = c - audioBump;
            target[2] = c - audioBump;
            target[3] = c + audioBump;
            break;
        }
        case MotionAction::Move: {
            crawl_.setAngleLimits(lo, hi);
            crawl_.update(req.vx, req.omega, c, elapsedMs, maxStepDeg_, current, target);
            break;
        }
        case MotionAction::Crouch: {
            float offset = 35.0f * req.intensity;
            target[0] = c - offset;
            target[1] = c + offset;
            target[2] = c - offset;
            target[3] = c + offset;
            break;
        }
        case MotionAction::Wiggle: {
            // A shorter supporting leg lowers its corner. Rotate the desired
            // body slope clockwise (front -> right) over the splayed footprint.
            const bool single = activePriority_ == MotionPriority::Conversation && conversationDurationMs_;
            const uint32_t start = single ? req.updatedAtMs : wiggleStartMs_;
            const float phase = ((nowMs - start) % kWigglePeriodMs) * (6.2831853f / kWigglePeriodMs);
            const float slope = 0.018f + 0.032f * req.intensity + 0.006f * audioAmplitude_;
            // Convert slope to toe rise over the half-length and half-width.
            tiltAngles(c, 32.0f * slope * std::cos(phase), 44.0f * slope * std::sin(phase), target);
            break;
        }
        case MotionAction::SmallGesture: {
            const auto& plan = kGestures[static_cast<size_t>(req.gesture)];
            const uint32_t elapsed = nowMs - req.updatedAtMs;
            for (uint8_t i = 0; i < plan.legs; ++i) {
                if (elapsed < plan.delayMs[i]) continue;
                const uint32_t t = elapsed - plan.delayMs[i];
                if (t >= plan.strokeMs) continue;
                const float lift = ease(std::min(t, plan.strokeMs - t), plan.strokeMs / 2);
                const uint8_t leg = i ^ req.rightFirst;
                target[leg] = c + kSplaySign[leg] * plan.splay * lift;
            }
            break;
        }
        case MotionAction::Talking: {
            talking_.render(nowMs, req.intensity, c, current, target);
            break;
        }
        case MotionAction::Dance: {
            // Peak outward angles on each beat, in FL, FR, RL, RR order.
            constexpr float lift = 50.0f;  // Leaves 5 degrees inside the default servo limits.
            static constexpr float beats[][4] = {
                {28, -10, 28, -10}, {-10, 28, -10, 28},  // Sway left, right
                { 0, lift, 0,   0}, {  0, lift, 0,  0},  // Right front twice
                {28, -10, 28, -10}, {-10, 28, -10, 28},  // Sway left, right
                {lift, 0,  0,   0}, {lift, 0,   0,  0},  // Left front twice
            };
            constexpr uint32_t beatCount = sizeof(beats) / sizeof(beats[0]);
            // Rest at neutral for 200 ms between repetitions of the eight beats.
            static_assert(beatCount * kDanceBeatMs + 200 == kDancePeriodMs);
            const uint32_t elapsed = (nowMs - req.updatedAtMs) % kDancePeriodMs;
            const uint32_t beat = elapsed / kDanceBeatMs;
            if (beat < beatCount) {
                const float phase = (elapsed % kDanceBeatMs) * (6.2831853f / kDanceBeatMs);
                const float pulse = (0.5f - 0.5f * std::cos(phase)) * (0.35f + 0.65f * req.intensity);
                for (uint8_t i = 0; i < 4; ++i) {
                    target[i] = c + kSplaySign[i] * beats[beat][i] * pulse;
                }
            }
            break;
        }
        case MotionAction::Prone:
        case MotionAction::WaveHand:
        case MotionAction::TiltRight:
        case MotionAction::TiltLeft:
        case MotionAction::TiltForward:
        case MotionAction::TiltBackward: {
            const auto& pose = kBodyPoses[static_cast<size_t>(req.action) - kFirstPose];
            for (uint8_t i = 0; i < 4; ++i) {
                target[i] = c + kSplaySign[i] * pose.splay[i];
            }
            if (req.action == MotionAction::WaveHand) {
                // Shift onto the three supporting legs, lift the right front,
                // then wave through a 20-degree arc with the foot raised.
                const uint32_t elapsed = nowMs - req.updatedAtMs;
                const bool oneShot = activePriority_ == MotionPriority::Conversation && conversationDurationMs_;
                if (oneShot && elapsed >= kWaveLandStartMs) {
                    // Keep the supporting legs planted until the waving foot touches down.
                    const float phase = (elapsed - kWaveLandStartMs) * (3.1415927f / kWaveLiftMs);
                    target[1] = c + 26.0f * (1.0f + std::cos(phase));
                } else if (elapsed >= kWaveStartMs) {
                    const float phase = ((elapsed - kWaveStartMs) % kWavePeriodMs) * (6.2831853f / kWavePeriodMs);
                    target[1] = c + 42.0f + 10.0f * std::cos(phase);
                } else if (elapsed > kWaveSettleMs) {
                    const float phase = (elapsed - kWaveSettleMs) * (3.1415927f / kWaveLiftMs);
                    target[1] = c + 26.0f * (1.0f - std::cos(phase));
                }
            }
            break;
        }
        case MotionAction::Struggle: {
            float amp = 14.0f + 16.0f * req.intensity;
            float s1 = std::sin(t * 12.0f) * amp;
            float s2 = std::cos(t * 10.0f) * amp;
            target[0] = c + s1;
            target[1] = c - s2;
            target[2] = c - s1;
            target[3] = c + s2;
            break;
        }
        case MotionAction::DirectJoints: {
            count = req.directCount;
            std::copy_n(req.directAngles, count, target);
            break;
        }
    }

    if (talking_.releasing) talking_.blendOut(nowMs, c, target);

    const auto joints = std::min<uint8_t>(body_->jointCount(), 8);
    count = std::min(count, joints);
    for (uint8_t i = 0; i < count; ++i) target[i] = nextAngle(i, target[i]);
    if (count) body_->setJointAngles(target, count);
    if (req.extraJointMask) {
        for (uint8_t i = count; i < joints; ++i) {
            if (req.extraJointMask & (1u << i)) body_->setJointAngle(i, nextAngle(i, req.directAngles[i]));
        }
    }
}

}  // namespace yadokaribot
