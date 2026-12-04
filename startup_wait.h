#pragma once

namespace lapboard {

template <typename Wait, typename Stopped, typename Warn>
bool WaitForMods(Wait wait, Stopped stopped, Warn warn) {
    while (!stopped()) {
        if (wait(30000)) return !stopped();
        if (!stopped()) warn();
    }
    return false;
}

}
