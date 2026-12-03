#include "tlb1.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string>

using namespace lapboard;

int main(int argc, char** argv) {
    const bool checkpointSample = argc == 2 && std::string(argv[1]) == "--checkpoint-sample";
    const bool blockedSample = argc == 2 && std::string(argv[1]) == "--blocked-sample";
    SubmissionMetadata metadata{2034, "Dri\"v\\\xc3\xa9", "2.9.1", "0.7.5-rc7",
                                "0.7.4", "0.1.0", "13:30", "clear"};
    if (checkpointSample) metadata.playerName = "CheckpointDriver";
    if (blockedSample) metadata.playerName = "BlockedDriver";
    RaceRecorder recorder;
    Lap lap;
    assert(recorder.Begin(10000, 10075, 5075, 90750));
    if (blockedSample)
        recorder.ObserveMods({{true, true, false, false}, {true, true, false, false}, true});
    else
        recorder.ObserveMods({{true, false, true, false}, {true, true, false, false}});
    if (!checkpointSample) {
        for (unsigned i = 0; i < 3; ++i)
            assert(recorder.SampleLine({i * 100, 20, {1.25f, 2, -3}}));
    }
    for (unsigned i = 0; i < 20; ++i)
        assert(recorder.NativeGate(i, {(i + 1) * 1000, 20.5f, {1.25f, 2, -3}}) == GateResult::Passed);
    assert(recorder.NativeGate(20, {20500, 20, {1, 2, 3}}) == GateResult::AwaitingResult);
    assert(recorder.Finish(21000, lap));
    const auto json = EncodeTlb1(metadata, lap);

    if (argc == 2 && (std::string(argv[1]) == "--sample" || checkpointSample || blockedSample)) {
        std::cout << json;
        return 0;
    }

    bool rejected = false;
    auto invalid = metadata;
    invalid.playerName = std::string("\xc3", 1);
    try { EncodeTlb1(invalid, lap); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    rejected = false;
    auto badLap = lap;
    badLap.checkpoints[0].position.x = std::numeric_limits<float>::quiet_NaN();
    try { EncodeTlb1(metadata, badLap); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    rejected = false;
    badLap = lap;
    badLap.barrelRollUsed = true;
    try { EncodeTlb1(metadata, badLap); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    rejected = false;
    badLap = lap;
    badLap.timeMs = 9007199254740992ULL;
    try { EncodeTlb1(metadata, badLap); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    rejected = false;
    badLap = lap;
    badLap.line.resize(5001);
    try { EncodeTlb1(metadata, badLap); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    rejected = false;
    invalid = metadata;
    invalid.weatherPreset.assign(1024 * 1024, 'x');
    try { EncodeTlb1(invalid, lap); } catch (const std::length_error&) { rejected = true; }
    assert(rejected);
}
