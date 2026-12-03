#include "upload_ack.h"
#include <cassert>

int main() {
    lapboard::UploadResult result;
    result.outcome = lapboard::UploadOutcome::HttpResponse;
    result.httpStatus = 200;
    result.body = "{\"result\":\"saved\"}";
    assert(lapboard::AcknowledgeUpload(result) == lapboard::UploadAck::Saved);
    result.body = "{\"result\":\"unchanged\"}";
    assert(lapboard::AcknowledgeUpload(result) == lapboard::UploadAck::Unchanged);
    for (const auto* body : {"<html>saved</html>", "{\"error\":\"saved\"}",
                            "{\"result\":\"saved\",\"error\":\"failed\"}", "{\"result\":\"saved\"}x"}) {
        result.body = body;
        assert(lapboard::AcknowledgeUpload(result) == lapboard::UploadAck::Failed);
    }
    result.body = "{\"result\":\"saved\"}";
    result.httpStatus = 500;
    assert(lapboard::AcknowledgeUpload(result) == lapboard::UploadAck::Failed);
    result.httpStatus = 200;
    result.outcome = lapboard::UploadOutcome::TransportError;
    assert(lapboard::AcknowledgeUpload(result) == lapboard::UploadAck::Failed);
}
