#pragma once

#include <cstddef>
#include <cstdint>

namespace lapboard {

inline bool ParseLapDisplay(const wchar_t* text, std::size_t length, std::uint32_t& value) {
    if (!text || length == 0 || length > 5) return false;
    std::uint32_t parsed = 0;
    for (std::size_t i = 0; i < length; ++i) {
        if (text[i] < L'0' || text[i] > L'9') return false;
        parsed = parsed * 10 + static_cast<std::uint32_t>(text[i] - L'0');
    }
    value = parsed;
    return true;
}

}
