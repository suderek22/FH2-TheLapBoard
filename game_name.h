#pragma once

#include <Windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

namespace lapboard {

inline bool NameWhitespace(wchar_t ch) {
    return ch == 0x20 || ch == 0xa0 || ch == 0x1680 ||
        (ch >= 0x2000 && ch <= 0x200a) || ch == 0x2028 || ch == 0x2029 ||
        ch == 0x202f || ch == 0x205f || ch == 0x3000 || ch == 0xfeff;
}

template<typename Reader>
bool ReadResultPlayerName(std::uintptr_t row, std::uintptr_t gameBase,
                          Reader&& read, std::string& output) {
    constexpr auto max = (std::numeric_limits<std::uintptr_t>::max)();
    if (gameBase < 0x10000 || gameBase > max - 0x3a18000) return false;
    const auto field = [&](std::uintptr_t owner, std::uintptr_t offset, auto& value) {
        return owner >= 0x10000 && owner <= max - offset - (sizeof value - 1) &&
            read(owner + offset, &value, sizeof value);
    };
    struct Snapshot {
        std::uintptr_t source = 0, profile = 0, object = 0, text = 0;
        std::uint32_t capacity = 0;
    };
    const auto snapshot = [&](Snapshot& state) {
        unsigned char local = 0;
        std::uintptr_t sourceTable = 0, profileTable = 0, stringTable = 0;
        return field(row, 0x96, local) && local == 1 &&
            field(row, 0x70, state.source) &&
            field(state.source, 0, sourceTable) && sourceTable == gameBase + 0x2daf548 &&
            field(state.source, 0x78, state.profile) &&
            field(state.profile, 0, profileTable) && profileTable == gameBase + 0x2eb1288 &&
            field(state.profile, 0x28, state.object) &&
            field(state.object, 0, stringTable) && stringTable == gameBase + 0x2eb0ea0 &&
            field(state.object, 8, state.text) &&
            field(state.object, 0x10, state.capacity) && state.capacity > 0;
    };
    Snapshot before, after;
    if (!snapshot(before)) return false;

    std::array<wchar_t, 41> characters{}, afterCharacters{};
    std::uint32_t length = 0;
    for (; length < characters.size() && length < before.capacity; ++length) {
        if (!field(before.text, length * sizeof(wchar_t), characters[length])) return false;
        if (!characters[length]) break;
    }
    if (!length || length > 40 || length >= before.capacity ||
        !snapshot(after) || before.source != after.source ||
        before.profile != after.profile || before.object != after.object ||
        before.text != after.text || before.capacity != after.capacity) return false;
    const auto bytes = (length + 1) * sizeof(wchar_t);
    if (!read(before.text, afterCharacters.data(), bytes) ||
        std::memcmp(characters.data(), afterCharacters.data(), bytes) ||
        !snapshot(after) || before.source != after.source ||
        before.profile != after.profile || before.object != after.object ||
        before.text != after.text || before.capacity != after.capacity) return false;

    if (NameWhitespace(characters[0]) || NameWhitespace(characters[length - 1])) return false;
    for (std::uint32_t i = 0; i < length; ++i)
        if (characters[i] < 0x20 || characters[i] == 0x7f) return false;
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, characters.data(),
        static_cast<int>(length), nullptr, 0, nullptr, nullptr);
    if (!size) return false;
    std::string name(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, characters.data(),
        static_cast<int>(length), name.data(), size, nullptr, nullptr) != size) return false;
    if (CompareStringOrdinal(characters.data(), static_cast<int>(length), L"Player", 6, TRUE) == CSTR_EQUAL ||
        CompareStringOrdinal(characters.data(), static_cast<int>(length), L"Player-1", 8, TRUE) == CSTR_EQUAL)
        return false;
    output = std::move(name);
    return true;
}

}
