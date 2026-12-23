#include "Unit8Servos4LegAdapter.h"

#include <Arduino.h>
#include <algorithm>
#include <cmath>

namespace yadokaribot {

Unit8Servos4LegAdapter::Unit8Servos4LegAdapter(TwoWire& wire,
                                               uint8_t i2cAddr,
                                               int sdaPin,
                                               int sclPin,
                                               uint32_t freqHz)
    : wire_(&wire), i2cAddr_(i2cAddr), sdaPin_(sdaPin), sclPin_(sclPin), freqHz_(freqHz) {
    std::fill_n(angles_, kLegCount, neutralDeg_);
}

void Unit8Servos4LegAdapter::configure(uint8_t i2cAddr, int sdaPin, int sclPin, uint32_t freqHz) {
    ready_ = false;
    i2cAddr_ = i2cAddr;
    sdaPin_ = sdaPin;
    sclPin_ = sclPin;
    freqHz_ = freqHz;
}

void Unit8Servos4LegAdapter::configureSharedBus(uint8_t i2cAddr, const bool inverted[kLegCount], float neutralDeg,
                                              const LegTrim& trim) {
    configure(i2cAddr, -1, -1);
    setInverted(inverted);
    neutralDeg_ = neutralDeg;
    trim_ = trim;
}

bool Unit8Servos4LegAdapter::setLegTrim(const LegTrim& trim) {
    if (!validLegTrim(trim)) return false;
    trim_ = trim;
    return true;
}

void Unit8Servos4LegAdapter::setInverted(uint8_t jointId, bool inverted) {
    if (jointId >= kLegCount) return;
    inverted_[jointId] = inverted;
}

void Unit8Servos4LegAdapter::setInverted(const bool inverted[kLegCount]) {
    if (!inverted) return;
    for (uint8_t i = 0; i < kLegCount; ++i) {
        inverted_[i] = inverted[i];
    }
}

bool Unit8Servos4LegAdapter::writeReg8(uint8_t reg, uint8_t val) {
    wire_->beginTransmission(i2cAddr_);
    const bool queued = wire_->write(reg) == 1 && wire_->write(val) == 1;
    return wire_->endTransmission() == 0 && queued;
}

bool Unit8Servos4LegAdapter::writeReg16LE(uint8_t reg, uint16_t val) {
    wire_->beginTransmission(i2cAddr_);
    const bool queued = wire_->write(reg) == 1 && wire_->write(val & 0xFF) == 1 &&
                        wire_->write(val >> 8) == 1;
    return wire_->endTransmission() == 0 && queued;
}

bool Unit8Servos4LegAdapter::begin() {
    ready_ = false;
    if (!validAngleLimits(minDeg_, maxDeg_, neutralDeg_) || !validLegTrim(trim_)) return false;
    if (sdaPin_ >= 0 && sclPin_ >= 0 && !wire_->begin(sdaPin_, sclPin_, freqHz_)) return false;

    wire_->beginTransmission(i2cAddr_);
    if (wire_->endTransmission() != 0) return false;

    if (!writeReg16LE(kRegTim2Freq, 50)) return false;
    delay(5);
    for (uint8_t ch = 0; ch < kLegCount; ++ch) {
        if (!writeReg8(kRegModeBase + ch, kModeServo)) return false;
        delay(5);
        if (!writeJointAngle(ch, neutralDeg_, trim_[ch])) return false;
    }
    ready_ = true;
    return true;
}

void Unit8Servos4LegAdapter::setJointAngle(uint8_t jointId, float deg) {
    if (!isReady() || jointId >= kLegCount || !std::isfinite(deg)) return;
    // A missed command leaves the last successful angle intact. Keep accepting new commands.
    writeJointAngle(jointId, deg, appliedTrim_[jointId]);
}

void Unit8Servos4LegAdapter::setJointAngles(const float* degs, uint8_t count) {
    if (!degs || !isReady()) return;
    const auto neutral = [this](float angle) { return angle == neutralDeg_; };
    if (trim_ != appliedTrim_ && count >= kLegCount &&
        std::all_of(degs, degs + kLegCount, neutral) && std::all_of(angles_, angles_ + kLegCount, neutral)) {
        for (uint8_t i = 0; i < kLegCount; ++i) {
            const int step = std::clamp(trim_[i] - appliedTrim_[i], -1, 1);
            writeJointAngle(i, neutralDeg_, appliedTrim_[i] + step);
        }
        return;
    }
    BodyAdapter::setJointAngles(degs, count);
}

bool Unit8Servos4LegAdapter::writeJointAngle(uint8_t jointId, float deg, int8_t trim) {
    const float clamped = clampDeg(deg);
    // Keep the motion planner in logical coordinates, including at the stops.
    const float corrected = clampDeg(clamped + kSplaySign[jointId] * trim);
    const float physicalDeg = inverted_[jointId] ? (180.0f - corrected) : corrected;
    if (!writeReg8(kRegAngleBase + jointId, static_cast<uint8_t>(physicalDeg + 0.5f))) return false;
    angles_[jointId] = clamped;
    appliedTrim_[jointId] = trim;
    return true;
}

float Unit8Servos4LegAdapter::getJointAngle(uint8_t jointId) const {
    if (jointId >= kLegCount) return neutralDeg_;
    return angles_[jointId];
}

}  // namespace yadokaribot
