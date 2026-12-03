#include "submission.h"
#include <cassert>
#include <chrono>
#include <future>
#include <iostream>
#include <string>
#include <thread>

using namespace lapboard;
using namespace std::chrono_literals;

static bool nitroBlocked = false;
static void SetBlocked(const char*, int blocked) { nitroBlocked = blocked != 0; }
static const NitroControlPrefix control{sizeof(NitroControlPrefix), SetBlocked};

static void capture(CaptureSession& session, bool nitro = false) {
    const RaceIdentity identity{10000, 10075, 5075, 90750};
    const ModState barrel{true, false, true, false};
    assert(session.Begin(identity, true, nitro, nitro ? &control : nullptr, barrel) == CaptureStart::Started);
    for (unsigned i = 0; i < 20; ++i)
        assert(session.Gate(i, 2034, {(i + 1) * 1000, 20.5f, {1.25f, 2, -3}}) == GateResult::Passed);
    assert(session.Gate(20, 2034, {20500, 20, {1, 2, 3}}) == GateResult::AwaitingResult);
}

int main(int argc, char** argv) {
    const bool sample = argc == 2 && std::string(argv[1]) == "--sample";
    SubmissionMetadata metadata{9999, "PipelineDriver", "2.9.1", "0.7.5-rc7",
                                "0.7.4", "0.1.0", "13:30", "clear"};
    std::promise<std::string> sent;
    auto body = sent.get_future();
    UploadQueue queue([&](const std::string& value) {
        sent.set_value(value);
        UploadResult result;
        result.outcome = UploadOutcome::HttpResponse;
        result.httpStatus = 200;
        return result;
    });

    CaptureSession session;
    assert(FinishAndQueue(session, 21000, metadata, queue).status == SubmissionStatus::CaptureRejected);
    capture(session);
    const auto queued = FinishAndQueue(session, 21000, metadata, queue);
    assert(queued.status == SubmissionStatus::Queued && queued.id);
    assert(body.wait_for(5s) == std::future_status::ready);
    const auto json = body.get();
    assert(json.find("\"carId\":2034") != std::string::npos);
    assert(json.find("\"linePoints\":[]") != std::string::npos);
    if (sample) {
        std::cout << json;
        return 0;
    }

    capture(session, true);
    assert(nitroBlocked);
    metadata.playerName = std::string("\xc3", 1);
    const auto invalid = FinishAndQueue(session, 21000, metadata, queue);
    assert(invalid.status == SubmissionStatus::EncodingFailed && !invalid.error.empty());
    assert(!nitroBlocked);
    assert(FinishAndQueue(session, 21000, metadata, queue).status == SubmissionStatus::CaptureRejected);

    std::promise<void> started, release;
    auto startedFuture = started.get_future();
    auto releaseFuture = release.get_future().share();
    bool first = true;
    UploadQueue full([&](const std::string&) {
        if (first) {
            first = false;
            started.set_value();
            releaseFuture.wait();
        }
        UploadResult result;
        result.outcome = UploadOutcome::HttpResponse;
        result.httpStatus = 200;
        return result;
    });
    assert(full.Submit("one").status == QueueStatus::Accepted);
    assert(startedFuture.wait_for(5s) == std::future_status::ready);
    assert(full.Submit("two").status == QueueStatus::Accepted);
    assert(full.Submit("three").status == QueueStatus::Accepted);
    assert(full.Submit("four").status == QueueStatus::Accepted);
    capture(session, true);
    assert(nitroBlocked);
    metadata.playerName = "PipelineDriver";
    const auto overflow = FinishAndQueue(session, 21000, metadata, full);
    assert(overflow.status == SubmissionStatus::QueueFull && !overflow.error.empty());
    assert(!nitroBlocked);
    release.set_value();
}
