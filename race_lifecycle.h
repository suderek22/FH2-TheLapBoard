#pragma once

namespace lapboard {

class RaceLifecycle {
public:
    void Setup(bool target) {
        target_ = target;
        inRace_ = false;
        phase_ = Phase::Idle;
    }
    void EnterRace() { inRace_ = target_; }
    bool Start() {
        phase_ = target_ && inRace_ ? Phase::Recording : Phase::Idle;
        return Recording();
    }
    bool AwaitResult() {
        if (!Recording()) return false;
        phase_ = Phase::AwaitingResult;
        return true;
    }
    void AbortRun() { phase_ = Phase::Idle; }
    void LeaveWorld() { Setup(false); }
    bool Recording() const { return phase_ == Phase::Recording; }
    bool AwaitingResult() const { return phase_ == Phase::AwaitingResult; }
    bool Active() const { return Recording() || AwaitingResult(); }

private:
    enum class Phase { Idle, Recording, AwaitingResult };
    bool target_ = false;
    bool inRace_ = false;
    Phase phase_ = Phase::Idle;
};

}
