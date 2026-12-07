#include "stock_parts.h"
#include <cassert>
#include <cstring>
#include <limits>
#include <thread>

using namespace lapboard;

int main() {
    constexpr auto missing = (std::numeric_limits<std::uint32_t>::max)();
    PartSnapshot stock{1490, {
        1490000, 1490000, 1490000, missing, 1490000, 1490000, 1490000,
        1490000, 1490000, 1490000, 1490000, 1490000, 950000, 950000,
        950000, 950000, 950000, 950000, 950000, 950000, 950000, missing,
        missing, 950000, 950000, missing, missing, missing, missing, 950000,
        897000, 897000, 897000, 897000, 1490000, 1490000, 1490000,
        1490000, 1490000, 1490000, 1490000, 1490000, missing
    }};
    assert(CompareParts(&stock, &stock) == PartComparison::Unavailable);
    stock.wheelStyle = -1;
    auto fitted = stock;
    assert(CompareParts(&fitted, &stock) == PartComparison::Matches);

    fitted.ids[4] = 1490003;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted = stock;
    fitted.ids[34] = 1490001;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted = stock;
    fitted.ids[21] = 950001;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted = stock;
    fitted.wheelStyle = 316;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted.wheelStyle = 0;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted.wheelStyle = -2;
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted = stock;
    fitted.wheelStyle = (std::numeric_limits<std::int32_t>::min)();
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    auto invalidStock = stock;
    invalidStock.wheelStyle = 316;
    assert(CompareParts(&stock, &invalidStock) == PartComparison::Unavailable);

    assert(CompareParts(nullptr, &stock) == PartComparison::Unavailable);
    assert(CompareParts(&stock, nullptr) == PartComparison::Unavailable);
    fitted = stock;
    fitted.carId = 2010;
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted.carId = 0;
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted = stock;
    fitted.ids.fill(0);
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted.ids.fill(missing);
    assert(CompareParts(&stock, &fitted) == PartComparison::Unavailable);

    static StockPartBaselines baselines;
    RacePartTracker race;
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    race.Begin();
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    assert(race.Observe(0x10000, 42, stock));
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    assert(baselines.Observe(stock) == BaselineResult::Stored);
    assert(baselines.Observe(stock) == BaselineResult::Stored);
    assert(race.Compare(baselines) == PartComparison::Matches);
    assert(race.Observe(0x10000, 42, stock));
    fitted = stock;
    fitted.wheelStyle = 316;
    assert(!race.Observe(0x10000, 42, fitted));
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    assert(!race.Observe(0x10000, 42, stock));

    race.Begin();
    assert(race.Observe(0x10000, 42, fitted));
    assert(race.Compare(baselines) == PartComparison::Differs);
    assert(!race.Observe(0x10001, 42, fitted));
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    race.Begin();
    assert(race.Observe(0x10000, 42, stock));
    assert(!race.Observe(0x10000, 43, stock));
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    race.Begin();
    fitted = stock;
    fitted.ids[4] = 1490003;
    assert(race.Observe(0x10000, 42, fitted));
    assert(race.Compare(baselines) == PartComparison::Differs);
    assert(!race.Observe(0x10000, 42, stock));
    race.Begin();
    assert(race.Observe(0x10000, 42, stock));
    race.Reject();
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    race.End();
    assert(!race.Observe(0x10000, 42, stock));
    race.Begin();
    fitted = stock;
    fitted.wheelStyle = -2;
    assert(!race.Observe(0x10000, 42, fitted));
    assert(race.Compare(baselines) == PartComparison::Unavailable);
    race.Begin();
    fitted = stock;
    fitted.ids.fill(0);
    assert(!race.Observe(0x10000, 42, fitted));
    assert(race.Compare(baselines) == PartComparison::Unavailable);

    auto other = stock;
    other.carId = 2010;
    other.wheelStyle = (std::numeric_limits<std::int32_t>::min)();
    assert(baselines.Observe(other) == BaselineResult::Unavailable);
    other.wheelStyle = -1;
    assert(baselines.Observe(other) == BaselineResult::Conflict);
    PartSnapshot result{};
    assert(!baselines.Find(other.carId, result));

    auto conflict = stock;
    conflict.ids[4] = 1490003;
    std::thread first([&] { baselines.Observe(stock); });
    std::thread second([&] { baselines.Observe(conflict); });
    first.join();
    second.join();
    assert(!baselines.Find(stock.carId, result));
    race.Begin();
    assert(race.Observe(0x10000, 42, stock));
    assert(race.Compare(baselines) == PartComparison::Unavailable);

    static StockPartBaselines full;
    auto numbered = stock;
    for (std::uint32_t car = 1; car <= 4096; ++car) {
        numbered.carId = car;
        assert(full.Observe(numbered) == BaselineResult::Stored);
    }
    numbered.carId = 4097;
    assert(full.Observe(numbered) == BaselineResult::Full);
    assert(!full.Find(numbered.carId, result));
    assert(full.Find(1, result) && result.carId == 1);

    std::array<unsigned char, 0x350> memory{};
    const auto address = reinterpret_cast<std::uintptr_t>(memory.data());
    const std::int32_t car = 1490, wheel = 316;
    const std::uint64_t participant = 42;
    std::memcpy(memory.data() + 0x118, &car, sizeof car);
    std::memcpy(memory.data() + 0x124, &wheel, sizeof wheel);
    std::memcpy(memory.data() + 0x128, stock.ids.data(), sizeof stock.ids);
    std::memcpy(memory.data() + 0x344, &participant, sizeof participant);
    const auto read = [&](std::uintptr_t source, void* dest, std::size_t size) {
        if (source < address || source - address > memory.size() ||
            size > memory.size() - (source - address)) return false;
        std::memcpy(dest, memory.data() + (source - address), size);
        return true;
    };
    assert(ReadFittedParts(address, participant, read, result));
    assert(result.carId == 1490 && result.wheelStyle == 316 && result.ids == stock.ids);
    assert(!ReadFittedParts(address, participant + 1, read, result));
    unsigned wheelReads = 0;
    const auto unstable = [&](std::uintptr_t source, void* dest, std::size_t size) {
        if (!read(source, dest, size)) return false;
        if (source == address + 0x124 && ++wheelReads == 2) {
            const std::int32_t changed = -1;
            std::memcpy(dest, &changed, sizeof changed);
        }
        return true;
    };
    assert(!ReadFittedParts(address, participant, unstable, result));
    assert(result.wheelStyle == 316);
    const auto stockAddress = address + 0x180;
    std::memcpy(memory.data() + 0x184, &stock.wheelStyle, sizeof stock.wheelStyle);
    std::memcpy(memory.data() + 0x188, stock.ids.data(), sizeof stock.ids);
    assert(ReadStockParts(stockAddress, stock.carId, read, result));
    assert(result.carId == stock.carId && result.wheelStyle == -1 && result.ids == stock.ids);
    assert(!ReadStockParts(stockAddress, 0, read, result));
    std::memcpy(memory.data() + 0x184, &wheel, sizeof wheel);
    assert(!ReadStockParts(stockAddress, stock.carId, read, result));
}
