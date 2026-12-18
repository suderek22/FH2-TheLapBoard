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

static bool sourceId(std::uint64_t id, std::uint64_t& source, std::string&) {
    assert(id == 2034);
    source = 1335;
    return true;
}
static bool sourceUnavailable(std::uint64_t, std::uint64_t&, std::string& error) {
    error = "Source lookup failed.";
    return false;
}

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
    const bool stockSample = argc == 2 && std::string(argv[1]) == "--tlb2-stock";
    const bool modifiedSample = argc == 2 && std::string(argv[1]) == "--tlb2-modified";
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

    metadata.playerName = "PipelineDriver";
    for (const auto mod : {CarMod::Stock, CarMod::Modified}) {
        std::promise<std::string> previewSent;
        auto previewBody = previewSent.get_future();
        UploadQueue previewQueue([&](const std::string& value) {
            previewSent.set_value(value);
            UploadResult result;
            result.outcome = UploadOutcome::HttpResponse;
            result.httpStatus = 200;
            return result;
        });
        const Tlb2Fields invalidFields{10000, 10075, 90750, CarMod::Unavailable};
        capture(session, true);
        const auto unavailable = FinishAndQueueTlb2(session, 21000, metadata, invalidFields, previewQueue);
        assert(unavailable.status == SubmissionStatus::EncodingFailed && !unavailable.error.empty());
        assert(!nitroBlocked && previewBody.wait_for(0s) == std::future_status::timeout);

        const Tlb2Fields wrongEvent{10000, 10076, 90750, mod};
        capture(session, true);
        const auto mismatch = FinishAndQueueTlb2(session, 21000, metadata, wrongEvent, previewQueue);
        assert(mismatch.status == SubmissionStatus::EncodingFailed && !mismatch.error.empty());
        assert(!nitroBlocked && previewBody.wait_for(0s) == std::future_status::timeout);

        const Tlb2Fields fields{10000, 10075, 90750, mod};
        capture(session, true);
        const auto result = FinishAndQueueTlb2(session, 21000, metadata, fields, previewQueue);
        assert(result.status == SubmissionStatus::Queued && result.id && !nitroBlocked);
        assert(previewBody.wait_for(5s) == std::future_status::ready);
        const auto previewJson = previewBody.get();
        assert(previewJson.find("\"format\":\"TLB2\",\"environment\":10000,\"track\":10075,\"event\":90750") != std::string::npos);
        assert(previewJson.find("\"carId\":2034,\"carMod\":" +
                                std::to_string(static_cast<unsigned>(mod)) + ",\"altCarId\":null") != std::string::npos);
        if ((stockSample && mod == CarMod::Stock) || (modifiedSample && mod == CarMod::Modified)) {
            std::cout << previewJson;
            return 0;
        }
    }

    {
        std::promise<std::string> sentTlb3;
        auto bodyTlb3 = sentTlb3.get_future();
        UploadQueue previewQueue([&](const std::string& value) {
            sentTlb3.set_value(value);
            return UploadResult{};
        });
        const Tlb2Fields fields{10000, 10075, 90750, CarMod::Stock};
        capture(session, true);
        const auto failed = FinishAndQueueTlb3(session, 21000, metadata, fields, previewQueue, sourceUnavailable);
        assert(failed.status == SubmissionStatus::EncodingFailed && failed.error == "Source lookup failed.");
        assert(!nitroBlocked && bodyTlb3.wait_for(0s) == std::future_status::timeout);
        capture(session);
        assert(FinishAndQueueTlb3(session, 21000, metadata, fields, previewQueue, sourceId).status == SubmissionStatus::Queued);
        assert(bodyTlb3.wait_for(5s) == std::future_status::ready);
        const auto json3 = bodyTlb3.get();
        assert(json3.find("\"format\":\"TLB3\"") != std::string::npos);
        assert(json3.find("\"carId\":2034,\"carMod\":0,\"altCarId\":1335") != std::string::npos);
    }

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
