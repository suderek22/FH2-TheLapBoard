#include "race_lifecycle.h"
#include <cassert>

int main() {
    lapboard::RaceLifecycle flow;
    assert(!flow.Start());
    flow.Setup(true);
    assert(!flow.Start());
    flow.EnterRace();
    assert(flow.Start() && flow.Recording());
    assert(flow.AwaitResult() && flow.AwaitingResult());
    assert(!flow.AwaitResult());
    assert(flow.Start() && flow.Recording() && !flow.AwaitingResult());
    flow.AbortRun();
    assert(!flow.Active() && !flow.AwaitResult());
    assert(flow.Start());
    flow.LeaveWorld();
    assert(!flow.Active() && !flow.Start());
    flow.EnterRace();
    assert(!flow.Start());
    flow.Setup(true);
    flow.EnterRace();
    assert(flow.Start());
    flow.Setup(false);
    flow.EnterRace();
    assert(!flow.Active() && !flow.Start());
}
