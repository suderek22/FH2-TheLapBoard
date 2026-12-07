#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <mutex>

namespace lapboard {

struct PartSnapshot {
    std::uint32_t carId;
    std::array<std::uint32_t, 43> ids;
    std::int32_t wheelStyle = (std::numeric_limits<std::int32_t>::min)();
};

enum class PartComparison { Unavailable, Matches, Differs };

inline bool HasPartIds(const PartSnapshot& snapshot) {
    return std::any_of(snapshot.ids.begin(), snapshot.ids.end(), [](std::uint32_t id) {
        return id != 0 && id != (std::numeric_limits<std::uint32_t>::max)();
    });
}

template<typename Read>
bool ReadStockParts(std::uintptr_t address, std::uint32_t carId, Read read, PartSnapshot& output) {
    if (!address || !carId ||
        address > (std::numeric_limits<std::uintptr_t>::max)() - 8 - sizeof(PartSnapshot::ids) + 1)
        return false;
    PartSnapshot first{}, second{};
    first.carId = second.carId = carId;
    if (!read(address + 4, &first.wheelStyle, sizeof first.wheelStyle) ||
        !read(address + 8, first.ids.data(), sizeof first.ids) ||
        !read(address + 4, &second.wheelStyle, sizeof second.wheelStyle) ||
        !read(address + 8, second.ids.data(), sizeof second.ids) ||
        first.wheelStyle != second.wheelStyle || first.ids != second.ids ||
        first.wheelStyle != -1 || !HasPartIds(first)) return false;
    output = first;
    return true;
}

template<typename Read>
bool ReadFittedParts(std::uintptr_t entity, std::uint64_t participant, Read read, PartSnapshot& output) {
    if (!entity || !participant ||
        entity > (std::numeric_limits<std::uintptr_t>::max)() - 0x344 - sizeof(participant) + 1)
        return false;
    std::int32_t car = 0, afterCar = 0;
    std::uint64_t beforeParticipant = 0, afterParticipant = 0;
    PartSnapshot first{}, second{};
    if (!read(entity + 0x344, &beforeParticipant, sizeof beforeParticipant) ||
        beforeParticipant != participant ||
        !read(entity + 0x118, &car, sizeof car) || car <= 0 ||
        !read(entity + 0x124, &first.wheelStyle, sizeof first.wheelStyle) ||
        !read(entity + 0x128, first.ids.data(), sizeof first.ids) ||
        !read(entity + 0x124, &second.wheelStyle, sizeof second.wheelStyle) ||
        !read(entity + 0x128, second.ids.data(), sizeof second.ids) ||
        !read(entity + 0x118, &afterCar, sizeof afterCar) || afterCar != car ||
        !read(entity + 0x344, &afterParticipant, sizeof afterParticipant) ||
        afterParticipant != participant || first.wheelStyle < -1 ||
        first.wheelStyle != second.wheelStyle || first.ids != second.ids ||
        !HasPartIds(first)) return false;
    first.carId = static_cast<std::uint32_t>(car);
    output = first;
    return true;
}

// Call only with verified, complete snapshots; matching parts does not check tuning.
inline PartComparison CompareParts(const PartSnapshot* fitted, const PartSnapshot* stock) {
    // The game's stock lookup returns -1; other negative wheel values are unverified.
    if (!fitted || !stock || !fitted->carId || fitted->carId != stock->carId ||
        fitted->wheelStyle < -1 || stock->wheelStyle != -1)
        return PartComparison::Unavailable;
    if (!HasPartIds(*fitted) || !HasPartIds(*stock)) return PartComparison::Unavailable;
    return fitted->ids == stock->ids && fitted->wheelStyle == stock->wheelStyle
        ? PartComparison::Matches : PartComparison::Differs;
}

enum class BaselineResult { Stored, Unavailable, Conflict, Full };

class StockPartBaselines {
public:
    BaselineResult Observe(const PartSnapshot& snapshot) {
        if (!snapshot.carId) return BaselineResult::Unavailable;
        std::lock_guard<std::mutex> lock(mutex_);
        Entry* empty = nullptr;
        for (auto& entry : entries_) {
            if (entry.snapshot.carId == snapshot.carId) {
                if (entry.conflict) return BaselineResult::Conflict;
                if (CompareParts(&snapshot, &snapshot) != PartComparison::Matches ||
                    CompareParts(&snapshot, &entry.snapshot) != PartComparison::Matches) {
                    entry.conflict = true;
                    return BaselineResult::Conflict;
                }
                return BaselineResult::Stored;
            }
            if (!entry.snapshot.carId && !empty) empty = &entry;
        }
        if (!empty) return BaselineResult::Full;
        empty->snapshot = snapshot;
        if (CompareParts(&snapshot, &snapshot) != PartComparison::Matches) {
            empty->conflict = true;
            return BaselineResult::Unavailable;
        }
        return BaselineResult::Stored;
    }

    bool Find(std::uint32_t carId, PartSnapshot& snapshot) const {
        if (!carId) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : entries_) {
            if (entry.snapshot.carId == carId) {
                if (entry.conflict) return false;
                snapshot = entry.snapshot;
                return true;
            }
        }
        return false;
    }

private:
    struct Entry {
        PartSnapshot snapshot{};
        bool conflict = false;
    };
    std::array<Entry, 4096> entries_{};
    mutable std::mutex mutex_;
};

class RacePartTracker {
public:
    void Begin() {
        snapshot_ = {};
        entity_ = 0;
        participant_ = 0;
        active_ = true;
        valid_ = true;
    }

    bool Observe(std::uintptr_t entity, std::uint64_t participant, const PartSnapshot& snapshot) {
        if (!active_ || !valid_) return false;
        if (!entity || !participant || !snapshot.carId || snapshot.wheelStyle < -1 ||
            !HasPartIds(snapshot) ||
            (entity_ && (entity_ != entity || participant_ != participant ||
                         snapshot_.carId != snapshot.carId || snapshot_.ids != snapshot.ids ||
                         snapshot_.wheelStyle != snapshot.wheelStyle))) {
            valid_ = false;
            return false;
        }
        if (!entity_) {
            entity_ = entity;
            participant_ = participant;
            snapshot_ = snapshot;
        }
        return true;
    }

    void Reject() { valid_ = false; }

    PartComparison Compare(const StockPartBaselines& baselines) const {
        PartSnapshot stock{};
        if (!active_ || !valid_ || !entity_ || !baselines.Find(snapshot_.carId, stock))
            return PartComparison::Unavailable;
        return CompareParts(&snapshot_, &stock);
    }

    void End() {
        active_ = false;
        valid_ = false;
    }

private:
    PartSnapshot snapshot_{};
    std::uintptr_t entity_ = 0;
    std::uint64_t participant_ = 0;
    bool active_ = false;
    bool valid_ = false;
};

}
