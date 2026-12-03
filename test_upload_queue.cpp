#include "upload.h"
#include <cassert>
#include <chrono>
#include <future>
#include <new>
#include <stdexcept>
#include <thread>
#include <Windows.h>

using namespace lapboard;
using namespace std::chrono_literals;

int main() {
    std::promise<void> started, release;
    auto ready = started.get_future();
    auto released = release.get_future().share();
    bool first = true;
    UploadQueue queue([&](const std::string& body) {
        if (first) {
            first = false;
            started.set_value();
            released.wait();
        }
        if (body == "throw") throw std::runtime_error("sender failed");
        if (body == "oom") throw std::bad_alloc();
        if (body == "logic") throw std::invalid_argument("invalid fake payload");
        UploadResult result;
        result.outcome = UploadOutcome::HttpResponse;
        result.httpStatus = body == "reject" ? 400 : 200;
        result.body = body;
        return result;
    });
    assert(queue.Submit("").status == QueueStatus::Invalid);
    const auto one = queue.Submit("one");
    assert(one.status == QueueStatus::Accepted && one.id);
    assert(ready.wait_for(2s) == std::future_status::ready);
    const auto two = queue.Submit("reject");
    const auto three = queue.Submit("throw");
    const auto four = queue.Submit("four");
    assert(two.status == QueueStatus::Accepted && three.status == QueueStatus::Accepted &&
           four.status == QueueStatus::Accepted);
    assert(queue.Submit("overflow").status == QueueStatus::Full);
    release.set_value();

    const auto take = [&] {
        UploadResult result;
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!queue.TakeResult(result)) {
            assert(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(1ms);
        }
        return result;
    };
    const auto saved = take(), rejected = take(), failed = take(), last = take();
    assert(saved.id == one.id && saved.outcome == UploadOutcome::HttpResponse &&
           saved.httpStatus == 200 && saved.body == "one");
    assert(rejected.id == two.id && rejected.outcome == UploadOutcome::HttpResponse &&
           rejected.httpStatus == 400);
    assert(failed.id == three.id && failed.outcome == UploadOutcome::InternalError &&
           failed.body == "sender failed");
    assert(last.id == four.id && last.body == "four");

    const auto oom = queue.Submit("oom");
    assert(oom.status == QueueStatus::Accepted);
    const auto allocationFailure = take();
    assert(allocationFailure.id == oom.id &&
           allocationFailure.outcome == UploadOutcome::InternalError &&
           allocationFailure.systemError == ERROR_NOT_ENOUGH_MEMORY);
    const auto logic = queue.Submit("logic");
    assert(logic.status == QueueStatus::Accepted);
    const auto logicFailure = take();
    assert(logicFailure.id == logic.id &&
           logicFailure.outcome == UploadOutcome::InternalError &&
           logicFailure.body == "invalid fake payload");
    for (unsigned i = 0; i < 20; ++i) {
        const auto body = std::to_string(i);
        const auto queued = queue.Submit(body);
        assert(queued.status == QueueStatus::Accepted);
        const auto result = take();
        assert(result.id == queued.id && result.outcome == UploadOutcome::HttpResponse &&
               result.httpStatus == 200 && result.body == body);
    }
}
