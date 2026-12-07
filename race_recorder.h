#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace lapboard {

struct Position {
    float x;
    float y;
    float z;
};

struct Sample {
    std::uint64_t timeMs;
    float speedMps;
    Position position;
};

struct ModState {
    bool initializedKnown;
    bool initialized;
    bool usedKnown;
    bool used;
};

struct ModObservation {
    ModState nitro;
    ModState barrelRoll;
    bool nitroBlockRequested = false;
};

struct Lap {
    std::uint64_t timeMs = 0;
    std::array<Sample, 20> checkpoints = {};
    std::vector<Sample> line;
    bool nitroInitialized = false;
    bool nitroUsed = false;
    bool nitroUsedKnown = true;
    bool nitroBlockRequested = false;
    bool barrelRollInitialized = false;
    bool barrelRollUsed = false;
    bool barrelRollKnown = true;
};

enum class GateResult { Passed, AwaitingResult, Rejected };

class RaceRecorder {
public:
    bool Begin(int world, int raceTrack, int route, int event) {
        Reset();
        if (world != 10000 || raceTrack != 10075 || route != 5075 || event != 90750) return false;
        recording_ = true;
        return true;
    }

    bool BeginPreview(int world, int raceTrack, int route, int event) {
        Reset();
        if (world != 10000 || raceTrack <= 0 || route < 0 || event <= 0) return false;
        recording_ = true;
        return true;
    }

    void ObserveMods(const ModObservation& mods) {
        if (!recording_) return;
        if (!ValidModState(mods.nitro) || !ValidModState(mods.barrelRoll) ||
            mods.nitro.initialized != mods.nitroBlockRequested ||
            (lap_.nitroInitialized && !mods.nitro.initialized) ||
            (lap_.barrelRollInitialized && !mods.barrelRoll.initialized)) {
            valid_ = false;
        }
        observedMods_ = true;
        lap_.nitroInitialized = lap_.nitroInitialized || mods.nitro.initialized;
        lap_.nitroUsed = lap_.nitroUsed || mods.nitro.used;
        lap_.nitroUsedKnown = lap_.nitroUsedKnown && mods.nitro.usedKnown;
        lap_.nitroBlockRequested = lap_.nitroBlockRequested || mods.nitroBlockRequested;
        lap_.barrelRollInitialized = lap_.barrelRollInitialized || mods.barrelRoll.initialized;
        lap_.barrelRollUsed = lap_.barrelRollUsed || mods.barrelRoll.used;
        lap_.barrelRollKnown = lap_.barrelRollKnown && mods.barrelRoll.usedKnown;
    }

    bool SampleLine(const Sample& sample) {
        if (!recording_ || !ValidSample(sample) || sample.timeMs < lastSampleMs_) {
            valid_ = false;
            return false;
        }
        lastSampleMs_ = sample.timeMs;
        if (sample.timeMs >= nextLineSampleMs_) {
            const auto untilNext = 100 - sample.timeMs % 100;
            if (lap_.line.size() == maxLinePoints ||
                sample.timeMs > (std::numeric_limits<std::uint64_t>::max)() - untilNext) {
                valid_ = false;
                return false;
            }
            lap_.line.push_back(sample);
            nextLineSampleMs_ = sample.timeMs + untilNext;
        }
        return true;
    }

    bool Checkpoint(unsigned index, const Sample& sample) {
        if (!recording_ || awaitingResult_ || index != checkpointCount_ + 1 || index > lap_.checkpoints.size() ||
            !ValidSample(sample) || sample.timeMs <= lastCheckpointMs_) {
            valid_ = false;
            return false;
        }
        lap_.checkpoints[checkpointCount_++] = sample;
        lastCheckpointMs_ = sample.timeMs;
        return true;
    }

    GateResult NativeGate(unsigned rawIndex, const Sample& sample) {
        if (rawIndex < lap_.checkpoints.size()) {
            return Checkpoint(rawIndex + 1, sample) ? GateResult::Passed : GateResult::Rejected;
        }
        if (rawIndex == lap_.checkpoints.size() && recording_ && valid_ && !awaitingResult_ &&
            checkpointCount_ == lap_.checkpoints.size() && ValidSample(sample) &&
            sample.timeMs > lastCheckpointMs_ && sample.timeMs >= lastSampleMs_) {
            finishGateMs_ = sample.timeMs;
            awaitingResult_ = true;
            return GateResult::AwaitingResult;
        }
        valid_ = false;
        return GateResult::Rejected;
    }

    bool Finish(std::uint64_t timeMs, Lap& output) {
        const bool ok = recording_ && awaitingResult_ && valid_ && observedMods_ &&
            timeMs >= finishGateMs_ && timeMs >= lastSampleMs_ &&
            !lap_.nitroUsed && !lap_.barrelRollUsed;
        if (ok) {
            lap_.timeMs = timeMs;
            output = std::move(lap_);
        }
        Reset();
        return ok;
    }

    void Reset() {
        lap_ = {};
        checkpointCount_ = 0;
        lastCheckpointMs_ = 0;
        finishGateMs_ = 0;
        lastSampleMs_ = 0;
        nextLineSampleMs_ = 0;
        recording_ = false;
        awaitingResult_ = false;
        valid_ = true;
        observedMods_ = false;
    }

private:
    static constexpr std::size_t maxLinePoints = 5000;
    static bool ValidModState(const ModState& state) {
        return state.initializedKnown && (state.usedKnown || !state.used) &&
            (state.initialized || (state.usedKnown && !state.used));
    }

    static bool ValidSample(const Sample& sample) {
        return std::isfinite(sample.speedMps) && sample.speedMps >= 0 &&
            std::isfinite(sample.position.x) && std::isfinite(sample.position.y) &&
            std::isfinite(sample.position.z);
    }

    Lap lap_;
    std::size_t checkpointCount_ = 0;
    std::uint64_t lastCheckpointMs_ = 0;
    std::uint64_t finishGateMs_ = 0;
    std::uint64_t lastSampleMs_ = 0;
    std::uint64_t nextLineSampleMs_ = 0;
    bool recording_ = false;
    bool awaitingResult_ = false;
    bool valid_ = true;
    bool observedMods_ = false;
};

}
