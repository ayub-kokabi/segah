#include "calendar_platform.hpp"
#include <windows.h>

#include <winhttp.h>

#include <memory>
#include <string>

namespace segah::platform {
namespace {

using std::wstring;

struct HandleCloser {
    void operator()(HINTERNET handle) const {
        if (handle != nullptr) {
            WinHttpCloseHandle(handle);
        }
    }
};

using WinHttpHandle = std::unique_ptr<void, HandleCloser>;

wstring CacheFilePath() {
    wchar_t buffer[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return {};
    }
    wstring path(buffer, length);
    path += L"\\Segah";
    CreateDirectoryW(path.c_str(), nullptr);
    path += L"\\today.json";
    return path;
}

}  // namespace

// time.ir renders the whole day (date boxes and events) into the HTML, so the
// page is fetched instead of the JSON API the app used before.
bool HttpGetToday(std::string& body) {
    WinHttpHandle const session(WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) "
        L"Chrome/131.0.0.0 Safari/537.36",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        return false;
    }
    WinHttpSetTimeouts(session.get(), 4000, 4000, 6000, 10000);

    WinHttpHandle const connection(
        WinHttpConnect(session.get(), L"www.time.ir", INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) {
        return false;
    }
    WinHttpHandle const request(WinHttpOpenRequest(connection.get(), L"GET", L"/today", nullptr,
                                                   WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                   WINHTTP_FLAG_SECURE));
    if (!request) {
        return false;
    }

    const wchar_t headers[] =
        L"Accept: text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8\r\n"
        L"Accept-Encoding: identity\r\n"
        L"Accept-Language: fa-IR,fa;q=0.9,en;q=0.8\r\n";
    if ((WinHttpSendRequest(request.get(), headers, static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA,
                            0, 0, 0) == 0) ||
        (WinHttpReceiveResponse(request.get(), nullptr) == 0)) {
        return false;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if ((WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                             WINHTTP_NO_HEADER_INDEX) == 0) ||
        status != 200) {
        return false;
    }

    body.clear();
    for (;;) {
        DWORD available = 0;
        if ((WinHttpQueryDataAvailable(request.get(), &available) == 0) || available == 0) {
            break;
        }
        if (body.size() + available > 4ULL * 1024 * 1024) {
            return false;
        }
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (WinHttpReadData(request.get(), chunk.data(), available, &read) == 0) {
            return false;
        }
        body.append(chunk.data(), read);
        if (read == 0) {
            break;
        }
    }
    return !body.empty();
}

bool ReadCacheFile(std::string& body) {
    const wstring path = CacheFilePath();
    if (path.empty()) {
        return false;
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER size{};
    if ((GetFileSizeEx(file, &size) == 0) || size.QuadPart <= 0 ||
        size.QuadPart > 4LL * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }
    body.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const bool ok =
        ReadFile(file, body.data(), static_cast<DWORD>(body.size()), &read, nullptr) != 0;
    CloseHandle(file);
    if (!ok) {
        return false;
    }
    body.resize(read);
    return !body.empty();
}

bool WriteCacheFile(const std::string& body) {
    const wstring path = CacheFilePath();
    if (path.empty() || body.empty()) {
        return false;
    }
    const wstring temporary = path + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const bool ok =
        WriteFile(file, body.data(), static_cast<DWORD>(body.size()), &written, nullptr) != 0 &&
        written == body.size();
    CloseHandle(file);
    if (ok && (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0)) {
        return true;
    }
    DeleteFileW(temporary.c_str());
    return false;
}

}  // namespace segah::platform
