#pragma once

#include "capture_session.h"
#include "tlb1.h"
#include "upload.h"
#include <stdexcept>
#include <string>
#include <utility>

namespace lapboard {

enum class SubmissionStatus { Queued, CaptureRejected, EncodingFailed, QueueFull, QueueInvalid };

struct SubmissionResult {
    SubmissionStatus status;
    std::uint64_t id = 0;
    std::string error;
};

inline SubmissionResult FinishAndQueue(CaptureSession& session, std::uint64_t officialTimeMs,
                                       SubmissionMetadata metadata, UploadQueue& queue) {
    CompletedLap completed;
    if (!session.Finish(officialTimeMs, completed))
        return {SubmissionStatus::CaptureRejected, 0, "Completed lap was rejected."};

    metadata.carId = completed.carId;
    std::string body;
    try {
        body = EncodeTlb1(metadata, completed.lap);
    } catch (const std::invalid_argument& error) {
        return {SubmissionStatus::EncodingFailed, 0, error.what()};
    } catch (const std::length_error& error) {
        return {SubmissionStatus::EncodingFailed, 0, error.what()};
    }

    const auto result = queue.Submit(std::move(body));
    if (result.status == QueueStatus::Full)
        return {SubmissionStatus::QueueFull, 0, "Upload queue is full."};
    if (result.status != QueueStatus::Accepted)
        return {SubmissionStatus::QueueInvalid, 0, "Upload queue rejected the request."};
    return {SubmissionStatus::Queued, result.id, {}};
}

}
