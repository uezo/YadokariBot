// c++ -std=c++17 -Itests/host/microphone -Isrc tests/posture_monitor_test.cpp src/PostureMonitor.cpp -o /tmp/posture_monitor_test
#include "PostureMonitor.h"
#include <M5Unified.h>

#include <cassert>

using namespace yadokaribot;

static void testSuddenLift() {
    auto& imu = M5.Imu;
    imu = {};
    PostureMonitor monitor;
    assert(monitor.begin());
    monitor.onEvent([](PostureEvent) { assert(false); });
    uint32_t now = UINT32_MAX - 450;
    auto sample = [&](float g, bool motor = false) {
        // The sensor is tilted on the desk, so Z alone misses the lift.
        imu.data.accel = {0.8f * g, 0, 0.6f * g};
        monitor.update(now += 40, motor);
        assert(!monitor.isHeld());
        return monitor.justLifted();
    };
    auto rest = [&] {
        for (int i = 0; i < 70; ++i) assert(!sample(1.016f));
    };
    for (int i = 0; i < 10; ++i) assert(!sample(1.016f));
    assert(!sample(1.15f));
    assert(sample(1.09f));  // 40 ms after the first rising sample, across millis wrap.
    monitor.update(now + 1);
    assert(!monitor.justLifted());
    for (int i = 0; i < 10; ++i) assert(!sample(1.15f));
    rest();
    // The logged pickup had a small dip as the user grasped the shell.
    assert(!sample(0.946f));
    assert(!sample(0.981f));
    assert(!sample(1.171f));
    assert(sample(1.104f));
    rest();
    assert(!sample(1.2f));  // Isolated knock.
    assert(!sample(1.016f));
    rest();
    assert(!sample(0.89f));  // Downward motion and rebound.
    assert(!sample(1.20f));
    assert(!sample(1.18f));
    rest();
    assert(!sample(1.05f));  // Gentle lift.
    assert(!sample(1.04f));
    assert(!sample(1.16f, true));  // Motor and settling period.
    assert(!sample(1.16f));
    assert(!sample(1.16f));
    rest();
    assert(!sample(1.15f));
    now += 120;
    assert(!sample(1.15f));  // A stale sample cannot complete the pair.
}

static void testHandMotion() {
    auto& imu = M5.Imu;
    imu = {};
    PostureMonitor monitor;
    assert(monitor.begin());
    monitor.onEvent([](PostureEvent) { assert(false); });  // A hand estimate never requests a reflex.
    uint32_t now = UINT32_MAX - 500;
    auto tick = [&](bool self = false) { monitor.update(now += 40, self); };
    auto lift = [&] {
        imu.data = {{0, 0, 1.12f}, {0, 16, 0}};
        tick();
        tick();
    };
    auto sway = [&](int n, bool self = false) {
        while (n--) {
            const float sign = n % 2 ? -1 : 1;
            imu.data = {{sign * 0.012f, 0, 1}, {0, sign * 1.5f, 0}};
            tick(self);
        }
    };
    auto held = [&] {
        imu.data = {};
        for (int i = 0; i < 6; ++i) tick();
        lift();
        sway(10);
        assert(!monitor.isHeld());
        sway(15);
        assert(monitor.isHeld() && monitor.hasRecentHandMotion());
    };

    // Motion without a pickup, a bump, table vibration and constant gyro bias.
    sway(25);
    assert(!monitor.isHeld());
    lift();
    for (int i = 0; i < 60; ++i) {
        imu.data = {{0, 0, i % 2 ? 1.02f : 0.98f}, {0, 3, 0}};
        tick();
        assert(!monitor.isHeld());
    }
    sway(50, true);
    sway(40);
    assert(!monitor.isHeld());

    held();
    monitor.update(now + 1, true);  // Block a repeat even between IMU samples.
    assert(monitor.isHeld() && !monitor.hasRecentHandMotion());
    sway(50, true);
    sway(12);  // The first 480 ms are still motor settling time.
    sway(10);
    assert(monitor.isHeld() && !monitor.hasRecentHandMotion());
    sway(7);
    assert(monitor.hasRecentHandMotion());
    imu.data.accel.z = 1.12f;  // A placement can interrupt a window before it closes.
    tick();
    assert(monitor.isHeld() && !monitor.hasRecentHandMotion());
    imu.data = {};
    for (int i = 0; i < 12; ++i) tick();
    assert(monitor.isHeld() && !monitor.hasRecentHandMotion());
    for (int i = 0; i < 46; ++i) tick();
    assert(monitor.isHeld());  // A pause longer than the old 1.6 s timeout.
    for (int i = 0; i < 30; ++i) tick();
    assert(!monitor.isHeld());

    held();
    // Sustained changes of grip keep the hold but never authorize a gesture.
    for (int i = 0; i < 120; ++i) {
        imu.data = {{i % 2 ? 0.16f : 0, 0, 1}, {0, 16, 0}};
        tick();
        assert(monitor.isHeld() && !monitor.hasRecentHandMotion() && !monitor.justLifted());
    }
    // A short burst of sway every second is enough for an existing hold.
    for (int i = 0; i < 5; ++i) {
        sway(5);
        imu.data = {};
        for (int j = 0; j < 20; ++j) tick();
        assert(monitor.isHeld() && !monitor.hasRecentHandMotion());
    }
    sway(20);
    assert(monitor.hasRecentHandMotion());
    imu.data.accel = {-0.081f, -0.127f, 1.469f};  // Re-grip recorded on the robot.
    tick();
    assert(monitor.impactDetected() && monitor.isHeld() && !monitor.hasRecentHandMotion());
    sway(10);
    assert(!monitor.impactDetected() && monitor.isHeld() && !monitor.hasRecentHandMotion());
    sway(8);
    assert(monitor.hasRecentHandMotion());
    sway(145, true);
    assert(!monitor.isHeld() && !monitor.hasRecentHandMotion());
    sway(15);
    held();
    imu.data.accel.z = -1;
    tick(true);
    assert(!monitor.isHeld() && !monitor.isFlipped());  // No wait for the full flip hysteresis.
    sway(15);
    held();
    imu.mask = TestImu::sensor_mask_gyro;
    imu.data = {{0, 0, -1}, {0, 0, 50}};
    tick();
    tick();
    assert(monitor.az() == 1 && monitor.gyroZDeg() == 3);
    imu.mask = TestImu::sensor_mask_mag;
    for (int i = 0; i < 4; ++i) tick(true);
    assert(!monitor.isHeld() && monitor.gyroZDeg() == 3);

    imu.mask = TestImu::sensor_mask_accel | TestImu::sensor_mask_gyro;
    imu.data = {};
    for (int i = 0; i < 14; ++i) tick();  // Allow motor settling to expire.
    held();
    imu.mask = TestImu::sensor_mask_accel;
    imu.data.accel.z = 1.6f;
    tick(true);
    assert(monitor.impactDetected() && monitor.isHeld() && !monitor.hasRecentHandMotion());
    for (int i = 0; i < 4; ++i) tick();
    assert(!monitor.isHeld());  // No fresh accelerometer/gyroscope pairs for 200 ms.
}

int main() {
    testSuddenLift();
    testHandMotion();
    M5.Imu = {};
    static PostureMonitor monitor;
    static int flips = 0, returns = 0, shakes = 0;
    monitor.onEvent([](PostureEvent event) {
        assert(event == PostureEvent::Flipped && monitor.isFlipped());
        ++flips;
    });
    monitor.configure(-0.6f, 0.45f, 80, 2.2f);
    assert(monitor.begin());

    // A held posture emits once. A later registration replaces the first.
    M5.Imu.data.accel.z = -1;
    monitor.update(40, true);
    monitor.update(80, true);
    assert(!flips);
    monitor.update(120, true);
    monitor.update(160, true);
    assert(flips == 1);
    monitor.onEvent([](PostureEvent event) {
        assert(event == PostureEvent::Upright && !monitor.isFlipped());
        ++returns;
        monitor.onEvent(nullptr);
    });
    M5.Imu.data.accel.z = 1;
    monitor.update(200);
    monitor.update(280);
    assert(returns == 1);

    // Clearing a callback leaves detection and simulation active.
    monitor.simulateEvent(PostureEvent::Flipped);
    assert(monitor.isFlipped());
    monitor.simulateEvent(PostureEvent::Landed);
    assert(!monitor.isFlipped());
    monitor.onEvent([](PostureEvent event) {
        assert(event == PostureEvent::Shaken);
        ++shakes;
    });
    M5.Imu.data.accel.x = 3;
    monitor.update(1600, true);
    monitor.update(1640, true);
    assert(shakes == 1);

    // A monitor without an IMU can still dispatch simulated events.
    M5.Imu.enabled = false;
    assert(!monitor.begin());
    monitor.update(4000);
    monitor.simulateEvent(PostureEvent::Shaken);
    assert(shakes == 2 && flips == 1 && returns == 1);
}
