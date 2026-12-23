#pragma once

#include <cstdint>

namespace yadokaribot {

// One beat transfers the load onto three legs and then returns the fourth.
class CrawlGait {
public:
    CrawlGait();
    void setMinCycleMs(uint16_t walkMs, uint16_t turnMs);
    void setAngleLimits(float minDeg, float maxDeg);
    void reset();
    // Time between commanded landings of the same foot at constant input.
    uint32_t lastCycleMs() const { return lastCycleMs_; }
    void update(float vx, float omega, float neutralDeg, uint32_t elapsedMs,
                float maxStepDeg, const float current[4], float target[4]);

private:
    struct Segment {
        int total = 0;
        int longest = 0;
        void add(int degrees);
        int frames(int jointLimit, int totalLimit) const;
    };
    struct Beat {
        int frames;
        int minCycleFrames;
    };

    void clearCycleMeasurement();
    void planBeat(float vx, float omega, float neutralDeg);
    void beginSegment(const float current[4]);
    void updateTiming(float speed, int jointLimit);
    bool swingPending() const;
    bool advance(const float current[4], float target[4], float maxStepDeg, int totalLimit);

    int minWalkFrames_ = 0;
    int minTurnFrames_ = 0;
    float minDeg_ = 0.0f;
    float maxDeg_ = 180.0f;

    // Even segments transfer weight, odd segments return the moving foot.
    Segment segments_[8]{};
    int segment_ = -1;
    int swingLeg_ = 0;
    bool pivot_ = false;
    int settleFrames_ = 0;
    int settledFrames_ = 0;
    Beat previousBeats_[3] = {};
    int elapsedBeatFrames_ = 0;
    int minBeatFrames_ = 0;
    int cycleFrames_ = 0;
    float swingEndDeg_ = 0;
    int stepLimit_ = 0;
    float to_[4] = {};
    int distance_[4] = {};
    float frame_ = 0;  // Preserve fractional progress when the duration changes.
    int frames_ = 0;
    bool segmentDone_ = false;
    uint32_t pendingMs_ = 0;

    float lastVx_ = 0, lastOmega_ = 0;
    int referenceLeg_ = -1;
    uint32_t cycleElapsedMs_ = 0;
    uint32_t lastCycleMs_ = 0;
};

}  // namespace yadokaribot
