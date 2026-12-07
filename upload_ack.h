#pragma once

#include "upload.h"
#include <cstdio>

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

inline std::string ReceiverError(const UploadResult& result) {
    if (result.outcome != UploadOutcome::HttpResponse || result.httpStatus < 400 ||
        result.httpStatus > 599) return {};
    constexpr char prefix[] = "{\"error\":\"";
    const auto& body = result.body;
    constexpr std::size_t start = sizeof(prefix) - 1;
    if (body.size() < start + 2 || body.compare(0, start, prefix) != 0 ||
        body.compare(body.size() - 2, 2, "\"}") != 0) return {};
    std::string message;
    bool truncated = false;
    for (std::size_t i = start; i < body.size() - 2; ++i) {
        unsigned char c = static_cast<unsigned char>(body[i]);
        if (c == '\\') {
            if (++i >= body.size() - 2) return {};
            c = static_cast<unsigned char>(body[i]);
            if (c == 'n' || c == 'r' || c == 't' || c == 'b' || c == 'f') c = ' ';
            else if (c != '"' && c != '\\' && c != '/') return {};
        } else if (c == '"' || c < 0x20) {
            return {};
        }
        if (c >= 0x7f) c = '?';
        if (message.size() < 192) message.push_back(static_cast<char>(c));
        else truncated = true;
    }
    if (truncated) message += "...";
    return message;
}

inline std::string ReceiverErrorLogLine(const UploadResult& result) {
    const auto error = ReceiverError(result);
    if (error.empty()) return {};
    char line[256];
    std::snprintf(line, sizeof line, "Power Lap upload id=%llu receiver error: %s",
        static_cast<unsigned long long>(result.id), error.c_str());
    return line;
}

}
