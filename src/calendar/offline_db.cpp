#include "offline_db.hpp"

#include <windows.h>

#include <atomic>

namespace segah {
namespace {

constexpr wchar_t kDbFileName[] = L"db.sqlite";

// The write time is polled from the UI thread many times per second, so the
// file system is only queried once per interval.
constexpr ULONGLONG kStampRefreshMs = 1000;

}

std::wstring OfflineDbPath() {
    static const std::wstring path = [] {
        wchar_t buffer[MAX_PATH * 2]{};
        const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH * 2);
        if (length == 0 || length >= MAX_PATH * 2) {
            return std::wstring();
        }
        const std::wstring full(buffer, length);
        const size_t slash = full.find_last_of(L"\\/");
        if (slash == std::wstring::npos) {
            return std::wstring();
        }
        return full.substr(0, slash + 1) + kDbFileName;
    }();
    return path;
}

std::wstring Utf8ToWide(const char* text) {
    if (text == nullptr || *text == '\0') {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (length <= 1) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(length - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wide.data(), length);
    return wide;
}

sqlite3* OpenOfflineDb() {
    const std::wstring path = OfflineDbPath();
    if (path.empty()) {
        return nullptr;
    }

    char utf8[MAX_PATH * 4]{};
    const int written = WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, utf8,
                                            static_cast<int>(sizeof(utf8)), nullptr, nullptr);
    if (written <= 0) {
        return nullptr;
    }
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(utf8, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX,
                        nullptr) != SQLITE_OK) {
        if (db != nullptr) {
            sqlite3_close(db);
        }
        return nullptr;
    }
    sqlite3_busy_timeout(db, 2000);
    return db;
}

ULONGLONG OfflineDbWriteTime() {
    static std::atomic<ULONGLONG> lastCheck{0};
    static std::atomic<ULONGLONG> cached{0};
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG last = lastCheck.load();
    if (last != 0 && now - last < kStampRefreshMs) {
        return cached.load();
    }

    ULONGLONG stamp = 0;
    const std::wstring path = OfflineDbPath();
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!path.empty() &&
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != FALSE) {
        ULARGE_INTEGER ticks{};
        ticks.LowPart = data.ftLastWriteTime.dwLowDateTime;
        ticks.HighPart = data.ftLastWriteTime.dwHighDateTime;
        stamp = ticks.QuadPart;
    }
    cached.store(stamp);
    lastCheck.store(now);
    return stamp;
}

}
