#pragma once

#include "BodyAdapter.h"
#include "Defaults.h"
#include "LegTrim.h"

#include <Wire.h>
#include <cstdint>

namespace yadokaribot {

// M5Stack Unit 8Servos2-I2C (U222, Firmware V2.0, default addr 0x25)
// 4-leg servo layout: CH0=FL, CH1=FR, CH2=RL, CH3=RR
class Unit8Servos4LegAdapter : public BodyAdapter {
public:
    static constexpr uint8_t kLegCount = 4;

    explicit Unit8Servos4LegAdapter(TwoWire& wire = Wire,
                                    uint8_t i2cAddr = defaults::kServoI2cAddr,
                                    int sdaPin = -1,
                                    int sclPin = -1,
                                    uint32_t freqHz = defaults::kI2cFreqHz);

    void configure(uint8_t i2cAddr, int sdaPin, int sclPin, uint32_t freqHz = defaults::kI2cFreqHz);
    // The owner starts the supplied TwoWire before begin().
    void configureSharedBus(uint8_t i2cAddr, const bool inverted[kLegCount], float neutralDeg,
                            const LegTrim& trim = {});
    void setInverted(uint8_t jointId, bool inverted);
    void setInverted(const bool inverted[kLegCount]);
    // Startup uses the full trim. Live changes advance 1 degree per successful
    // four-leg neutral frame from setJointAngles(), never on a single supporting leg.
    bool setLegTrim(const LegTrim& trim);
    const LegTrim& legTrim() const { return trim_; }
    bool legTrimApplied() const { return isReady() && appliedTrim_ == trim_; }

    bool begin() override;
    const char* name() const override { return "Unit8Servos4Leg"; }
    bool isReady() const override { return ready_ && validAngleLimits(minDeg_, maxDeg_, neutralDeg_); }

    uint8_t jointCount() const override { return kLegCount; }
    void setJointAngle(uint8_t jointId, float deg) override;
    void setJointAngles(const float* degs, uint8_t count) override;
    // Last successfully sent logical angle, before trim and inversion. No position feedback.
    float getJointAngle(uint8_t jointId) const override;

private:
    static constexpr uint8_t kRegModeBase  = 0x00;  // 0x00..0x07: mode (3 = SERVO)
    static constexpr uint8_t kRegAngleBase = 0x50;  // 0x50..0x57: angle 0..180 deg (1 byte)
    static constexpr uint8_t kRegTim2Freq  = 0xD0;  // 0xD0..0xD1: TIM2 freq (CH0..3) 50Hz
    static constexpr uint8_t kModeServo    = 3;

    bool writeReg8(uint8_t reg, uint8_t val);
    bool writeReg16LE(uint8_t reg, uint16_t val);
    bool writeJointAngle(uint8_t jointId, float deg, int8_t trim);

    TwoWire* wire_;
    uint8_t i2cAddr_;
    int sdaPin_;
    int sclPin_;
    uint32_t freqHz_;
    float neutralDeg_ = defaults::kServoNeutralDeg;
    bool ready_ = false;
    float angles_[kLegCount];
    bool inverted_[kLegCount] = {false, false, false, false};
    LegTrim trim_{};
    LegTrim appliedTrim_{};
};

}  // namespace yadokaribot
