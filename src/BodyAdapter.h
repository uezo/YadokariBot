#pragma once

#include "Defaults.h"

#include <cstdint>

namespace yadokaribot {

class BodyAdapter {
public:
    virtual ~BodyAdapter() = default;

    virtual bool begin() = 0;
    virtual void update() {}
    virtual const char* name() const = 0;
    virtual bool isReady() const = 0;

    virtual uint8_t jointCount() const = 0;
    virtual void setJointAngle(uint8_t jointId, float deg) = 0;
    // Last successfully commanded logical angle, before trim, inversion and rounding.
    virtual float getJointAngle(uint8_t jointId) const = 0;

    virtual void setJointAngles(const float* degs, uint8_t count) {
        if (!degs) return;
        uint8_t n = jointCount();
        if (count < n) n = count;
        for (uint8_t i = 0; i < n; ++i) {
            setJointAngle(i, degs[i]);
        }
    }

    // Inclusive bounds also reject non-finite values in any of the three fields.
    static constexpr bool validAngleLimits(float minDeg, float maxDeg, float neutralDeg) {
        return 0.0f <= minDeg && minDeg <= neutralDeg && neutralDeg <= maxDeg && maxDeg <= 180.0f;
    }

    virtual void setAngleLimits(float minDeg, float maxDeg) {
        minDeg_ = minDeg;
        maxDeg_ = maxDeg;
    }

    float minDeg() const { return minDeg_; }
    float maxDeg() const { return maxDeg_; }

protected:
    float clampDeg(float deg) const {
        if (deg < minDeg_) return minDeg_;
        if (deg > maxDeg_) return maxDeg_;
        return deg;
    }

    float minDeg_ = defaults::kServoMinDeg;
    float maxDeg_ = defaults::kServoMaxDeg;
};

}  // namespace yadokaribot
