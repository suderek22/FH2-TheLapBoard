#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace lapboard {

struct PartSnapshot {
    std::uint32_t carId;
    std::array<std::uint32_t, 43> ids;
    std::int32_t wheelStyle = (std::numeric_limits<std::int32_t>::min)();
};

enum class PartComparison { Unavailable, Matches, Differs };

// Call only with verified, complete snapshots; matching parts does not check tuning.
inline PartComparison CompareParts(const PartSnapshot* fitted, const PartSnapshot* stock) {
    // The game's stock lookup returns -1; other negative wheel values are unverified.
    if (!fitted || !stock || !fitted->carId || fitted->carId != stock->carId ||
        fitted->wheelStyle < -1 || stock->wheelStyle != -1)
        return PartComparison::Unavailable;
    const auto hasPart = [](const PartSnapshot& snapshot) {
        return std::any_of(snapshot.ids.begin(), snapshot.ids.end(), [](std::uint32_t id) {
            return id != 0 && id != (std::numeric_limits<std::uint32_t>::max)();
        });
    };
    if (!hasPart(*fitted) || !hasPart(*stock)) return PartComparison::Unavailable;
    return fitted->ids == stock->ids && fitted->wheelStyle == stock->wheelStyle
        ? PartComparison::Matches : PartComparison::Differs;
}

}
