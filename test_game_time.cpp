#include "game_time.h"
#include <cassert>
#include <cstring>
#include <limits>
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

    bool Read(std::uintptr_t address, void* output, std::size_t size) {
        const auto it = entries.find(address);
        if (it == entries.end() || it->second.size() != size) return false;
        std::memcpy(output, it->second.data(), size);
        if (address == changeAfterRead) Put(changedAddress, changedValue);
        return true;
    }

    std::unordered_map<std::uintptr_t, std::vector<unsigned char>> entries;
    std::uintptr_t changeAfterRead = 0, changedAddress = 0, changedValue = 0;
};

int main() {
    constexpr std::uintptr_t base = 0x100000, world = 0x200000, owner = 0x300000,
        context = 0x400000, clock = 0x500000;
    Memory memory;
    memory.Put(base + 0x34aba60, world);
    memory.Put(world + 0x48, owner);
    memory.Put(owner + 0x98, context);
    memory.Put(context + 0x480, clock);
    memory.Put(clock + 0x10, 48620.75f);
    auto read = [&](std::uintptr_t address, void* output, std::size_t size) {
        return memory.Read(address, output, size);
    };
    unsigned seconds = 123;
    assert(ReadGameTime(base, read, seconds) && seconds == 48620);
    memory.Put(clock + 0x10, 86400.0f);
    assert(ReadGameTime(base, read, seconds) && seconds == 0);

    for (float invalid : {-1.0f, 86402.0f, (std::numeric_limits<float>::quiet_NaN)(),
                          (std::numeric_limits<float>::infinity)()}) {
        memory.Put(clock + 0x10, invalid);
        seconds = 123;
        assert(!ReadGameTime(base, read, seconds) && seconds == 123);
    }
    memory.Put(clock + 0x10, 48620.0f);
    memory.entries.erase(owner + 0x98);
    assert(!ReadGameTime(base, read, seconds));
    memory.Put(owner + 0x98, context);
    memory.changeAfterRead = clock + 0x10;
    memory.changedAddress = context + 0x480;
    memory.changedValue = clock + 0x1000;
    assert(!ReadGameTime(base, read, seconds));
    assert(!ReadGameTime((std::numeric_limits<std::uintptr_t>::max)(), read, seconds));
    memory.changeAfterRead = 0;
    memory.Put(base + 0x34aba60, (std::numeric_limits<std::uintptr_t>::max)() - 0x48);
    assert(!ReadGameTime(base, read, seconds));
}
