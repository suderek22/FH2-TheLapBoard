#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace lapboard {

struct NitroControlPrefix {
    std::uint32_t size;
    void (*setBlocked)(const char* who, int blocked);
};

enum class NitroBlockResult {
    NotInstalled,
    BlockRequested,
    ModsNotReady,
    Unsupported,
    Inconsistent,
    AlreadyStarted
};

class NitroBlock {
public:
    NitroBlock() = default;
    NitroBlock(const NitroBlock&) = delete;
    NitroBlock& operator=(const NitroBlock&) = delete;
    ~NitroBlock() { End(); }

    NitroBlockResult Begin(bool modsReady, bool initialized, const void* control) {
        if (started_) return NitroBlockResult::AlreadyStarted;
        if (!modsReady) return NitroBlockResult::ModsNotReady;
        if (!initialized) {
            if (control) return NitroBlockResult::Inconsistent;
            started_ = true;
            return NitroBlockResult::NotInstalled;
        }
        if (!control) return NitroBlockResult::Unsupported;
        std::uint32_t size = 0;
        std::memcpy(&size, control, sizeof(size));
        if (size < offsetof(NitroControlPrefix, setBlocked) + sizeof(NitroControlPrefix::setBlocked))
            return NitroBlockResult::Unsupported;
        void (*setBlocked)(const char*, int) = nullptr;
        const auto* bytes = static_cast<const unsigned char*>(control);
        std::memcpy(&setBlocked, bytes + offsetof(NitroControlPrefix, setBlocked), sizeof(setBlocked));
        if (!setBlocked) return NitroBlockResult::Unsupported;
        setBlocked("TheLapBoard", 1);
        setBlocked_ = setBlocked;
        started_ = true;
        return NitroBlockResult::BlockRequested;
    }

    void End() {
        if (setBlocked_) setBlocked_("TheLapBoard", 0);
        setBlocked_ = nullptr;
        started_ = false;
    }

private:
    void (*setBlocked_)(const char*, int) = nullptr;
    bool started_ = false;
};

}
