#include "CrawlGait.h"
#include "Defaults.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace yadokaribot {
namespace {

enum Leg { FL, FR, RL, RR };
constexpr Leg kWalkOrder[] = {RL, FL, RR, FR};
// Pass the load to a neighbour, never directly across a diagonal. The inner
// front foot can stay back while the inner rear foot makes its return.
constexpr Leg kRightOrder[] = {FL, FR, RR, RL};
constexpr Leg kLeftOrder[] = {FR, FL, RL, RR};
constexpr int kFrameMs = 20;
constexpr float kWalkSweepDeg = 22.0f;
constexpr float kPivotSweepDeg = 16.0f;
constexpr int kPivotSettleFrames = 2;  // 40 ms between transfer and return.
constexpr int kWalkStepDeg = 8;   // Sum across all four joints per frame.
constexpr int kTurnStepDeg = 10;

// Foot-forward degrees, in channel order. Each row holds the three supporting
// legs while the leg named by the row sweeps. Its diagonal entry is unused.
// On the 35-degree mounts these poses tilt the body away from the returning foot.
constexpr float kWalkSupport[4][4] = {
    {  0,   0,  12, -22},  // FL
    {  0,   0, -22,  12},  // FR
    {-12,  22,   0,   0},  // RL
    { 22, -12,   0,   0},  // RR
};

// Match the fore/aft support on the same side to the return endpoint.
// The opposite pair changes by 16 degrees during this handoff (4 <-> 20).
constexpr float kPivotSupport[4][4] = {
    { 0,  4,  kPivotSweepDeg, -20},  // FL
    { 4,  0, -20,  kPivotSweepDeg},  // FR
    {-kPivotSweepDeg, 20,  0, -4},   // RL
    {20, -kPivotSweepDeg, -4,  0},   // RR
};

int roundUp(int amount, int step) {
    return (amount + step - 1) / step;
}

// Interpolate one throttle curve in milliseconds. The middle of the stick
// retains the familiar cadence. A configured minimum only clips the fast end.
int requestedFrames(float speed) {
    constexpr int periods[] = {11040, 5440, 3520, 2520, 1000};  // 0, 25, 50, 75, 100%
    const float position = std::min(speed, 1.0f) * 4;
    const int i = std::min(static_cast<int>(position), 3);
    const float ms = periods[i] + (position - i) * (periods[i + 1] - periods[i]);
    return roundUp(std::lround(ms), kFrameMs);
}

// Count a final fractional degree as a full step so rounding to whole-degree
// servo commands cannot consume more than the planned budget.
int travel(float from, float to) {
    return static_cast<int>(std::ceil(std::fabs(to - from)));
}

}  // namespace

void CrawlGait::Segment::add(int degrees) {
    total += degrees;
    longest = std::max(longest, degrees);
}

int CrawlGait::Segment::frames(int jointLimit, int totalLimit) const {
    return std::max(roundUp(longest, jointLimit), roundUp(total, totalLimit));
}

CrawlGait::CrawlGait() {
    setMinCycleMs(defaults::kMinWalkCycleMs, defaults::kMinTurnCycleMs);
}

void CrawlGait::setAngleLimits(float minDeg, float maxDeg) {
    if (!(minDeg <= maxDeg) || (minDeg == minDeg_ && maxDeg == maxDeg_)) return;
    minDeg_ = minDeg;
    maxDeg_ = maxDeg;
    reset();
}

void CrawlGait::setMinCycleMs(uint16_t walkMs, uint16_t turnMs) {
    const int walk = roundUp(std::max<int>(1000, walkMs), kFrameMs);
    const int turn = roundUp(std::max<int>(1200, turnMs), kFrameMs);
    if (walk == minWalkFrames_ && turn == minTurnFrames_) return;
    minWalkFrames_ = walk;
    minTurnFrames_ = turn;
    cycleFrames_ = 0;
    clearCycleMeasurement();
}

void CrawlGait::clearCycleMeasurement() {
    referenceLeg_ = -1;
    cycleElapsedMs_ = 0;
    lastCycleMs_ = 0;
}

void CrawlGait::reset() {
    segment_ = -1;
    std::fill_n(previousBeats_, 3, Beat{});
    pendingMs_ = 0;
    clearCycleMeasurement();
}

void CrawlGait::planBeat(float vx, float omega, float neutral) {
    pivot_ = std::fabs(omega) > std::fabs(vx);
    const auto& order = !pivot_ ? kWalkOrder : (omega > 0 ? kRightOrder : kLeftOrder);
    const int direction = !pivot_ && vx < 0 ? -1 : 1;

    // Switch orders only after landing. Find the last physical leg in the
    // new order so a steering change cannot return that same leg twice.
    int index = direction > 0 ? 0 : 3;
    if (segment_ >= 0) {
        const int previous = std::find(std::begin(order), std::end(order), swingLeg_) - std::begin(order);
        index = (previous + direction + 4) % 4;
    }
    swingLeg_ = order[index];
    segment_ = 2 * index;
    elapsedBeatFrames_ = 0;

    // Plan all eight segments to share one cycle budget. A long loaded transfer
    // needs more frames than a single foot, even at the same stick position.
    // Blend both the return and support angles back to walking at the diagonal.
    const float pivotAmount = pivot_ ? 1.0f - std::fabs(vx / omega) : 0.0f;
    const float sweep = kWalkSweepDeg + (kPivotSweepDeg - kWalkSweepDeg) * pivotAmount;
    settleFrames_ = std::lround(kPivotSettleFrames * pivotAmount);
    settledFrames_ = 0;
    const float left = vx + omega, right = vx - omega;
    const float scale = sweep / std::fmax(std::fabs(left), std::fabs(right));
    float support[4][4], landing[4];
    for (int leg = 0; leg < 4; ++leg) {
        const bool leftLeg = leg == FL || leg == RL;
        const float stride = (leftLeg ? -left : right) * scale;
        for (int i = 0; i < 4; ++i) {
            const float walk = kWalkSupport[leg][i];
            const float forward = walk + (kPivotSupport[leg][i] - walk) * pivotAmount;
            const float angle = (i == FL || i == RL) ? -forward : forward;
            support[leg][i] = std::clamp(neutral + (i == leg ? -stride : angle), minDeg_, maxDeg_);
        }
        landing[leg] = std::clamp(neutral + stride, minDeg_, maxDeg_);
    }
    std::copy_n(support[swingLeg_], 4, to_);
    swingEndDeg_ = landing[swingLeg_];

    std::fill_n(segments_, 8, Segment{});
    for (int beat = 0; beat < 4; ++beat) {
        const int leg = order[beat];
        const int prev = order[(beat - direction + 4) % 4];
        for (int i = 0; i < 4; ++i) {
            const float start = i == prev ? landing[prev] : support[prev][i];
            segments_[2 * beat].add(travel(start, support[leg][i]));
        }
        segments_[2 * beat + 1].add(travel(support[leg][leg], landing[leg]));
    }
}

bool CrawlGait::swingPending() const {
    // A diagonal can leave the inside foot stationary.
    return segment_ % 2 == 0 && segments_[segment_ + 1].total > 0;
}

void CrawlGait::updateTiming(float speed, int jointLimit) {
    const int minFrames = pivot_ ? minTurnFrames_ : minWalkFrames_;
    const int cycle = std::max(minFrames, requestedFrames(speed));
    if (cycle == cycleFrames_) return;
    cycleFrames_ = cycle;

    // Choose the smallest shared step allowance that fits. If the joint or
    // combined limit is tighter, take longer. Never rush to make up lost time.
    const int limit = pivot_ ? kTurnStepDeg : kWalkStepDeg;
    int spare = 0;
    for (stepLimit_ = 1; stepLimit_ <= limit; ++stepLimit_) {
        // Reserve the four holds inside the requested cycle. At the
        // diagonal, where two returns can disappear, settleFrames_ is zero.
        int needed = 4 * settleFrames_;
        for (const auto& segment : segments_) needed += segment.frames(jointLimit, stepLimit_);
        spare = std::max(0, cycle - needed);
        if (needed <= cycle || stepLimit_ == limit) break;
    }
    const auto duration = [&](int segment) {
        const int extra = (segment + 1) * spare / 8 - segment * spare / 8;
        return segments_[segment].frames(jointLimit, stepLimit_) + extra;
    };
    // Steering can pick short beats from different plans. Every four beats
    // must still take at least the shortest applicable cycle in that window.
    int shortestCycle = minFrames, used = 0;
    for (const auto& beat : previousBeats_) {
        shortestCycle = std::min(shortestCycle, beat.minCycleFrames);
        used += beat.frames;
    }
    minBeatFrames_ = std::max(0, shortestCycle - used);
    int frames = duration(segment_);
    if (segment_ % 2 == 0) {
        const int swing = duration(segment_ + 1);
        frames = std::max(minBeatFrames_ - settleFrames_, frames + swing) - (swingPending() ? swing : 0);
    }
    // Keep the same point on the easing curve. Repeated stick changes must
    // neither restart the segment nor jump ahead by the time spent moving slowly.
    frames = std::max(1, frames);
    if (frames_ && frames_ != frames) frame_ = frame_ * frames / frames_;
    frames_ = frames;
}

void CrawlGait::beginSegment(const float current[4]) {
    segmentDone_ = false;
    cycleFrames_ = 0;
    frame_ = 0;
    frames_ = 0;
    for (int i = 0; i < 4; ++i) distance_[i] = travel(current[i], to_[i]);
}

bool CrawlGait::advance(const float current[4], float target[4], float maxStepDeg, int totalLimit) {
    frame_ = std::min(frame_ + 1, static_cast<float>(frames_));
    int remaining[4], total = 0, left = 0, moving = 0;
    for (int i = 0; i < 4; ++i) {
        remaining[i] = travel(current[i], to_[i]);
        total += distance_[i];
        left += remaining[i];
        if (remaining[i]) ++moving;
    }

    // Ease takeoff and landing where the step limit leaves room. Plan from
    // the last accepted angles, so a missed write only delays this segment.
    // During a single-foot return the joint limit can be tighter than the
    // combined limit. Reserve enough motion on the first frame to land on time.
    if (moving == 1) totalLimit = std::min(totalLimit, static_cast<int>(std::ceil(maxStepDeg)));
    const float t = frame_ / frames_;
    const int eased = std::lround(total * t * t * (3 - 2 * t));
    int remainingFrames = static_cast<int>(std::ceil(frames_ - frame_));
    // A speed change can shorten either segment. Respect the four-beat
    // minimum even when the transfer and return ran at different speeds.
    if (!swingPending()) remainingFrames = std::max(remainingFrames, minBeatFrames_ - elapsedBeatFrames_);
    const int through = remainingFrames == 0 ? total :
        std::min(total - 1, std::max(eased, total - remainingFrames * totalLimit));
    const int steps = std::min(totalLimit, through - (total - left));
    int moved[4] = {};
    for (int step = 0; step < steps; ++step) {
        // Assign the next degree to the joint furthest behind its share.
        int next = -1, largest = 0;
        for (int i = 0; i < 4; ++i) {
            if (!remaining[i] || moved[i] >= maxStepDeg) continue;
            const int deficit = remaining[i] * total - (left - 1) * distance_[i];
            if (next < 0 || deficit > largest) {
                next = i;
                largest = deficit;
            }
        }
        if (next < 0) break;
        ++moved[next];
        --remaining[next];
        --left;
    }
    bool reached = true;
    for (int i = 0; i < 4; ++i) {
        const float step = std::fmin(moved[i], maxStepDeg);
        target[i] = std::clamp(to_[i], current[i] - step, current[i] + step);
        if (target[i] != to_[i]) reached = false;
    }
    return reached && remainingFrames == 0;
}

void CrawlGait::update(float vx, float omega, float neutralDeg, uint32_t elapsedMs,
                       float maxStepDeg, const float current[4], float target[4]) {
    const float speed = std::fmax(std::fabs(vx), std::fabs(omega));
    if (!std::isfinite(vx) || !std::isfinite(omega) || speed < 0.05f) {
        reset();
        std::fill_n(target, 4, neutralDeg);
        return;
    }
    if (vx != lastVx_ || omega != lastOmega_) clearCycleMeasurement();
    lastVx_ = vx;
    lastOmega_ = omega;
    if (referenceLeg_ >= 0) cycleElapsedMs_ += elapsedMs;

    pendingMs_ += std::min<uint32_t>(elapsedMs, kFrameMs - pendingMs_);
    if (pendingMs_ < kFrameMs || !(maxStepDeg > 0)) {
        std::copy_n(current, 4, target);
        return;
    }
    pendingMs_ = 0;
    maxStepDeg = std::min(8.0f, maxStepDeg);
    if (segment_ < 0 || (segmentDone_ && std::equal(current, current + 4, to_))) {
        if (segment_ >= 0 && swingPending()) {
            // Count only complete support frames, after any missed writes
            // have been retried. A stop still resets the gait immediately.
            if (settledFrames_ < settleFrames_) {
                ++settledFrames_;
                ++elapsedBeatFrames_;
                std::copy_n(current, 4, target);
                return;
            }
            to_[swingLeg_] = swingEndDeg_;
            ++segment_;
        } else {
            planBeat(vx, omega, neutralDeg);
        }
        beginSegment(current);
    }
    if (!segmentDone_) {
        updateTiming(speed, std::max(1, static_cast<int>(maxStepDeg)));
        ++elapsedBeatFrames_;
    }
    const int limit = std::fabs(omega) > std::fabs(vx) ? kTurnStepDeg : kWalkStepDeg;
    if (!advance(current, target, maxStepDeg, std::min(stepLimit_, limit))) return;
    // Retry an unacknowledged destination without counting a second landing.
    if (segmentDone_) return;
    segmentDone_ = true;
    if (swingPending()) return;
    // Only a completed beat has a known duration when speed changes mid-step.
    previousBeats_[0] = previousBeats_[1];
    previousBeats_[1] = previousBeats_[2];
    previousBeats_[2] = {elapsedBeatFrames_, pivot_ ? minTurnFrames_ : minWalkFrames_};
    if (referenceLeg_ < 0) referenceLeg_ = swingLeg_;
    if (referenceLeg_ == swingLeg_) {
        lastCycleMs_ = cycleElapsedMs_;
        cycleElapsedMs_ = 0;
    }
}

}  // namespace yadokaribot
