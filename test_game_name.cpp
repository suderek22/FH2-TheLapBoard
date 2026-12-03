#include "game_name.h"
#include <cassert>
#include <cstring>
#include <unordered_map>
#include <vector>

using namespace lapboard;

class Memory {
public:
    template<typename T>
    void Put(std::uintptr_t address, T value) {
        const auto* first = reinterpret_cast<const unsigned char*>(&value);
        entries[address] = std::vector<unsigned char>(first, first + sizeof value);
    }
    void Text(std::uintptr_t address, const std::wstring& value) {
        const auto* first = reinterpret_cast<const unsigned char*>(value.data());
        entries[address] = std::vector<unsigned char>(first, first + value.size() * sizeof(wchar_t));
    }
    bool Read(std::uintptr_t address, void* output, std::size_t size) {
        const auto it = entries.find(address);
        if (it == entries.end() || it->second.size() < size) return false;
        std::memcpy(output, it->second.data(), size);
        if (address == changeAfterRead) Put(changedAddress, changedValue);
        return true;
    }
    std::unordered_map<std::uintptr_t, std::vector<unsigned char>> entries;
    std::uintptr_t changeAfterRead = 0, changedAddress = 0, changedValue = 0;
};

int main() {
    constexpr std::uintptr_t base = 0x140000000, row = 0x100000, source = 0x200000,
        profile = 0x300000, object = 0x400000, text = 0x500000;
    Memory memory;
    memory.Put(row + 0x96, static_cast<unsigned char>(1));
    memory.Put(row + 0x70, source);
    memory.Put(source, base + 0x2daf548);
    memory.Put(source + 0x78, profile);
    memory.Put(profile, base + 0x2eb1288);
    memory.Put(profile + 0x28, object);
    memory.Put(object, base + 0x2eb0ea0);
    memory.Put(object + 8, text);
    const auto setName = [&](const std::wstring& value) {
        memory.Put(object + 0x10, static_cast<std::uint32_t>(value.size() + 1));
        memory.Text(text, value + L'\0');
        for (std::size_t i = 1; i <= value.size(); ++i)
            memory.Put(text + i * sizeof(wchar_t), i == value.size() ? L'\0' : value[i]);
    };
    const auto read = [&](std::uintptr_t address, void* output, std::size_t size) {
        return memory.Read(address, output, size);
    };
    std::string name;
    setName(L"Dri\u00e9\U0001f3ce");
    assert(ReadResultPlayerName(row, base, read, name));
    assert(name == "Dri\xc3\xa9\xf0\x9f\x8f\x8e");
    for (const auto& value : {std::wstring(), std::wstring(L"Player"), std::wstring(L"pLaYeR-1"),
                             std::wstring(L" Driver"), std::wstring(L"Driver\u00a0"),
                             std::wstring(L"Dri\nver"), std::wstring(41, L'a'),
                             std::wstring(1, static_cast<wchar_t>(0xd800))}) {
        setName(value);
        name = "unchanged";
        assert(!ReadResultPlayerName(row, base, read, name) && name == "unchanged");
    }
    setName(L"Driver");
    memory.Put(source + 0x60, static_cast<std::uintptr_t>(0x600000));
    assert(ReadResultPlayerName(row, base, read, name) && name == "Driver");
    memory.Put(profile, base + 0x2eb1280);
    assert(!ReadResultPlayerName(row, base, read, name));
    memory.Put(profile, base + 0x2eb1288);
    memory.Put(object, base + 0x2eb0ea8);
    assert(!ReadResultPlayerName(row, base, read, name));
    memory.Put(object, base + 0x2eb0ea0);
    memory.Put(object + 0x10, static_cast<std::uint32_t>(6));
    assert(!ReadResultPlayerName(row, base, read, name));
    setName(std::wstring(40, L'a'));
    assert(ReadResultPlayerName(row, base, read, name) && name == std::string(40, 'a'));
    setName(L"Driver");
    memory.Put(row + 0x96, static_cast<unsigned char>(0));
    assert(!ReadResultPlayerName(row, base, read, name));
    memory.Put(row + 0x96, static_cast<unsigned char>(1));
    memory.changeAfterRead = text;
    memory.changedAddress = row + 0x70;
    memory.changedValue = source + 0x1000;
    assert(!ReadResultPlayerName(row, base, read, name));
    memory.changeAfterRead = 0;
    memory.Put(row + 0x70, source);
    memory.Put(object + 8, (std::numeric_limits<std::uintptr_t>::max)() - 1);
    assert(!ReadResultPlayerName(row, base, read, name));
    assert(!ReadResultPlayerName((std::numeric_limits<std::uintptr_t>::max)(), base, read, name));
    assert(!ReadResultPlayerName(row, (std::numeric_limits<std::uintptr_t>::max)(), read, name));
}
