#pragma once

#include "nitro_block.h"
#include "race_recorder.h"

namespace lapboard {

struct RaceIdentity {
    int world;
    int track;
    int route;
    int event;
};

struct CompletedLap {
    std::uint64_t carId = 0;
    Lap lap;
};

enum class CaptureStart { Started, WrongEvent, ModsNotReady, NitroUnavailable };

class CaptureSession {
public:
    CaptureSession() = default;
    CaptureSession(const CaptureSession&) = delete;
    CaptureSession& operator=(const CaptureSession&) = delete;
    ~CaptureSession() { Abort(); }

    CaptureStart Begin(const RaceIdentity& identity, bool modsReady, bool nitroLoaded,
                       const void* nitroControl, const ModState& barrelRoll) {
        Abort();
        if (!recorder_.Begin(identity.world, identity.track, identity.route, identity.event))
            return CaptureStart::WrongEvent;
        const auto block = nitro_.Begin(modsReady, nitroLoaded, nitroControl);
        if (block != NitroBlockResult::BlockRequested && block != NitroBlockResult::NotInstalled) {
            Abort();
            return block == NitroBlockResult::ModsNotReady ? CaptureStart::ModsNotReady
                                                           : CaptureStart::NitroUnavailable;
        }
        nitroLoaded_ = nitroLoaded;
        state_ = State::Recording;
        ObserveMods(modsReady, nitroLoaded, barrelRoll);
        return CaptureStart::Started;
    }

    bool ObserveMods(bool modsReady, bool nitroLoaded, const ModState& barrelRoll) {
        if (state_ == State::Idle) return false;
        if (!modsReady || nitroLoaded != nitroLoaded_) {
            Abort();
            return false;
        }
        recorder_.ObserveMods({{true, nitroLoaded_, !nitroLoaded_, false},
                               barrelRoll, nitroLoaded_});
        return true;
    }

    GateResult Gate(unsigned rawIndex, std::uint64_t carId, const Sample& sample) {
        if (state_ != State::Recording || !carId ||
            (carId_ && carId_ != carId)) {
            Abort();
            return GateResult::Rejected;
        }
        const auto result = recorder_.NativeGate(rawIndex, sample);
        if (result == GateResult::Rejected) {
            Abort();
        } else {
            carId_ = carId;
            if (result == GateResult::AwaitingResult) state_ = State::AwaitingResult;
        }
        return result;
    }

    bool Finish(std::uint64_t officialTimeMs, CompletedLap& output) {
        Lap lap;
        const bool ok = state_ == State::AwaitingResult && carId_ &&
            recorder_.Finish(officialTimeMs, lap);
        if (ok) {
            output.carId = carId_;
            output.lap = std::move(lap);
        }
        Abort();
        return ok;
    }

    void Abort() {
        recorder_.Reset();
        nitro_.End();
        carId_ = 0;
        nitroLoaded_ = false;
        state_ = State::Idle;
    }

private:
    enum class State { Idle, Recording, AwaitingResult };
    NitroBlock nitro_;
    RaceRecorder recorder_;
    std::uint64_t carId_ = 0;
    bool nitroLoaded_ = false;
    State state_ = State::Idle;
};

}
