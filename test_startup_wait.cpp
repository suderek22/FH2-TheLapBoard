#include "startup_wait.h"
#include <cassert>

int main() {
    int calls = 0, warnings = 0;
    const bool ready = lapboard::WaitForMods(
        [&](unsigned timeout) { assert(timeout == 30000); return ++calls == 3; },
        [] { return false; },
        [&] { ++warnings; });
    assert(ready && calls == 3 && warnings == 2);

    calls = warnings = 0;
    const bool stopped = lapboard::WaitForMods(
        [&](unsigned) { ++calls; return false; },
        [&] { return calls == 1; },
        [&] { ++warnings; });
    assert(!stopped && calls == 1 && warnings == 0);

    calls = warnings = 0;
    const bool stoppedAtReady = lapboard::WaitForMods(
        [&](unsigned) { ++calls; return true; },
        [&] { return calls == 1; },
        [&] { ++warnings; });
    assert(!stoppedAtReady && calls == 1 && warnings == 0);
}
