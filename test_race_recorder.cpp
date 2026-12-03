#include "race_recorder.h"
#include "lap_display.h"
#include <cassert>
#include <limits>

using namespace lapboard;

static Sample sample(std::uint64_t ms) { return {ms, 20, {1, 2, 3}}; }

static ModObservation mods(bool nitroKnown, bool nitroUsed, bool barrelKnown, bool barrelUsed) {
    return {{true, true, nitroKnown, nitroUsed}, {true, true, barrelKnown, barrelUsed}, true};
}

static void checkpoints(RaceRecorder& recorder) {
    for (unsigned i = 1; i <= 20; ++i) assert(recorder.Checkpoint(i, sample(i * 1000)));
}

static bool finish(RaceRecorder& recorder, std::uint64_t resultMs, Lap& lap) {
    recorder.NativeGate(20, sample(20500));
    return recorder.Finish(resultMs, lap);
}

int main() {
    std::uint32_t displayedLap = 77;
    assert(ParseLapDisplay(L"12", 2, displayedLap) && displayedLap == 12);
    assert(ParseLapDisplay(L"0", 1, displayedLap) && displayedLap == 0);
    assert(!ParseLapDisplay(L"1/2", 3, displayedLap) && displayedLap == 0);
    assert(!ParseLapDisplay(L"", 0, displayedLap));
    assert(!ParseLapDisplay(L"123456", 6, displayedLap));
    assert(!ParseLapDisplay(nullptr, 1, displayedLap));

    RaceRecorder recorder;
    Lap lap;
    assert(!recorder.Begin(10000, 10075, 5075, 90751));
    assert(!recorder.Begin(10000, 10000, 5075, 90750));
    assert(!recorder.Begin(10000, 10075, 5074, 90750));
    assert(!recorder.Finish(21000, lap));
    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, false, false));
    assert(recorder.SampleLine(sample(0)));
    assert(recorder.SampleLine(sample(99)));
    assert(recorder.SampleLine(sample(112)));
    assert(recorder.SampleLine(sample(199)));
    assert(recorder.SampleLine(sample(208)));
    checkpoints(recorder);
    assert(finish(recorder, 21000, lap));
    assert(lap.timeMs == 21000 && lap.checkpoints[3].timeMs == 4000);
    assert(lap.line.size() == 3 && lap.line[1].timeMs == 112 && lap.line[2].timeMs == 208);
    assert(lap.nitroInitialized && lap.barrelRollInitialized && !lap.barrelRollKnown);

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, false, true, false}, {true, false, true, false}});
    checkpoints(recorder);
    assert(finish(recorder, 21000, lap));
    assert(!lap.nitroInitialized && !lap.barrelRollInitialized && lap.barrelRollKnown);

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, false, true, false}, {true, false, true, false}});
    recorder.ObserveMods(mods(true, false, false, false));
    checkpoints(recorder);
    assert(finish(recorder, 21000, lap));
    assert(lap.nitroInitialized && lap.barrelRollInitialized && !lap.barrelRollKnown);

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{false, false, true, false}, {true, false, true, false}});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, false, true, false}, {false, false, false, false}});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, false, true, false}, {true, false, false, false}});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, false, true, true}, {true, false, true, false}});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    recorder.ObserveMods({{true, false, true, false}, {true, true, true, false}});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    assert(!recorder.Checkpoint(2, sample(1000)));
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, true, true, false));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(false, false, true, false));
    checkpoints(recorder);
    assert(finish(recorder, 21000, lap));
    assert(lap.nitroInitialized && lap.nitroBlockRequested && !lap.nitroUsedKnown);

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, true, false, false}, {true, false, true, false}, false});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods({{true, false, true, false}, {true, false, true, false}, true});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(false, false, true, false));
    recorder.ObserveMods({{true, true, false, false}, {true, true, true, false}, false});
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, true));
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    Sample bad = sample(1000);
    bad.position.x = std::numeric_limits<float>::quiet_NaN();
    assert(!recorder.Checkpoint(1, bad));
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    assert(recorder.SampleLine(sample(200)));
    assert(!recorder.SampleLine(sample(100)));
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    checkpoints(recorder);
    assert(!finish(recorder, 20000, lap));
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    checkpoints(recorder);
    assert(!finish(recorder, 21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    assert(recorder.Checkpoint(1, sample(1000)));
    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    assert(!recorder.Checkpoint(2, sample(2000)));
    assert(!recorder.Finish(21000, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    for (unsigned raw = 0; raw < 20; ++raw)
        assert(recorder.NativeGate(raw, sample((raw + 1) * 1000)) == GateResult::Passed);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::AwaitingResult);
    assert(recorder.SampleLine(sample(21050)));
    assert(recorder.Finish(21121, lap));
    assert(lap.checkpoints[0].timeMs == 1000 && lap.checkpoints[19].timeMs == 20000);
    assert(lap.timeMs == 21121 && lap.line.back().timeMs == 21050);

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    assert(recorder.NativeGate(0, sample(1000)) == GateResult::Passed);
    assert(recorder.NativeGate(1, sample(2000)) == GateResult::Passed);
    assert(recorder.NativeGate(0, sample(1000)) == GateResult::Rejected);
    for (unsigned raw = 1; raw < 20; ++raw)
        recorder.NativeGate(raw, sample((raw + 1) * 1000));
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::Rejected);
    assert(!recorder.Finish(21121, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    assert(recorder.NativeGate(21, sample(1000)) == GateResult::Rejected);
    for (unsigned raw = 0; raw < 20; ++raw)
        assert(recorder.NativeGate(raw, sample((raw + 1) * 1000)) == GateResult::Passed);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::Rejected);
    assert(!recorder.Finish(21121, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(!recorder.Finish(21121, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::AwaitingResult);
    assert(!recorder.Finish(20999, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::AwaitingResult);
    assert(recorder.SampleLine(sample(21200)));
    assert(!recorder.Finish(21121, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::AwaitingResult);
    recorder.ObserveMods(mods(true, true, true, false));
    assert(!recorder.Finish(21121, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::AwaitingResult);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::Rejected);
    assert(!recorder.Finish(21121, lap));

    assert(recorder.Begin(10000, 10075, 5075, 90750));
    recorder.ObserveMods(mods(true, false, true, false));
    checkpoints(recorder);
    assert(recorder.NativeGate(20, sample(21000)) == GateResult::AwaitingResult);
    assert(recorder.Begin(10000, 10075, 5075, 90750));
    assert(!recorder.Finish(21121, lap));
}
