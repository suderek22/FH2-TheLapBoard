#include <Windows.h>
#include <winhttp.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include "upload_ack.h"

namespace {
std::wstring seenHost, seenPath, seenHeaders, seenUserAgent;
std::string sent;
INTERNET_PORT seenPort = 0;
DWORD flags = 0;
bool redirected = false, failRedirect = false;
unsigned requests = 0, reads = 0;
DWORD responseStatus = 200;
std::string responseBody = "{\"result\":\"saved\"}";
HINTERNET handle() { return reinterpret_cast<HINTERNET>(static_cast<uintptr_t>(1)); }
}

HINTERNET WINAPI fakeOpen(LPCWSTR agent, DWORD, LPCWSTR, LPCWSTR, DWORD) {
    seenUserAgent = agent;
    return handle();
}
BOOL WINAPI fakeClose(HINTERNET) { return TRUE; }
HINTERNET WINAPI fakeConnect(HINTERNET, LPCWSTR name, INTERNET_PORT value, DWORD) {
    seenHost = name;
    seenPort = value;
    return handle();
}
HINTERNET WINAPI fakeOpenRequest(HINTERNET, LPCWSTR method, LPCWSTR target, LPCWSTR,
                                 LPCWSTR, LPCWSTR*, DWORD value) {
    assert(std::wstring(method) == L"POST");
    seenPath = target;
    flags = value;
    return handle();
}
BOOL WINAPI fakeSetTimeouts(HINTERNET, int, int, int, int) { return TRUE; }
BOOL WINAPI fakeSetOption(HINTERNET, DWORD option, LPVOID value, DWORD size) {
    assert(option == WINHTTP_OPTION_DISABLE_FEATURE && size == sizeof(DWORD));
    redirected = *static_cast<DWORD*>(value) == WINHTTP_DISABLE_REDIRECTS;
    if (failRedirect) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; }
    return TRUE;
}
BOOL WINAPI fakeSend(HINTERNET, LPCWSTR value, DWORD, LPVOID body,
                     DWORD length, DWORD total, DWORD_PTR) {
    assert(length == total && redirected);
    seenHeaders = value;
    sent.assign(static_cast<const char*>(body), length);
    ++requests;
    return TRUE;
}
BOOL WINAPI fakeReceive(HINTERNET, LPVOID) { return TRUE; }
BOOL WINAPI fakeQuery(HINTERNET, DWORD info, LPCWSTR, LPVOID buffer, LPDWORD size, LPDWORD) {
    assert(info == (WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER) && *size == sizeof(DWORD));
    *static_cast<DWORD*>(buffer) = responseStatus;
    return TRUE;
}
BOOL WINAPI fakeRead(HINTERNET, LPVOID buffer, DWORD capacity, LPDWORD count) {
    if (reads++ == 0) {
        assert(capacity >= responseBody.size());
        std::memcpy(buffer, responseBody.data(), responseBody.size());
        *count = static_cast<DWORD>(responseBody.size());
    } else {
        *count = 0;
    }
    return TRUE;
}

#define WinHttpOpen fakeOpen
#define WinHttpCloseHandle fakeClose
#define WinHttpConnect fakeConnect
#define WinHttpOpenRequest fakeOpenRequest
#define WinHttpSetTimeouts fakeSetTimeouts
#define WinHttpSetOption fakeSetOption
#define WinHttpSendRequest fakeSend
#define WinHttpReceiveResponse fakeReceive
#define WinHttpQueryHeaders fakeQuery
#define WinHttpReadData fakeRead
#include "upload.cpp"

int main(int argc, char** argv) {
    if (argc == 2) {
        responseStatus = 400;
        responseBody = argv[1];
        auto result = lapboard::PostPreviewTlb2Https("synthetic");
        result.id = 1;
        assert(result.outcome == lapboard::UploadOutcome::HttpResponse && result.httpStatus == 400);
        assert(lapboard::AcknowledgeUpload(result) == lapboard::UploadAck::Failed);
        const auto line = lapboard::ReceiverErrorLogLine(result);
        assert(!line.empty());
        std::puts(line.c_str());
        return 0;
    }
    const auto preview = lapboard::PostPreviewTlb2Https("{\"header\":{\"format\":\"TLB2\"}}");
    assert(preview.outcome == lapboard::UploadOutcome::HttpResponse && preview.httpStatus == 200);
    assert(preview.body == "{\"result\":\"saved\"}" && requests == 1);
    assert(seenHost == L"thelapboard.com" && seenPort == 443 && seenPath == L"/preview/lapboard/v2/laps");
    assert(seenUserAgent == L"TheLapBoardPreview/" TLB_WIDE(TLB_PREVIEW_VERSION_TEXT));
    assert(flags & WINHTTP_FLAG_SECURE);
    assert(seenHeaders == L"Content-Type: application/json\r\nX-LapBoard-Format: TLB2\r\n");
    assert(sent == "{\"header\":{\"format\":\"TLB2\"}}");

    reads = 0;
    const auto preview3 = lapboard::PostPreviewTlb3Https("{\"header\":{\"format\":\"TLB3\"}}");
    assert(preview3.outcome == lapboard::UploadOutcome::HttpResponse && requests == 2);
    assert(seenPath == L"/preview/lapboard/v3/laps");
    assert(seenHeaders == L"Content-Type: application/json\r\nX-LapBoard-Format: TLB3\r\n");

    reads = 0;
    const auto production = lapboard::PostTlb2Https("{\"header\":{\"format\":\"TLB2\"}}");
    assert(production.outcome == lapboard::UploadOutcome::HttpResponse && requests == 3);
    assert(seenHost == L"thelapboard.com" && seenPort == 443 && seenPath == L"/lapboard/v2/laps");
    assert(seenUserAgent == L"TheLapBoard/" TLB_WIDE(TLB_PRODUCTION_VERSION_TEXT));
    assert(seenHeaders == L"Content-Type: application/json\r\nX-LapBoard-Format: TLB2\r\n");
    assert(sent == "{\"header\":{\"format\":\"TLB2\"}}");

    reads = 0;
    const auto live = lapboard::PostTlb1Https(L"thelapboard.com", 443, L"/lapboard/v1/laps", "tlb1");
    assert(live.outcome == lapboard::UploadOutcome::HttpResponse && requests == 4);
    assert(seenUserAgent == L"TheLapBoard/" TLB_WIDE(TLB_PRODUCTION_VERSION_TEXT));
    assert(seenPath == L"/lapboard/v1/laps" &&
           seenHeaders == L"Content-Type: application/json\r\nX-LapBoard-Format: TLB1\r\n");
    const auto empty = lapboard::PostPreviewTlb2Https("");
    assert(empty.outcome == lapboard::UploadOutcome::TransportError && requests == 4);
    failRedirect = true;
    const auto blocked = lapboard::PostPreviewTlb2Https("tlb2");
    assert(blocked.outcome == lapboard::UploadOutcome::TransportError &&
           blocked.stage == "disable redirects" && requests == 4);
}
