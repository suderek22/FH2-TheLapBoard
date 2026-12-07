#include <Windows.h>
#include <winhttp.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>

namespace {
std::wstring seenHost, seenPath, seenHeaders;
std::string sent;
INTERNET_PORT seenPort = 0;
DWORD flags = 0;
bool redirected = false, failRedirect = false;
unsigned requests = 0, reads = 0;
HINTERNET handle() { return reinterpret_cast<HINTERNET>(static_cast<uintptr_t>(1)); }
}

HINTERNET WINAPI fakeOpen(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD) { return handle(); }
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
    *static_cast<DWORD*>(buffer) = 200;
    return TRUE;
}
BOOL WINAPI fakeRead(HINTERNET, LPVOID buffer, DWORD capacity, LPDWORD count) {
    constexpr char response[] = "{\"result\":\"saved\"}";
    if (reads++ == 0) {
        assert(capacity >= sizeof(response) - 1);
        std::memcpy(buffer, response, sizeof(response) - 1);
        *count = sizeof(response) - 1;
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

int main() {
    const auto preview = lapboard::PostPreviewTlb2Https("{\"header\":{\"format\":\"TLB2\"}}");
    assert(preview.outcome == lapboard::UploadOutcome::HttpResponse && preview.httpStatus == 200);
    assert(preview.body == "{\"result\":\"saved\"}" && requests == 1);
    assert(seenHost == L"thelapboard.com" && seenPort == 443 && seenPath == L"/preview/lapboard/v2/laps");
    assert(flags & WINHTTP_FLAG_SECURE);
    assert(seenHeaders == L"Content-Type: application/json\r\nX-LapBoard-Format: TLB2\r\n");
    assert(sent == "{\"header\":{\"format\":\"TLB2\"}}");

    reads = 0;
    const auto live = lapboard::PostTlb1Https(L"thelapboard.com", 443, L"/lapboard/v1/laps", "tlb1");
    assert(live.outcome == lapboard::UploadOutcome::HttpResponse && requests == 2);
    assert(seenPath == L"/lapboard/v1/laps" &&
           seenHeaders == L"Content-Type: application/json\r\nX-LapBoard-Format: TLB1\r\n");
    const auto empty = lapboard::PostPreviewTlb2Https("");
    assert(empty.outcome == lapboard::UploadOutcome::TransportError && requests == 2);
    failRedirect = true;
    const auto blocked = lapboard::PostPreviewTlb2Https("tlb2");
    assert(blocked.outcome == lapboard::UploadOutcome::TransportError &&
           blocked.stage == "disable redirects" && requests == 2);
}
