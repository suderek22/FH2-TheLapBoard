#pragma once

#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace lapboard {

enum class UploadOutcome { HttpResponse, TransportError, InternalError };

struct UploadResult {
    std::uint64_t id = 0;
    UploadOutcome outcome = UploadOutcome::InternalError;
    unsigned long httpStatus = 0;
    unsigned long systemError = 0;
    std::string stage;
    std::string body;
};

UploadResult PostTlb1Https(const std::wstring& host, unsigned short port,
                          const std::wstring& path, const std::string& body);
UploadResult PostTlb2Https(const std::string& body);
UploadResult PostPreviewTlb2Https(const std::string& body);
UploadResult PostPreviewTlb3Https(const std::string& body);

enum class QueueStatus { Accepted, Full, Invalid };

struct QueueResult {
    QueueStatus status;
    std::uint64_t id;
};

class UploadQueue {
public:
    using Sender = std::function<UploadResult(const std::string&)>;
    explicit UploadQueue(Sender sender);
    ~UploadQueue();
    UploadQueue(const UploadQueue&) = delete;
    UploadQueue& operator=(const UploadQueue&) = delete;

    QueueResult Submit(std::string body);
    bool TakeResult(UploadResult& result);

private:
    static constexpr std::size_t kMaxOutstanding = 4;
    struct Request { std::uint64_t id; std::string body; };
    void Run();

    Sender sender_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::array<Request, kMaxOutstanding> pending_{};
    std::array<UploadResult, kMaxOutstanding> results_{};
    std::size_t pendingHead_ = 0, pendingCount_ = 0;
    std::size_t resultHead_ = 0, resultCount_ = 0;
    std::size_t outstanding_ = 0;
    std::uint64_t nextId_ = 1;
    bool stopping_ = false;
    std::thread worker_;
};

}
