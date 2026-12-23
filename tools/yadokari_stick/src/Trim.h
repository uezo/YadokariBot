#pragma once

#include "TrimReport.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace stick {

// The reported values belong to the robot. Only the selected leg has a
// local draft, and only a click sends it. Saving all four is a separate action.
class Trim {
public:
    enum class State { Loading, Ready, Waiting, Missing };
    enum Action { FrontLeft, FrontRight, RearLeft, RearRight, Save, Undo, Neutral, Get, Count };

    State state() const { return state_; }
    char status() const { return last_.status; }
    bool known() const { return status() && status() != 'U' && status() != 'I'; }
    int value(int leg) const { return last_.values[leg]; }
    int leg() const { return leg_; }
    int actual() const { return value(leg_); }
    int draft() const { return draft_; }
    bool changed() const { return known() && draft_ != actual(); }
    bool applied() const { return applied_; }

    bool enabled(int action) const {
        if (state_ != State::Ready) return false;
        if (action == Save || action == Undo) return status() != 'S';
        return true;
    }

    void edit(int index) {
        leg_ = index;
        discard();
    }
    void discard() {
        draft_ = actual();
        applied_ = false;
    }
    void adjust(int direction) {
        if (state_ != State::Ready) return;
        draft_ = std::clamp(draft_ + direction, -15, 15);
        applied_ = false;
    }

    const char* poll(uint32_t now) {
        if (state_ == State::Loading) return request(now, Get);
        if (state_ != State::Waiting) return nullptr;
        const uint32_t elapsed = now - since_;
        // N has no trim reply. Refresh once after the return to neutral.
        if (pending_ == Neutral && elapsed >= 400) return request(now, Get);
        if (elapsed >= 3000) writeFailed();
        return nullptr;
    }

    void writeFailed() {
        // A lost acknowledgement is ambiguous. Re-read, never replay a write.
        state_ = State::Missing;
        last_ = {};
        discard();
    }

    bool report(const TrimReport& incoming) {
        if (state_ == State::Loading) return false;
        const bool waiting = state_ == State::Waiting;
        if (incoming.usb && waiting) return false;
        // A USB update for a different leg needn't discard an in-progress edit.
        const bool keepDraft = !waiting && changed() && incoming.values[leg_] == actual();
        applied_ = waiting && pending_ == leg_ && incoming.values[leg_] == draft_ &&
                   (incoming.status == 'S' || incoming.status == 'D');
        last_ = incoming;
        state_ = known() ? State::Ready : State::Missing;
        if (!keepDraft || !known()) draft_ = actual();
        return true;
    }

    const char* confirm(uint32_t now, int action) {
        if (state_ == State::Missing) return request(now, Get);
        if (!enabled(action)) return nullptr;
        if (action < Save && (action != leg_ || !changed())) return nullptr;
        return request(now, action);
    }

private:
    const char* request(uint32_t now, int action) {
        static constexpr const char* legs[] = {"FL", "FR", "RL", "RR"};
        pending_ = action;
        since_ = now;
        state_ = State::Waiting;
        applied_ = false;
        switch (action) {
            case Neutral: return "N";
            case Save: return "TRIM SAVE";
            case Undo: return "TRIM UNDO";
            case Get: return "TRIM GET";
            default:
                std::snprintf(command_, sizeof command_, "TRIM %s %d", legs[leg_], draft_);
                return command_;
        }
    }

    State state_ = State::Loading;
    TrimReport last_{};
    uint32_t since_ = 0;
    int leg_ = 0, draft_ = 0, pending_ = Get;
    bool applied_ = false;
    char command_[16]{};
};

}  // namespace stick
