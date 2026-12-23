#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace stick {

// A single zero byte means muted. An empty characteristic means unavailable.
constexpr int decodeVolume(const uint8_t* data, size_t size) {
    return data && size == 1 && *data <= 100 ? *data : -1;
}

class Volume {
public:
    enum class State { Loading, Ready, Checking, Applied, Missing, Mismatch, Failed };
    State state() const { return state_; }
    int actual() const { return actual_; }
    int value() const { return value_; }
    bool changed() const { return value_ != actual_; }
    bool editable() const { return actual_ >= 0 && state_ != State::Checking; }

    // VOL is applied asynchronously and the characteristic only supports reads.
    // Poll only on this screen, never while the user is editing a draft.
    bool needsRead(uint32_t now) const {
        if (state_ == State::Loading) return true;
        if (state_ == State::Checking) return now - lastRead_ >= 250;
        return !changed() && now - lastRead_ >= 2000;
    }

    void report(uint32_t now, int percent) {
        lastRead_ = now;
        const bool checking = state_ == State::Checking;
        if (checking && percent != value_ && now - sentAt_ < 1500) return;
        if (percent < 0 || percent > 100) {
            state_ = State::Missing;
            actual_ = value_ = -1;
            return;
        }
        state_ = !checking ? State::Ready :
                 percent == value_ ? State::Applied : State::Mismatch;
        actual_ = value_ = percent;
    }

    void adjust(int direction) {
        if (!editable()) return;
        value_ = std::clamp(value_ + direction * 5, 0, 100);
        state_ = State::Ready;
    }

    const char* confirm(uint32_t now) {
        if (!editable() || !changed()) return nullptr;
        std::snprintf(command_, sizeof command_, "VOL %d", value_);
        state_ = State::Checking;
        sentAt_ = lastRead_ = now;
        return command_;
    }

    void writeFailed(uint32_t now) {
        // A missing acknowledgement is ambiguous. Re-read, never replay the write.
        actual_ = value_ = -1;
        state_ = State::Failed;
        lastRead_ = now;
    }

private:
    State state_ = State::Loading;
    int actual_ = -1, value_ = -1;
    uint32_t sentAt_ = 0, lastRead_ = 0;
    char command_[8]{};
};
}  // namespace stick
