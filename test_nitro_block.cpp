#include "nitro_block.h"
#include <cassert>
#include <string>
#include <vector>

using namespace lapboard;

struct Call { std::string owner; int blocked; };
static std::vector<Call> calls;
static void SetBlocked(const char* owner, int blocked) { calls.push_back({owner, blocked}); }

int main() {
    NitroControlPrefix supported{sizeof(NitroControlPrefix), SetBlocked};
    NitroControlPrefix shortInterface{sizeof(std::uint32_t), SetBlocked};
    NitroControlPrefix missingFunction{sizeof(NitroControlPrefix), nullptr};
    NitroBlock block;
    assert(block.Begin(false, false, nullptr) == NitroBlockResult::ModsNotReady);
    assert(block.Begin(true, false, &supported) == NitroBlockResult::Inconsistent);
    assert(block.Begin(true, true, nullptr) == NitroBlockResult::Unsupported);
    assert(block.Begin(true, true, &shortInterface) == NitroBlockResult::Unsupported);
    assert(block.Begin(true, true, &missingFunction) == NitroBlockResult::Unsupported);
    assert(calls.empty());

    assert(block.Begin(true, false, nullptr) == NitroBlockResult::NotInstalled);
    assert(block.Begin(true, true, &supported) == NitroBlockResult::AlreadyStarted);
    block.End();
    assert(calls.empty());
    assert(block.Begin(true, true, &supported) == NitroBlockResult::BlockRequested);
    assert(calls.size() == 1 && calls[0].owner == "TheLapBoard" && calls[0].blocked == 1);
    assert(block.Begin(true, true, &supported) == NitroBlockResult::AlreadyStarted);
    block.End();
    block.End();
    assert(calls.size() == 2 && calls[1].owner == "TheLapBoard" && calls[1].blocked == 0);
    {
        NitroBlock scoped;
        assert(scoped.Begin(true, true, &supported) == NitroBlockResult::BlockRequested);
    }
    assert(calls.size() == 4 && calls[3].owner == "TheLapBoard" && calls[3].blocked == 0);
}
