#pragma once

#include <windows.h>

#include <winhttp.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace segah {

struct HttpCloser {
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using HttpHandle = std::unique_ptr<void, HttpCloser>;

inline bool HttpGet(const std::wstring& url, std::string& body, size_t cap,
                    const std::atomic<bool>* cancel = nullptr,
                    const std::function<void(size_t, size_t)>* progress = nullptr) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength =
        static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
        return false;
    }
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    const std::wstring path =
        std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) +
        std::wstring(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    HttpHandle const session(WinHttpOpen(L"Segah (+https://github.com/ayub-kokabi/segah)",
                                         WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return false;
    WinHttpSetTimeouts(session.get(), 4000, 4000, 6000, 10000);
    HttpHandle const connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
    if (!connection) return false;
    HttpHandle const request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
                                                WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                WINHTTP_FLAG_SECURE));
    if (!request ||
        !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        return false;
    }
    DWORD status = 0;
    DWORD size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                             WINHTTP_NO_HEADER_INDEX) ||
        status != 200) {
        return false;
    }
    size_t total = 0;
    {
        DWORD length = 0;
        DWORD lengthSize = sizeof(length);
        if (WinHttpQueryHeaders(request.get(),
                                WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &length, &lengthSize,
                                WINHTTP_NO_HEADER_INDEX)) {
            total = length;
        }
    }
    body.clear();
    char chunk[16 * 1024];
    for (;;) {
        DWORD read = 0;
        if ((cancel != nullptr && cancel->load()) ||
            !WinHttpReadData(request.get(), chunk, sizeof(chunk), &read)) {
            return false;
        }
        if (read == 0) break;
        if (body.size() + read > cap) return false;
        body.append(chunk, read);
        if (progress != nullptr) (*progress)(body.size(), total);
    }
    return !body.empty();
}

}
