#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace lapboard {

struct PartSnapshot {
    std::uint32_t carId;
    std::array<std::uint32_t, 43> ids;
};

enum class PartComparison { Unavailable, Matches, Differs };

// Call only with verified, complete snapshots; matching parts does not check tuning.
inline PartComparison CompareParts(const PartSnapshot* fitted, const PartSnapshot* stock) {
    if (!fitted || !stock || !fitted->carId || fitted->carId != stock->carId)
        return PartComparison::Unavailable;
    const auto hasPart = [](const PartSnapshot& snapshot) {
        return std::any_of(snapshot.ids.begin(), snapshot.ids.end(), [](std::uint32_t id) {
            return id != 0 && id != (std::numeric_limits<std::uint32_t>::max)();
        });
    };
    if (!hasPart(*fitted) || !hasPart(*stock)) return PartComparison::Unavailable;
    return fitted->ids == stock->ids ? PartComparison::Matches : PartComparison::Differs;
}

}
