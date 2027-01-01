#include "install.hpp"

#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "log.hpp"
#include "setup_resources.hpp"
#include "third_party/miniz_tinfl.h"

namespace segah::setup {
namespace {

constexpr wchar_t kInstallDirName[] = L"segah";
constexpr wchar_t kProgramsDirName[] = L"Programs";
constexpr wchar_t kShortcutName[] = L"segah.lnk";
constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"Segah";
constexpr wchar_t kUninstallKeyPath[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\segah";
constexpr wchar_t kSettingsKeyPath[] = L"Software\\AyubSoftware\\Segah";
constexpr wchar_t kSettingsParentKeyPath[] = L"Software\\AyubSoftware";
constexpr wchar_t kStartAtLogonValue[] = L"StartAtLogon";

std::wstring JoinPath(const std::wstring& base, const wchar_t* name) {
    if (base.empty() || base.back() == L'\\') {
        return base + name;
    }
    return base + L"\\" + name;
}

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &path)) || path == nullptr) {
        return {};
    }
    std::wstring result(path);
    CoTaskMemFree(path);
    return result;
}

std::wstring InstallDir() {
    const std::wstring localAppData = KnownFolder(FOLDERID_LocalAppData);
    if (localAppData.empty()) {
        return {};
    }
    return JoinPath(JoinPath(localAppData, kProgramsDirName), kInstallDirName);
}

bool EnsureDirectory(const std::wstring& path) {
    if (path.empty()) {
        return false;
    }

    std::wstring current;
    size_t pos = 0;
    while (pos <= path.size()) {
        pos = path.find(L'\\', pos);
        const std::wstring part = pos == std::wstring::npos ? path : path.substr(0, pos);
        if (!part.empty() && part.back() != L':' && !part.empty()) {
            if (GetFileAttributesW(part.c_str()) == INVALID_FILE_ATTRIBUTES) {
                if (!CreateDirectoryW(part.c_str(), nullptr) &&
                    GetLastError() != ERROR_ALREADY_EXISTS) {
                    return false;
                }
            }
        }
        if (pos == std::wstring::npos) {
            break;
        }
        ++pos;
    }
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

}

namespace {

constexpr char kPayloadMagic[] = "SEGAHPY2";
constexpr size_t kPayloadMagicSize = 8;
constexpr size_t kPayloadTrailerSize = 16;
constexpr uint64_t kMaxPayloadBytes = 256ull * 1024 * 1024;
constexpr uint64_t kMaxPayloadFileSize = 128ull * 1024 * 1024;
constexpr uint64_t kMaxPayloadRawSize = 512ull * 1024 * 1024;

struct PayloadEntry {
    std::string name;
    std::vector<BYTE> data;
};

bool ReadFully(HANDLE file, void* buffer, DWORD size) {
    BYTE* cursor = static_cast<BYTE*>(buffer);
    DWORD remaining = size;
    while (remaining > 0) {
        DWORD read = 0;
        if (!ReadFile(file, cursor, remaining, &read, nullptr) || read == 0) {
            return false;
        }
        cursor += read;
        remaining -= read;
    }
    return true;
}

uint16_t ReadU16(const BYTE* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint64_t ReadU64(const BYTE* p) {
    uint64_t value = 0;
    for (int i = 7; i >= 0; --i) {
        value = (value << 8) | p[i];
    }
    return value;
}

bool ReadPayloadEntries(std::vector<PayloadEntry>& entries) {
    entries.clear();
    wchar_t modulePath[MAX_PATH * 2]{};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH * 2) == 0) {
        return false;
    }
    HANDLE file = CreateFileW(modulePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER fileSize{};
    bool ok = GetFileSizeEx(file, &fileSize) != FALSE &&
              fileSize.QuadPart >= static_cast<LONGLONG>(kPayloadTrailerSize);
    BYTE trailer[kPayloadTrailerSize]{};
    uint64_t payloadSize = 0;
    if (ok) {
        LARGE_INTEGER tail{};
        tail.QuadPart = -static_cast<LONGLONG>(kPayloadTrailerSize);
        ok = SetFilePointerEx(file, tail, nullptr, FILE_END) &&
             ReadFully(file, trailer, sizeof(trailer));
    }
    if (ok && std::memcmp(trailer, kPayloadMagic, kPayloadMagicSize) == 0) {
        for (size_t i = kPayloadMagicSize; i < kPayloadTrailerSize; ++i) {
            payloadSize |= static_cast<uint64_t>(trailer[i])
                           << (8 * static_cast<int>(i - kPayloadMagicSize));
        }
        const int64_t payloadOffset = fileSize.QuadPart -
                                      static_cast<int64_t>(kPayloadTrailerSize) -
                                      static_cast<int64_t>(payloadSize);
        ok = payloadOffset >= 0 && payloadSize <= kMaxPayloadBytes;
        std::vector<BYTE> payload;
        if (ok && payloadSize > 0) {
            payload.resize(static_cast<size_t>(payloadSize));
            LARGE_INTEGER offset{};
            offset.QuadPart = payloadOffset;
            ok = SetFilePointerEx(file, offset, nullptr, FILE_BEGIN) &&
                 ReadFully(file, payload.data(), static_cast<DWORD>(payloadSize));
        }
        CloseHandle(file);
        if (!ok || payload.empty()) {
            return false;
        }
        size_t cursor = 0;
        while (cursor < payload.size()) {
            if (payload.size() - cursor < 10) {
                return false;
            }
            const uint16_t nameLen = ReadU16(payload.data() + cursor);
            cursor += 2;
            if (nameLen == 0 || nameLen > 260 || payload.size() - cursor < nameLen + 16) {
                return false;
            }
            PayloadEntry entry;
            entry.name.assign(reinterpret_cast<const char*>(payload.data() + cursor), nameLen);
            cursor += nameLen;
            const uint64_t rawSize = ReadU64(payload.data() + cursor);
            cursor += 8;
            const uint64_t compSize = ReadU64(payload.data() + cursor);
            cursor += 8;
            if (rawSize > kMaxPayloadRawSize || compSize > kMaxPayloadFileSize ||
                payload.size() - cursor < compSize) {
                return false;
            }
            // raw deflate (wbits=-15) produced by tools/pack_payload.py
            const BYTE* comp = payload.data() + cursor;
            cursor += static_cast<size_t>(compSize);
            if (entry.name.find('/') != std::string::npos ||
                entry.name.find('\\') != std::string::npos ||
                entry.name.find("..") != std::string::npos) {
                return false;
            }
            entry.data.resize(static_cast<size_t>(rawSize));
            const size_t written = tinfl_decompress_mem_to_mem(
                entry.data.data(), static_cast<size_t>(rawSize), comp,
                static_cast<size_t>(compSize), TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
            if (written != static_cast<size_t>(rawSize)) {
                return false;
            }
            entries.push_back(std::move(entry));
        }
        return !entries.empty();
    }
    CloseHandle(file);
    return false;
}

std::wstring PayloadFileName(const std::string& name) {
    wchar_t wide[300]{};
    MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide, 300);
    return wide;
}

bool DeleteFileRetry(const std::wstring& path) {
    // Files can be transiently locked (AV scan, just-closed handle); retry a
    // few times and clear the read-only attribute which blocks DeleteFile.
    for (int attempt = 0; attempt < 5; ++attempt) {
        const DWORD attrs = GetFileAttributesW(path.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES &&
            (attrs & FILE_ATTRIBUTE_READONLY) != 0) {
            SetFileAttributesW(path.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
        }
        if (DeleteFileW(path.c_str())) {
            return true;
        }
        const DWORD err = GetLastError();
        if (err != ERROR_ACCESS_DENIED && err != ERROR_SHARING_VIOLATION &&
            err != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(200);
    }
    return false;
}

bool RemoveTree(const std::wstring& path, std::wstring* failPath = nullptr,
                DWORD* failError = nullptr) {
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((path + L"\\*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            return true;
        }
        if (failError != nullptr) {
            *failError = err;
        }
        if (failPath != nullptr) {
            *failPath = path;
        }
        return false;
    }
    bool ok = true;
    do {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) {
            continue;
        }
        const std::wstring child = JoinPath(path, data.cFileName);
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ok = RemoveTree(child, failPath, failError) && ok;
        } else if (!DeleteFileRetry(child)) {
            ok = false;
            if (failPath == nullptr || failPath->empty()) {
                if (failPath != nullptr) {
                    *failPath = child;
                }
                if (failError != nullptr) {
                    *failError = GetLastError();
                }
            }
        }
    } while (FindNextFileW(find, &data) != FALSE);
    FindClose(find);
    const bool removed = RemoveDirectoryW(path.c_str()) != FALSE ||
                         GetLastError() == ERROR_FILE_NOT_FOUND ||
                         GetLastError() == ERROR_PATH_NOT_FOUND;
    return ok && removed;
}

void DeleteLogDirectory() {
    const std::wstring localAppData = KnownFolder(FOLDERID_LocalAppData);
    if (localAppData.empty()) {
        return;
    }
    const std::wstring dir = JoinPath(localAppData, L"segah");
    if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) {
        RemoveTree(dir);
    }
}

void DeleteStagedInstallers() {
    wchar_t temp[MAX_PATH * 2]{};
    const DWORD length = GetTempPathW(MAX_PATH * 2, temp);
    if (length == 0 || length >= std::size(temp)) {
        return;
    }
    const std::wstring dir(temp, length);
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((dir + L"segah-setup-*.exe").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            DeleteFileW(JoinPath(dir, data.cFileName).c_str());
        }
    } while (FindNextFileW(find, &data) != FALSE);
    FindClose(find);
}

bool ReplaceFileRetry(const std::wstring& source, const std::wstring& dest);

bool WritePayload(const std::wstring& dir, float weight, const ProgressCallback& progress) {
    std::vector<PayloadEntry> entries;
    if (!ReadPayloadEntries(entries)) {
        log::Error(L"setup: embedded payload missing or corrupt");
        return false;
    }
    uint64_t total = 0;
    for (const PayloadEntry& entry : entries) {
        total += entry.data.size();
    }
    if (total == 0) {
        log::Error(L"setup: payload is empty");
        return false;
    }

    std::vector<std::wstring> names;
    names.reserve(entries.size());
    uint64_t done = 0;
    for (const PayloadEntry& entry : entries) {
        const std::wstring name = PayloadFileName(entry.name);
        const std::wstring dest = JoinPath(dir, name.c_str());
        const std::wstring temp = dest + L".new";
        HANDLE out = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                 FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out == INVALID_HANDLE_VALUE) {
            log::Error(L"setup: cannot create %s (error %lu)", temp.c_str(), GetLastError());
            return false;
        }
        DWORD written = 0;
        const bool ok =
            entry.data.empty() ||
            (WriteFile(out, entry.data.data(), static_cast<DWORD>(entry.data.size()), &written,
                       nullptr) &&
             written == entry.data.size());
        CloseHandle(out);
        if (!ok) {
            log::Error(L"setup: cannot write %s (error %lu)", temp.c_str(), GetLastError());
            DeleteFileW(temp.c_str());
            return false;
        }
        if (!ReplaceFileRetry(temp, dest)) {
            log::Error(L"setup: cannot replace %s (error %lu)", dest.c_str(), GetLastError());
            DeleteFileW(temp.c_str());
            return false;
        }
        names.push_back(name);
        done += entry.data.size();
        if (progress) {
            progress(weight * static_cast<float>(done) / static_cast<float>(total));
        }
    }

    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                continue;
            }
            if (wcscmp(data.cFileName, kUninstallExeName) == 0) {
                continue;
            }
            const auto known = std::find(names.begin(), names.end(), data.cFileName);
            if (known == names.end()) {
                DeleteFileRetry(JoinPath(dir, data.cFileName));
            }
        } while (FindNextFileW(find, &data) != FALSE);
        FindClose(find);
    }
    return true;
}

bool ReplaceFileRetry(const std::wstring& source, const std::wstring& dest) {
    for (int attempt = 0; attempt < 12; ++attempt) {
        if (MoveFileExW(source.c_str(), dest.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return true;
        }
        const DWORD err = GetLastError();
        if (err != ERROR_ACCESS_DENIED && err != ERROR_SHARING_VIOLATION &&
            err != ERROR_LOCK_VIOLATION) {
            SetLastError(err);
            return false;
        }
        Sleep(200);
    }
    return false;
}

void KillRunningApp() {
    for (int round = 0; round < 3; ++round) {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) {
            return;
        }
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        bool found = false;
        if (Process32FirstW(snapshot, &entry) != FALSE) {
            do {
                if (_wcsicmp(entry.szExeFile, kAppExeName) != 0) {
                    continue;
                }
                found = true;
                HANDLE process =
                    OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, entry.th32ProcessID);
                if (process == nullptr) {
                    continue;
                }
                TerminateProcess(process, 0);
                WaitForSingleObject(process, 5000);
                CloseHandle(process);
            } while (Process32NextW(snapshot, &entry) != FALSE);
        }
        CloseHandle(snapshot);
        if (!found) {
            return;
        }
        Sleep(300);
    }
}

bool SetRegistryString(const wchar_t* keyPath, const wchar_t* valueName,
                       const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, keyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        log::Error(L"setup: cannot open registry key %s (error %ld)", keyPath,
                  GetLastError());
        return false;
    }
    const LONG status =
        RegSetValueExW(key, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        log::Error(L"setup: cannot set registry %s\\%s (error %ld)", keyPath, valueName, status);
        return false;
    }
    return true;
}

bool SetRegistryDword(const wchar_t* keyPath, const wchar_t* valueName, DWORD value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, keyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        log::Error(L"setup: cannot open registry key %s (error %ld)", keyPath,
                  GetLastError());
        return false;
    }
    const LONG status = RegSetValueExW(key, valueName, 0, REG_DWORD,
                                       reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        log::Error(L"setup: cannot set registry %s\\%s (error %ld)", keyPath, valueName, status);
        return false;
    }
    return true;
}

bool DeleteRegistryKey(const wchar_t* keyPath) {
    return RegDeleteKeyW(HKEY_CURRENT_USER, keyPath) == ERROR_SUCCESS ||
           GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool DeleteRegistryValue(const wchar_t* keyPath, const wchar_t* valueName) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return true;
    }
    LONG status = RegDeleteValueW(key, valueName);
    RegCloseKey(key);
    if (status == ERROR_FILE_NOT_FOUND) {
        return true;
    }
    return status == ERROR_SUCCESS;
}

bool CreateShortcut(const std::wstring& shortcutPath, const std::wstring& target,
                    const std::wstring& workDir) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void**>(&link))) ||
        link == nullptr) {
        return false;
    }
    link->SetPath(target.c_str());
    link->SetWorkingDirectory(workDir.c_str());
    link->SetDescription(L"Segah - Windows taskbar date popover");
    link->SetIconLocation(target.c_str(), 0);

    IPersistFile* persist = nullptr;
    const bool ok =
        SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&persist))) &&
        persist != nullptr && SUCCEEDED(persist->Save(shortcutPath.c_str(), TRUE));
    if (persist != nullptr) {
        persist->Release();
    }
    link->Release();
    return ok;
}

bool CopySelf(const std::wstring& dest) {
    wchar_t self[MAX_PATH * 2]{};
    const DWORD length = GetModuleFileNameW(nullptr, self, static_cast<DWORD>(std::size(self)));
    if (length == 0 || length >= std::size(self)) {
        return false;
    }
    const std::wstring source(self, length);
    if (_wcsicmp(source.c_str(), dest.c_str()) == 0) {
        return true;
    }
    return CopyFileW(source.c_str(), dest.c_str(), FALSE) != 0;
}

std::wstring Quoted(const std::wstring& path) {
    return L"\"" + path + L"\"";
}

}

bool Install(HINSTANCE instance, const ProgressCallback& progress) {

    const HRESULT comInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    struct ComGuard {
        HRESULT status;
        ~ComGuard() {
            if (SUCCEEDED(status)) {
                CoUninitialize();
            }
        }
    } comGuard{comInit};

    const auto report = [&](float value) {
        if (progress) {
            progress(std::clamp(value, 0.0F, 1.0F));
        }
    };

    KillRunningApp();
    report(0.03F);

    const std::wstring dir = InstallDir();
    if (dir.empty() || !EnsureDirectory(dir)) {
        log::Error(L"setup: cannot resolve or create install dir (error %lu)", GetLastError());
        return false;
    }

    const std::wstring appExe = JoinPath(dir, kAppExeName);
    const std::wstring uninstallerExe = JoinPath(dir, kUninstallExeName);

    if (!WritePayload(dir, 0.72F, report)) {
        return false;
    }

    const int tailSteps = 4;
    int tailDone = 0;
    const auto tail = [&]() {
        ++tailDone;
        report(0.72F + 0.28F * (static_cast<float>(tailDone) / tailSteps));
    };

    if (!CopySelf(uninstallerExe)) {
        log::Error(L"setup: cannot copy self to %s (error %lu)", uninstallerExe.c_str(),
                  GetLastError());
    }
    tail();

    const std::wstring startMenuDir = KnownFolder(FOLDERID_StartMenu);
    bool shortcutsOk = true;
    if (startMenuDir.empty()) {
        log::Error(L"setup: Start Menu folder not found; shortcut skipped");
    } else {
        shortcutsOk &= CreateShortcut(JoinPath(JoinPath(startMenuDir, L"Programs"), kShortcutName),
                                      appExe, dir);
    }
    if (!shortcutsOk) {
        log::Error(L"setup: Start Menu shortcut creation failed");
    }
    tail();

    SetRegistryString(kRunKeyPath, kRunValueName, Quoted(appExe));
    SetRegistryDword(kSettingsKeyPath, kStartAtLogonValue, 1);
    tail();

    SetRegistryString(kUninstallKeyPath, L"DisplayName", kProductName);
    SetRegistryString(kUninstallKeyPath, L"DisplayVersion", kVersion);
    SetRegistryString(kUninstallKeyPath, L"Publisher", kPublisher);
    SetRegistryString(kUninstallKeyPath, L"InstallLocation", Quoted(dir));
    SetRegistryString(kUninstallKeyPath, L"DisplayIcon", appExe);
    SetRegistryString(kUninstallKeyPath, L"UninstallString",
                      Quoted(uninstallerExe) + L" /uninstall");
    SetRegistryDword(kUninstallKeyPath, L"NoModify", 1);
    SetRegistryDword(kUninstallKeyPath, L"NoRepair", 1);
    tail();

    report(1.0F);
    return true;
}

void Uninstall(const ProgressCallback& progress) {
    const auto report = [&](float value) {
        if (progress) {
            progress(std::clamp(value, 0.0F, 1.0F));
        }
    };

    KillRunningApp();
    report(0.15F);

    const std::wstring dir = InstallDir();

    const std::wstring desktopDir = KnownFolder(FOLDERID_Desktop);
    const std::wstring startMenuDir = KnownFolder(FOLDERID_StartMenu);
    if (!desktopDir.empty() &&
        !DeleteFileW(JoinPath(desktopDir, kShortcutName).c_str()) &&
        GetLastError() != ERROR_FILE_NOT_FOUND) {
        log::Error(L"setup: cannot delete desktop shortcut (error %lu)", GetLastError());
    }
    if (!startMenuDir.empty() &&
        !DeleteFileW(JoinPath(JoinPath(startMenuDir, L"Programs"), kShortcutName).c_str()) &&
        GetLastError() != ERROR_FILE_NOT_FOUND) {
        log::Error(L"setup: cannot delete start menu shortcut (error %lu)", GetLastError());
    }
    report(0.35F);

    DeleteRegistryValue(kRunKeyPath, kRunValueName);
    DeleteRegistryKey(kSettingsKeyPath);
    RegDeleteKeyW(HKEY_CURRENT_USER, kSettingsParentKeyPath);
    DeleteRegistryKey(kUninstallKeyPath);
    DeleteLogDirectory();
    DeleteStagedInstallers();
    report(0.55F);

    if (!dir.empty() && !RemoveTree(dir)) {
        log::Error(L"setup: cannot remove install dir %s", dir.c_str());
    }
    report(1.0F);
}

}
