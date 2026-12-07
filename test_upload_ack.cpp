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

    result.outcome = lapboard::UploadOutcome::HttpResponse;
    result.httpStatus = 400;
    for (const auto* error : {"Car is not in the catalog.", "Unsupported format or event.",
                              "TrackLoader 0.7.5 or later is required."}) {
        result.body = std::string("{\"error\":\"") + error + "\"}";
        assert(lapboard::ReceiverError(result) == error);
    }
    result.body = "{\"error\":\"one\\ntwo\\\"three\"}";
    assert(lapboard::ReceiverError(result) == "one two\"three");
    for (const auto* body : {"<html>failed</html>", "{\"error\":\"bad\"}extra",
                             "{\"error\":\"bad\",\"player\":\"private\"}",
                             "{\"error\":\"bad\nline\"}", "{\"error\":\"bad\\u000a\"}"}) {
        result.body = body;
        assert(lapboard::ReceiverError(result).empty());
    }
    result.body = "{\"error\":\"" + std::string(200, 'x') + "\"}";
    assert(lapboard::ReceiverError(result) == std::string(192, 'x') + "...");
    result.httpStatus = 200;
    assert(lapboard::ReceiverError(result).empty());
    result.httpStatus = 400;
    result.outcome = lapboard::UploadOutcome::TransportError;
    assert(lapboard::ReceiverError(result).empty());
}
