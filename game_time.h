#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace lapboard {

template<typename Reader>
bool ReadGameTime(std::uintptr_t base, Reader&& read, unsigned& seconds) {
    constexpr std::uintptr_t rootOffset = 0x34aba60;
    constexpr auto max = (std::numeric_limits<std::uintptr_t>::max)();
    if (!base || base > max - rootOffset) return false;

    const auto pointer = [&](std::uintptr_t owner, std::uintptr_t offset, std::uintptr_t& value) {
        return owner >= 0x10000 && owner <= max - offset - (sizeof value - 1) &&
            read(owner + offset, &value, sizeof value) && value >= 0x10000;
    };
    std::uintptr_t world = 0, owner = 0, context = 0, clock = 0;
    if (!pointer(base, rootOffset, world) || !pointer(world, 0x48, owner) ||
        !pointer(owner, 0x98, context) || !pointer(context, 0x480, clock) ||
        clock > max - 0x10 - (sizeof(float) - 1)) return false;

    float value = 0;
    std::uintptr_t checkWorld = 0, checkOwner = 0, checkContext = 0, checkClock = 0;
    if (!read(clock + 0x10, &value, sizeof value) ||
        !pointer(base, rootOffset, checkWorld) || checkWorld != world ||
        !pointer(world, 0x48, checkOwner) || checkOwner != owner ||
        !pointer(owner, 0x98, checkContext) || checkContext != context ||
        !pointer(context, 0x480, checkClock) || checkClock != clock ||
        !std::isfinite(value) || value < 0 || value > 86401) return false;
    seconds = static_cast<unsigned>(value) % 86400;
    return true;
}

}
