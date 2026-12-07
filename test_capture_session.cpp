#include "capture_session.h"
#include "tlb1.h"
#include <cassert>
#include <string>
#include <vector>

using namespace lapboard;

struct Call { std::string owner; int blocked; };
static std::vector<Call> calls;
static void SetBlocked(const char* owner, int blocked) { calls.push_back({owner, blocked}); }
static Sample sample(std::uint64_t ms) { return {ms, 20, {1, 2, 3}}; }
static const RaceIdentity race{10000, 10075, 5075, 90750};
static const ModState barrel{true, true, false, false};

static void gates(CaptureSession& session) {
    for (unsigned i = 0; i < 20; ++i)
        assert(session.Gate(i, 2034, sample((i + 1) * 1000)) == GateResult::Passed);
    assert(session.Gate(20, 2034, sample(20500)) == GateResult::AwaitingResult);
}

int main() {
    const NitroControlPrefix control{sizeof(NitroControlPrefix), SetBlocked};
    CaptureSession session;
    CompletedLap result;
    assert(session.Begin({10000, 10075, 5075, 1}, true, true, &control, barrel) == CaptureStart::WrongEvent);
    assert(session.Begin(race, false, true, &control, barrel) == CaptureStart::ModsNotReady);
    assert(session.Begin(race, true, true, nullptr, barrel) == CaptureStart::NitroUnavailable);
    assert(calls.empty());

    assert(session.Begin(race, true, true, &control, barrel) == CaptureStart::Started);
    gates(session);
    assert(session.Finish(21000, result));
    assert(result.carId == 2034 && result.lap.timeMs == 21000);
    assert(result.identity.world == 10000 && result.identity.track == 10075 &&
           result.identity.route == 5075 && result.identity.event == 90750);
    assert(result.lap.nitroInitialized && result.lap.nitroBlockRequested && !result.lap.nitroUsedKnown);
    assert(calls.size() == 2 && calls[0].owner == "TheLapBoard" && calls[0].blocked == 1 &&
           calls[1].owner == "TheLapBoard" && calls[1].blocked == 0);
    const SubmissionMetadata metadata{result.carId, "Driver", "2.9.1", "0.7.5-rc7",
                                      "0.7.4", "0.1.0", "13:30", "clear"};
    const auto json = EncodeTlb1(metadata, result.lap);
    assert(json.find("\"nitro\":{\"initialized\":true,\"blockRequested\":true,\"used\":null}") != std::string::npos);

    assert(session.Begin(race, true, true, &control, barrel) == CaptureStart::Started);
    assert(session.Gate(0, 2034, sample(1000)) == GateResult::Passed);
    assert(session.Begin(race, true, true, &control, barrel) == CaptureStart::Started);
    assert(calls.size() == 5 && calls[3].blocked == 0 && calls[4].blocked == 1);
    assert(session.Gate(1, 2034, sample(2000)) == GateResult::Rejected);
    assert(calls.size() == 6 && calls[5].blocked == 0);
    assert(!session.Finish(21000, result));

    assert(session.Begin(race, true, true, &control, barrel) == CaptureStart::Started);
    assert(session.Gate(0, 2034, sample(1000)) == GateResult::Passed);
    assert(session.Gate(1, 2035, sample(2000)) == GateResult::Rejected);
    assert(calls.back().blocked == 0);
    assert(session.Begin(race, true, true, &control, barrel) == CaptureStart::Started);
    assert(!session.ObserveMods(true, false, barrel));
    assert(calls.back().blocked == 0);

    assert(session.Begin(race, true, false, nullptr, barrel) == CaptureStart::Started);
    gates(session);
    assert(session.Finish(21000, result));
    assert(!result.lap.nitroInitialized && result.lap.nitroUsedKnown && !result.lap.nitroBlockRequested);

    assert(session.BeginPreview({10001, 10075, 5075, 90750}, true, false, nullptr, barrel) ==
           CaptureStart::WrongEvent);
    assert(session.BeginPreview({10000, 0, 5075, 90750}, true, false, nullptr, barrel) ==
           CaptureStart::WrongEvent);
    assert(session.BeginPreview({10000, 10076, 0, 90751}, true, false, nullptr, barrel) ==
           CaptureStart::Started);
    gates(session);
    assert(session.Finish(21000, result));
    assert(result.identity.track == 10076 && result.identity.event == 90751);
    assert(session.Begin({10000, 10076, 0, 90751}, true, false, nullptr, barrel) ==
           CaptureStart::WrongEvent);
}
