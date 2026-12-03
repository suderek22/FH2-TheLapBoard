#pragma once

#include "upload.h"

namespace lapboard {

enum class UploadAck { Saved, Unchanged, Failed };

inline UploadAck AcknowledgeUpload(const UploadResult& result) {
    if (result.outcome != UploadOutcome::HttpResponse || result.httpStatus != 200)
        return UploadAck::Failed;
    // The receiver emits these exact, single-property JSON responses.
    if (result.body == "{\"result\":\"saved\"}") return UploadAck::Saved;
    if (result.body == "{\"result\":\"unchanged\"}") return UploadAck::Unchanged;
    return UploadAck::Failed;
}

}
