#include "upload.h"
#include "version.h"
#include <Windows.h>
#include <winhttp.h>
#include <limits>
#include <stdexcept>
#include <utility>

namespace lapboard {
namespace {
constexpr std::size_t kMaxBody = 1024 * 1024;
constexpr std::size_t kMaxResponse = 16 * 1024;

struct Handle {
    HINTERNET value = nullptr;
    explicit Handle(HINTERNET handle) : value(handle) {}
    ~Handle() { if (value) WinHttpCloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

UploadResult failure(const char* stage, DWORD error) {
    UploadResult result;
    result.outcome = UploadOutcome::TransportError;
    result.stage = stage;
    result.systemError = error;
    return result;
}
UploadResult postHttps(const std::wstring& host, unsigned short port,
                       const std::wstring& path, const std::string& body,
                       const wchar_t* headers, const wchar_t* userAgent) {
    if (host.empty() || !port || path.empty() || path[0] != L'/' ||
        host.find_first_of(L"\r\n/\\") != std::wstring::npos ||
        host.find(L'\0') != std::wstring::npos ||
        path.find_first_of(L"\r\n") != std::wstring::npos ||
        path.find(L'\0') != std::wstring::npos || body.empty() || body.size() > kMaxBody) {
        return failure("invalid request", ERROR_INVALID_PARAMETER);
    }

    Handle session(WinHttpOpen(userAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.value) return failure("open session", GetLastError());
    if (!WinHttpSetTimeouts(session.value, 5000, 5000, 10000, 10000))
        return failure("set timeouts", GetLastError());
    Handle connection(WinHttpConnect(session.value, host.c_str(), port, 0));
    if (!connection.value) return failure("connect", GetLastError());
    Handle request(WinHttpOpenRequest(connection.value, L"POST", path.c_str(), nullptr,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      WINHTTP_FLAG_SECURE));
    if (!request.value) return failure("open request", GetLastError());
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS;
    if (!WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof disabled))
        return failure("disable redirects", GetLastError());

    const auto size = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(request.value, headers, static_cast<DWORD>(-1),
                            const_cast<char*>(body.data()), size, size, 0))
        return failure("send request", GetLastError());
    if (!WinHttpReceiveResponse(request.value, nullptr))
        return failure("receive response", GetLastError());
    DWORD status = 0, statusSize = sizeof status;
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX))
        return failure("read status", GetLastError());
    std::string response;
    for (;;) {
        char buffer[4096];
        DWORD received = 0;
        if (!WinHttpReadData(request.value, buffer, sizeof buffer, &received))
            return failure("read response", GetLastError());
        if (!received) break;
        if (received > kMaxResponse - response.size())
            return failure("response too large", ERROR_INSUFFICIENT_BUFFER);
        response.append(buffer, received);
    }
    UploadResult result;
    result.outcome = UploadOutcome::HttpResponse;
    result.httpStatus = status;
    result.body = std::move(response);
    return result;
}
}

UploadResult PostTlb1Https(const std::wstring& host, unsigned short port,
                          const std::wstring& path, const std::string& body) {
    return postHttps(host, port, path, body,
                     L"Content-Type: application/json\r\nX-LapBoard-Format: TLB1\r\n",
                     L"TheLapBoard/" TLB_WIDE(TLB_PRODUCTION_VERSION_TEXT));
}

UploadResult PostTlb2Https(const std::string& body) {
    return postHttps(L"thelapboard.com", 443, L"/lapboard/v2/laps", body,
                     L"Content-Type: application/json\r\nX-LapBoard-Format: TLB2\r\n",
                     L"TheLapBoard/" TLB_WIDE(TLB_PRODUCTION_VERSION_TEXT));
}

UploadResult PostPreviewTlb2Https(const std::string& body) {
    return postHttps(L"thelapboard.com", 443, L"/preview/lapboard/v2/laps", body,
                     L"Content-Type: application/json\r\nX-LapBoard-Format: TLB2\r\n",
                     L"TheLapBoardPreview/" TLB_WIDE(TLB_PREVIEW_VERSION_TEXT));
}

UploadResult PostPreviewTlb3Https(const std::string& body) {
    return postHttps(L"thelapboard.com", 443, L"/preview/lapboard/v3/laps", body,
                     L"Content-Type: application/json\r\nX-LapBoard-Format: TLB3\r\n",
                     L"TheLapBoardPreview/" TLB_WIDE(TLB_PREVIEW_VERSION_TEXT));
}

UploadQueue::UploadQueue(Sender sender) : sender_(std::move(sender)) {
    if (!sender_) throw std::invalid_argument("Upload sender is required");
    worker_ = std::thread(&UploadQueue::Run, this);
}

UploadQueue::~UploadQueue() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    ready_.notify_one();
    worker_.join();
}

QueueResult UploadQueue::Submit(std::string body) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (body.empty() || body.size() > kMaxBody || nextId_ == 0) return {QueueStatus::Invalid, 0};
    if (outstanding_ == kMaxOutstanding) return {QueueStatus::Full, 0};
    const auto id = nextId_++;
    pending_[(pendingHead_ + pendingCount_) % kMaxOutstanding] = {id, std::move(body)};
    ++pendingCount_;
    ++outstanding_;
    ready_.notify_one();
    return {QueueStatus::Accepted, id};
}

bool UploadQueue::TakeResult(UploadResult& result) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!resultCount_) return false;
    result = std::move(results_[resultHead_]);
    resultHead_ = (resultHead_ + 1) % kMaxOutstanding;
    --resultCount_;
    --outstanding_;
    return true;
}

void UploadQueue::Run() {
    for (;;) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            ready_.wait(lock, [this] { return stopping_ || pendingCount_; });
            if (!pendingCount_ && stopping_) return;
            request = std::move(pending_[pendingHead_]);
            pendingHead_ = (pendingHead_ + 1) % kMaxOutstanding;
            --pendingCount_;
        }
        UploadResult result;
        try {
            try {
                result = sender_(request.body);
            } catch (const std::bad_alloc&) {
                throw;
            } catch (const std::exception& error) {
                result.outcome = UploadOutcome::InternalError;
                result.stage = "sender exception";
                result.body = error.what();
            }
        } catch (const std::bad_alloc&) {
            result = {};
            result.outcome = UploadOutcome::InternalError;
            result.systemError = ERROR_NOT_ENOUGH_MEMORY;
        }
        result.id = request.id;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            results_[(resultHead_ + resultCount_) % kMaxOutstanding] = std::move(result);
            ++resultCount_;
        }
    }
}

}
