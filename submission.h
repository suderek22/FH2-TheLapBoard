#pragma once

#include "capture_session.h"
#include "tlb1.h"
#include "upload.h"
#include <stdexcept>
#include <string>
#include <utility>

namespace lapboard {

enum class SubmissionStatus { Queued, CaptureRejected, EncodingFailed, QueueFull, QueueInvalid };
using SourceIdResolver = bool (*)(std::uint64_t, std::uint64_t&, std::string&);

struct SubmissionResult {
    SubmissionStatus status;
    std::uint64_t id = 0;
    std::string error;
};

namespace detail {

inline SubmissionResult FinishAndQueue(CaptureSession& session, std::uint64_t officialTimeMs,
                                       SubmissionMetadata metadata, UploadQueue& queue,
                                       const Tlb2Fields* fields, SourceIdResolver resolve = nullptr) {
    CompletedLap completed;
    if (!session.Finish(officialTimeMs, completed))
        return {SubmissionStatus::CaptureRejected, 0, "Completed lap was rejected."};

    if (fields && (fields->environment != static_cast<std::uint64_t>(completed.identity.world) ||
                   fields->track != static_cast<std::uint64_t>(completed.identity.track) ||
                   fields->event != static_cast<std::uint64_t>(completed.identity.event)))
        return {SubmissionStatus::EncodingFailed, 0, "TLB2 event identity does not match the captured race."};

    metadata.carId = completed.carId;
    std::string body;
    try {
        std::uint64_t sourceId = 0;
        std::string error;
        if (resolve && !resolve(completed.carId, sourceId, error))
            return {SubmissionStatus::EncodingFailed, 0, error};
        body = resolve ? EncodeTlb3(metadata, completed.lap, *fields, sourceId)
             : fields ? EncodeTlb2(metadata, completed.lap, *fields)
                      : EncodeTlb1(metadata, completed.lap);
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

inline SubmissionResult FinishAndQueue(CaptureSession& session, std::uint64_t officialTimeMs,
                                       SubmissionMetadata metadata, UploadQueue& queue) {
    return detail::FinishAndQueue(session, officialTimeMs, std::move(metadata), queue, nullptr);
}

inline SubmissionResult FinishAndQueueTlb2(CaptureSession& session, std::uint64_t officialTimeMs,
                                           SubmissionMetadata metadata, const Tlb2Fields& fields,
                                           UploadQueue& previewQueue) {
    return detail::FinishAndQueue(session, officialTimeMs, std::move(metadata), previewQueue, &fields);
}

inline SubmissionResult FinishAndQueueTlb3(CaptureSession& session, std::uint64_t officialTimeMs,
                                           SubmissionMetadata metadata, const Tlb2Fields& fields,
                                           UploadQueue& previewQueue, SourceIdResolver resolve) {
    if (!resolve) return {SubmissionStatus::EncodingFailed, 0, "Source ID lookup is unavailable."};
    return detail::FinishAndQueue(session, officialTimeMs, std::move(metadata), previewQueue, &fields, resolve);
}

}
