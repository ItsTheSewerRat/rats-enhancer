// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <memory>
#include <string>

namespace wuwa::http {
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

inline bool Get(HINTERNET session, const wchar_t* host, const std::wstring& path, std::string& body,
                size_t limit, ULONGLONG deadline, const wchar_t* headers = nullptr) {
    Handle server(WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!server || GetTickCount64() >= deadline) return false;
    Handle req(WinHttpOpenRequest(server.get(), L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION;
    if (!req || !WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))
        || !WinHttpSendRequest(req.get(), headers, headers ? DWORD(-1) : 0, nullptr, 0, 0, 0)
        || !WinHttpReceiveResponse(req.get(), nullptr)) return false;
    DWORD status = 0, bytes = sizeof(status);
    if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &bytes, nullptr)
        || status != 200) return false;
    char buffer[8192];
    for (;;) {
        DWORD n = 0;
        if (GetTickCount64() >= deadline || !WinHttpReadData(req.get(), buffer, sizeof(buffer), &n) || body.size()+n > limit) return false;
        if (!n) return !body.empty();
        body.append(buffer, n);
    }
}
} // namespace wuwa::http
