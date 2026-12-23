// Host build: c++ -std=c++17 -Isrc tests/crawl_gait_test.cpp src/CrawlGait.cpp -o /tmp/crawl_gait_test
#include "CrawlGait.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using Pose = std::array<float, 4>;
enum Leg { FL, FR, RL, RR };
using Order = std::array<Leg, 4>;
constexpr int kLegCount = 4;
constexpr float kTolerance = 0.001f;
constexpr Pose neutral = {90, 90, 90, 90};

// Foot-forward angles of the three legs holding the CAD support plane.
constexpr Pose support[] = {{0, 0, 12, -22}, {0, 0, -22, 12},
                            {-12, 22, 0, 0}, {22, -12, 0, 0}};

constexpr Pose turnSupport[] = {{0, 4, 16, -20}, {4, 0, -20, 16},
                                {-16, 20, 0, -4}, {20, -16, -4, 0}};

struct Drive {
    float vx, omega;
    Order order;
    Pose swingFractions;
    float sweepDeg = 22;
    int settleFrames = 0;
};

constexpr Order forward = {RL, FL, RR, FR};
constexpr Order reverse = {FR, RR, FL, RL};
constexpr Drive straight{1, 0, forward, {1, 1, 1, 1}};
constexpr Drive back{-1, 0, reverse, {-1, -1, -1, -1}};
constexpr Drive right{0, 1, {FL, FR, RR, RL}, {1, -1, 1, -1}, 16, 2};
constexpr Drive left{0, -1, {FR, FL, RL, RR}, {-1, 1, -1, 1}, 16, 2};

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

bool hasSupport(const Pose& feet, int swing, const Drive& drive = straight) {
    const float blend = std::fabs(drive.vx) < std::fabs(drive.omega)
        ? 1.0f - std::fabs(drive.vx / drive.omega) : 0.0f;
    for (int i = 0; i < kLegCount; ++i) {
        const float expected = (1 - blend) * support[swing][i] + blend * turnSupport[swing][i];
        if (i != swing && std::fabs(feet[i] - expected) > kTolerance) return false;
    }
    return true;
}

struct Rig {
    yadokaribot::CrawlGait gait;
    Pose servos = neutral;
    float maxStep = 8;

    Rig() = default;
    Rig(uint16_t walkMs, uint16_t turnMs) { gait.setMinCycleMs(walkMs, turnMs); }

    Pose tick(float vx, float omega, uint32_t elapsedMs = 20) {
        Pose targets;
        gait.update(vx, omega, 90, elapsedMs, maxStep, servos.data(), targets.data());
        if (vx != 0 || omega != 0) {
            const int limit = std::fabs(omega) > std::fabs(vx) ? 10 : 8;
            float total = 0;
            int roundedTotal = 0;
            for (int i = 0; i < kLegCount; ++i) {
                const float step = std::fabs(targets[i] - servos[i]);
                const int rounded = std::abs(std::lround(targets[i]) - std::lround(servos[i]));
                require(std::fabs(targets[i] - 90) <= 22 + kTolerance, "walk exceeded the gait envelope");
                require(step <= maxStep + kTolerance && rounded <= std::ceil(maxStep), "servo exceeded its slew limit");
                total += step;
                roundedTotal += rounded;
            }
            // Check the continuous trajectory and the whole degrees sent to the servos.
            if (total > limit + kTolerance || roundedTotal > limit) {
                std::fprintf(stderr, "vx=%g omega=%g elapsed=%u ms total=%g rounded=%d limit=%d\n",
                             vx, omega, elapsedMs, total, roundedTotal, limit);
                require(false, "combined servo steps exceeded the gait limit");
            }
        }
        servos = targets;
        return {90 - servos[FL], servos[FR] - 90, 90 - servos[RL], servos[RR] - 90};
    }
};

// Observe two whole laps between landings of the same foot. Checking each
// segment also catches a changed leg order or a shortened stride after 2 s.
uint32_t measure(Rig rig, const Drive& drive, float speed = 1, uint32_t updateMs = 20) {
    const float vx = drive.vx * speed, omega = drive.omega * speed;
    uint32_t timeMs = 0, lastLandingMs = 0, period = 0;
    for (int beat = 0; beat <= 8; ++beat) {
        const Leg leg = drive.order[beat % 4];
        const float extent = drive.sweepDeg * drive.swingFractions[leg];
        int restMs = 0;
        bool sweeping = false, landed = false;
        float previous = -extent;
        for (int tick = 0; tick < 4000 && !landed; ++tick) {
            const Pose feet = rig.tick(vx, omega, updateMs);
            timeMs += updateMs;
            if (!sweeping) {
                for (int i = 0; i < kLegCount; ++i) {
                    if (beat && drive.swingFractions[i] == 0 && i == drive.order[(beat - 1) % 4]) continue;
                    if (!hasSupport(feet, i, drive) ||
                        std::fabs(feet[i] + drive.sweepDeg * drive.swingFractions[i]) > kTolerance) continue;
                    require(i == leg, "unexpected leg return order");
                    sweeping = true;
                    landed = extent == 0;  // A diagonal may leave one side stationary.
                    break;
                }
                continue;
            }
            require(hasSupport(feet, leg, drive), "a supporting foot moved during a return");
            if (restMs < drive.settleFrames * 20) {
                require(std::fabs(feet[leg] + extent) <= kTolerance, "foot moved before weight transfer settled");
                restMs += updateMs;
            }
            require(extent * (feet[leg] - previous) >= -kTolerance, "foot reversed before landing");
            landed = std::fabs(feet[leg] - extent) <= kTolerance;
            previous = feet[leg];
        }
        require(landed, "foot never completed its expected sweep");
        if (beat % 4 != 0) continue;
        if (beat == 0) {
            require(!rig.gait.lastCycleMs(), "reported a cycle before completing a lap");
        } else {
            const uint32_t elapsed = timeMs - lastLandingMs;
            if (rig.gait.lastCycleMs() != elapsed) {
                std::fprintf(stderr, "vx=%g omega=%g tick=%u ms measured=%u ms reported=%u ms\n",
                             vx, omega, updateMs, elapsed, rig.gait.lastCycleMs());
                require(false, "cycle telemetry disagrees with actual landings");
            }
            require(!period || elapsed == period, "cadence changed while holding the same input");
            period = elapsed;
        }
        lastLandingMs = timeMs;
    }
    return period;
}

void checkCadence(const Drive& drive) {
    const uint32_t full = drive.vx ? 1680 : 1720;
    require(measure({}, drive, 0.1f) > 3520, "slow input did not lengthen the stride period");
    require(measure({}, drive, 0.5f) == 3520, "half-speed cadence changed");
    require(measure({}, drive, 0.7f) == 2720, "70 percent cadence changed");
    const uint32_t high = measure({}, drive, 0.85f);
    require(high > full && high < 2720, "high-speed steering lost its throttle range");
    require(measure({}, drive) == full, "default full-speed cadence changed");
    require(measure({}, drive, 1, 10) == full, "sub-frame updates changed the cadence");
    require(measure({}, drive, 1, 23) > full, "late updates compressed the next steps");

    for (const auto& rig : {Rig{}, Rig{1000, 1200}}) {
        const uint32_t below = measure(rig, drive, 0.9799f);
        const uint32_t at = measure(rig, drive, 0.98f);
        const uint32_t above = measure(rig, drive, 0.9801f);
        require(below >= at && at >= above && above >= measure(rig, drive) && below - above <= 20,
                "speed jumped at 98 percent input");
    }
}

void checkConfiguredPeriods() {
    // Independently round each minimum up to a whole 20 ms update.
    for (uint16_t walk : {1000, 1041, 1680, 2501}) {
        for (uint16_t turn : {1200, 1281, 1720, 3201}) {
            const Rig rig(walk, turn);
            require(measure(rig, straight) == (walk + 19u) / 20 * 20, "wrong configured straight period");
            require(measure(rig, right) == (turn + 19u) / 20 * 20, "wrong configured pivot period");
        }
    }
    require(measure({1, 1}, back) == 1000, "reverse bypassed absolute walk minimum");
    require(measure({1, 1}, left) == 1200, "left turn bypassed absolute turn minimum");
    require(measure({65535, 65535}, straight) == 65540, "rounding the maximum period overflowed");
    require(measure({4001, 5001}, straight, 0.7f) >= 4020, "partial throttle bypassed walk minimum");
    require(measure({4001, 5001}, left, 0.5f) >= 5020, "partial throttle bypassed turn minimum");

    Rig limited(1000, 1200);
    limited.maxStep = 3;
    require(measure(limited, straight) > 1000, "straight ignored a tighter joint limit");
    require(measure(limited, right) > 1200, "pivot ignored a tighter joint limit");
}

void checkDiagonals() {
    // The inner legs have a shorter stride while the outer legs retain their full sweep.
    constexpr float inner = 0.65f / 1.35f;
    const Rig rig(2500, 3200);
    require(measure(rig, {1, 0.25f, forward, {1, .6f, 1, .6f}}) >= 2500,
            "curved motion bypassed walk minimum");
    require(measure(rig, {-1, 0.25f, reverse, {-.6f, -1, -.6f, -1}}) >= 2500,
            "reverse curve bypassed walk minimum");
    require(measure(rig, {-0.35f, 1, right.order, {inner, -1, inner, -1}, 18.1f, 1}) >= 3200,
            "steered pivot bypassed turn minimum");
    require(measure(rig, {0.35f, -1, left.order, {-inner, 1, -inner, 1}, 18.1f, 1}) >= 3200,
            "reverse pivot bypassed turn minimum");
    // Equal magnitudes use the sign of vx even when omega has the opposite sign.
    measure(rig, {-1, 1, reverse, {0, -1, 0, -1}});
    measure(rig, {1, -1, forward, {0, 1, 0, 1}});
    // Approaching the diagonal from a pivot must also approach the walking stride.
    constexpr float nearTie = 0.01f / 1.99f;
    measure(rig, {0.99f, 1, right.order, {1, -nearTie, 1, -nearTie}, 21.94f});
}

void checkThrottleChanges(const Drive& drive) {
    // One BLE stick sample lasts six 20 ms frames. Measure the actual first
    // landing since lastCycleMs() resets whenever the input changes.
    const Leg leg = drive.order[0];
    const float extent = drive.sweepDeg * drive.swingFractions[leg];
    auto firstLandingMs = [&](float initial, float held) {
        Rig rig;
        for (int ms = 20; ms <= 3000; ms += 20) {
            const float speed = ms <= 120 ? initial : held;
            const Pose feet = rig.tick(drive.vx * speed, drive.omega * speed);
            if (hasSupport(feet, leg, drive) && std::fabs(feet[leg] - extent) <= kTolerance) return ms;
        }
        require(false, "throttle change prevented the first landing");
        return 0;
    };
    const int direct = firstLandingMs(1, 1);
    require(direct <= 500, "full-speed start was delayed");
    require(firstLandingMs(0.1f, 1) <= direct + 160, "dragging to full speed retained the slow first beat");
    require(firstLandingMs(1, 0.1f) >= direct + 300, "slowing down did not affect the current beat");

    // Accelerate with a foot already in the air. Keep the other three planted.
    Rig rig;
    int liftedAt = 0;
    for (int ms = 20; ms <= 3000; ms += 20) {
        const float speed = liftedAt ? 1 : 0.1f;
        const Pose feet = rig.tick(drive.vx * speed, drive.omega * speed);
        if (!liftedAt) {
            if (hasSupport(feet, leg, drive) && std::fabs(feet[leg]) < std::fabs(extent) - 4) liftedAt = ms;
            continue;
        }
        require(hasSupport(feet, leg, drive), "accelerating disturbed a supporting leg");
        require(ms - liftedAt <= 300, "acceleration did not reach the returning leg");
        if (std::fabs(feet[leg] - extent) <= kTolerance) return;
    }
    require(false, "could not observe a complete return while accelerating");
}

void checkSteeringCycleLimit(float initialSpeed) {
    // Alternate straight and curved beats. The short portions of two valid
    // cycles must not combine into a cycle faster than the configured limit.
    Rig rig;
    uint32_t elapsed = 0;
    std::array<uint32_t, kLegCount> previous{};
    for (int beat = 0; beat <= 12; ++beat) {
        const int leg = forward[beat % 4];
        const float omega = beat % 2 ? -0.15f : 0.0f;
        const float extent = leg == FL ? 22 * 0.85f / 1.15f : 22;
        bool landed = false;
        for (int tick = 0; tick < 100 && !landed; ++tick) {
            const float speed = tick < 6 ? initialSpeed : 1;
            const Pose feet = rig.tick(speed, omega * speed);
            elapsed += 20;
            landed = hasSupport(feet, leg) && std::fabs(feet[leg] - extent) <= kTolerance;
        }
        require(landed, "changing steering prevented landing");
        if (previous[leg]) require(elapsed - previous[leg] >= 1680, "changing input bypassed the minimum cycle");
        previous[leg] = elapsed;
    }
}

void checkSteeringDuringReturn() {
    Rig start;
    bool midReturn = false;
    for (int tick = 0; tick < 50 && !midReturn; ++tick) {
        const Pose feet = start.tick(1, 0);
        midReturn = hasSupport(feet, RL) && feet[RL] > -18 && feet[RL] < 18;
    }
    require(midReturn, "could not locate the first returning leg");
    for (const auto& next : {std::array<float, 2>{-1, 0}, {0, 1}, {1, -0.25f}, {0.5f, 0}}) {
        Rig changed = start;
        bool landed = false;
        for (int tick = 0; tick < 50 && !landed; ++tick) {
            const Pose feet = changed.tick(next[0], next[1], tick == 0 ? 80 : 20);
            require(hasSupport(feet, RL), "steering a mid-return foot disturbed the three supports");
            landed = std::fabs(feet[RL] - 22) < kTolerance;
        }
        require(landed, "mid-return steering skipped the original landing");
    }
}

void checkPivotSettle(const Drive& drive) {
    Rig rig;
    const int leg = drive.order[0];
    const float extent = drive.sweepDeg * drive.swingFractions[leg];
    for (int tick = 0; tick < 50; ++tick) {
        const Pose previous = rig.servos;
        const Pose start = rig.tick(0, drive.omega);
        if (!hasSupport(start, leg, drive) || start[leg] != -extent) continue;

        // Losing the last transfer write must delay the start of the hold.
        rig.servos = previous;
        require(rig.tick(0, drive.omega) == start, "failed to retry the support pose");
        require(rig.tick(0, drive.omega) == start, "pivot skipped the first settling frame");
        Rig stopped = rig;
        stopped.tick(0, 0);
        require(stopped.servos == neutral, "settling delayed a stop");
        Rig fresh;
        for (int i = 0; i < 40; ++i) {
            require(stopped.tick(0, -drive.omega) == fresh.tick(0, -drive.omega),
                    "old settling time leaked into the next turn");
        }

        // Steering during the hold must finish the original, shorter swing.
        require(rig.tick(1, 0) == start, "steering skipped the second settling frame");
        for (int i = 0; i < 20; ++i) {
            const Pose feet = rig.tick(1, 0);
            require(hasSupport(feet, leg, drive), "steering moved a support during a pivot return");
            require(feet[leg] != -extent, "unexpected extra settling time at full speed");
            if (feet[leg] != extent) continue;
            // Resume walking after the leg that actually landed, even though
            // the same slot in the walking sequence names a different leg.
            const Leg next = leg == FL ? RR : RL;
            for (int j = 0; j < 40; ++j) {
                const Pose walk = rig.tick(1, 0);
                for (Leg foot : forward) {
                    if (!hasSupport(walk, foot) || walk[foot] != -22) continue;
                    require(foot == next, "switching from pivot to walk skipped a leg");
                    return;
                }
            }
            require(false, "missing transfer after switching to walk");
        }
        require(false, "steering changed the pivot landing");
    }
    require(false, "missing pivot support pose");
}

void checkPivotHandoff(const Drive& drive) {
    const Leg front = drive.omega > 0 ? FR : FL;
    const Leg rear = drive.omega > 0 ? RR : RL;
    for (float speed : {1.0f, 0.5f}) {
        Rig rig;
        bool holding = false;
        int transfers = 0;
        for (int tick = 0; tick < 500 && transfers < 2; ++tick) {
            const Pose feet = rig.tick(0, drive.omega * speed);
            if (!holding) {
                holding = hasSupport(feet, front, drive) && feet[front] == -drive.sweepDeg;
                continue;
            }
            require(feet[front] == -drive.sweepDeg, "inner front reversed before the rear foot landed");
            if (hasSupport(feet, rear, drive) && feet[rear] == -drive.sweepDeg) {
                ++transfers;
                holding = false;
            }
        }
        require(transfers == 2, "missing inner front to rear handoff");
    }
}

void checkCycleReset() {
    Rig measured;
    for (int i = 0; i < 200 && !measured.gait.lastCycleMs(); ++i) measured.tick(1, 0);
    require(measured.gait.lastCycleMs() == 1680, "missing initial cycle measurement");
    for (const auto& change : {std::array<float, 2>{-1, 0}, {1, 0.25f}, {0, 1}, {0.5f, 0}, {0, 0}}) {
        Rig changed = measured;
        changed.tick(change[0], change[1]);
        require(!changed.gait.lastCycleMs(), "retained a stale cycle after changing input");
    }
    Rig changed = measured;
    changed.gait.setMinCycleMs(2100, 2500);
    require(!changed.gait.lastCycleMs(), "retained a stale cycle after changing periods");
    measured.gait.reset();
    require(!measured.gait.lastCycleMs(), "reset left a completed cycle visible");
}

void checkRetriedLanding(const Drive& drive) {
    Rig rig;
    Pose previous = neutral;
    for (int tick = 0; tick < 200 && !rig.gait.lastCycleMs(); ++tick) {
        previous = rig.servos;
        rig.tick(drive.vx, drive.omega);
    }
    const uint32_t period = rig.gait.lastCycleMs();
    const Pose landing = rig.servos;
    require(period > 0 && landing != previous, "missing reference landing");

    // The last command was missed. Retry the same landing without counting a second lap.
    rig.servos = previous;
    rig.tick(drive.vx, drive.omega);
    require(rig.servos == landing, "missed write skipped the landing");
    require(rig.gait.lastCycleMs() == period, "retried landing counted as another lap");
    for (uint32_t elapsed = 0; elapsed < period; elapsed += 20) rig.tick(drive.vx, drive.omega);
    require(rig.servos == landing && rig.gait.lastCycleMs() == period + 20,
            "next measured lap did not include the retry delay");
}

void checkAngleLimits() {
    for (const auto& drive : {straight, back, right, left}) {
        Rig rig;
        rig.gait.setAngleLimits(80, 100);
        unsigned moved = 0;
        for (int i = 0; i < 300; ++i) {
            const Pose previous = rig.servos;
            rig.tick(drive.vx, drive.omega);
            for (int leg = 0; leg < kLegCount; ++leg) {
                const float angle = rig.servos[leg];
                require(angle >= 80 && angle <= 100, "joint exceeded configured limits");
                if (i >= 180 && angle != previous[leg]) moved |= 1u << leg;
            }
        }
        require(moved == 15, "shortened stride stalled a leg");
        require(rig.gait.lastCycleMs() >= (drive.vx ? 1680u : 1720u), "shortened stride bypassed the minimum period");
    }
}
}  // namespace

int main() {
    for (const auto& drive : {straight, back, right, left}) {
        checkCadence(drive);
        checkThrottleChanges(drive);
    }
    checkConfiguredPeriods();
    checkDiagonals();
    checkSteeringCycleLimit(1);
    checkSteeringCycleLimit(0.25f);
    checkSteeringDuringReturn();
    checkPivotSettle(right);
    checkPivotSettle(left);
    checkPivotHandoff(right);
    checkPivotHandoff(left);
    checkCycleReset();
    checkRetriedLanding(straight);
    checkRetriedLanding(right);
    checkAngleLimits();

    // Interleaved steering and delayed updates must still respect the angle and step limits.
    Rig delayed(1000, 1200);
    for (int i = 0; i < 500; ++i) {
        delayed.tick((i / 19) % 2 ? -0.85f : 1.0f, (i / 7) % 2 ? 1.0f : -0.3f,
                     i % 3 == 0 ? 750 : 20);
    }

    Rig interrupted;
    for (int i = 0; i < 31; ++i) interrupted.tick(1, 0);
    interrupted.tick(0, 0);
    require(interrupted.servos == neutral, "stop did not request neutral");
    Rig fresh;
    for (int i = 0; i < 100; ++i) {
        require(interrupted.tick(0, -1) == fresh.tick(0, -1), "restart resumed the old beat");
    }
}
