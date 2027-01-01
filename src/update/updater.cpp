#include "updater.hpp"

#include <windows.h>

#include <bcrypt.h>
#include <shellapi.h>

#include <cstdio>
#include <vector>

#include "http.hpp"
#include "json.hpp"
#include "log.hpp"

namespace segah {
namespace {

constexpr wchar_t kLatestUrl[] =
    L"https://api.github.com/repos/ayub-kokabi/segah/releases/latest";

std::wstring ExePath() {
    wchar_t path[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH * 2);
    return path;
}

struct SemVer {
    int part[3]{};
    bool pre = false;
    bool valid = false;
};

SemVer ParseSemVer(std::wstring text) {
    SemVer v;
    if (!text.empty() && (text[0] == L'v' || text[0] == L'V')) text.erase(0, 1);
    v.valid = swscanf_s(text.c_str(), L"%d.%d.%d", &v.part[0], &v.part[1], &v.part[2]) == 3;
    v.pre = text.substr(0, text.find(L'+')).find(L'-') != std::wstring::npos;
    return v;
}

bool IsNewer(const SemVer& a, const SemVer& b) {
    for (int i = 0; i < 3; ++i) {
        if (a.part[i] != b.part[i]) return a.part[i] > b.part[i];
    }
    return b.pre && !a.pre;
}

SemVer CurrentVersion() {
    SemVer v;
    const std::wstring path = ExePath();
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (size == 0 || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length)) {
        return v;
    }
    v.part[0] = HIWORD(info->dwFileVersionMS);
    v.part[1] = LOWORD(info->dwFileVersionMS);
    v.part[2] = HIWORD(info->dwFileVersionLS);
    v.valid = true;
    return v;
}

std::wstring Text(const JsonValue& object, const wchar_t* key) {
    const JsonValue* value = object.Find(key);
    return value != nullptr && value->kind == JsonValue::Kind::String ? value->string
                                                                      : std::wstring();
}

bool DigestMatches(const std::string& data, const std::string& digest) {
    if (digest.empty()) return false;
    unsigned char hash[32]{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                   reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                   static_cast<ULONG>(data.size()), hash, sizeof(hash)) != 0) {
        return false;
    }
    std::string actual = "sha256:";
    for (unsigned char byte : hash) {
        char hex[3];
        std::snprintf(hex, sizeof(hex), "%02x", byte);
        actual += hex;
    }
    return actual == digest;
}

}

Updater::~Updater() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
}

UpdateStatus Updater::Status() const {
    std::lock_guard<std::mutex> const lock(mutex_);
    UpdateStatus status = status_;
    status.progress = progress_.load();
    return status;
}

void Updater::Tick() {
    const ULONGLONG now = GetTickCount64();
    if (busy_ || now < nextCheck_) return;
    const UpdateState state = Status().state;
    if (state == UpdateState::Downloading || state == UpdateState::Ready) return;
    nextCheck_ = now + 10ULL * 60 * 1000;
    if (worker_.joinable()) worker_.join();
    busy_ = true;
    worker_ = std::thread([this] {
        Check();
        busy_ = false;
    });
}

void Updater::Check() {
    std::string body;
    JsonValue root;
    if (!HttpGet(kLatestUrl, body, 1024 * 1024, &stop_) || !JsonReader(body).Read(root)) return;

    const SemVer latest = ParseSemVer(Text(root, L"tag_name"));
    const SemVer current = CurrentVersion();
    if (!latest.valid || !current.valid) return;

    UpdateStatus found;
    if (IsNewer(latest, current)) {
        found.state = UpdateState::Available;
        found.version = std::to_wstring(latest.part[0]) + L"." + std::to_wstring(latest.part[1]) +
                        L"." + std::to_wstring(latest.part[2]);
        const std::wstring notes = Text(root, L"html_url");
        if (notes.rfind(L"https://github.com/", 0) == 0) found.notesUrl = notes;
        const std::wstring assetName = L"setup-" + found.version + L".exe";
        const JsonValue* assets = root.Find(L"assets");
        if (assets != nullptr && assets->kind == JsonValue::Kind::Array) {
            for (const JsonValue& asset : assets->array) {
                if (Text(asset, L"name") != assetName) continue;
                found.downloadUrl = Text(asset, L"browser_download_url");
                for (wchar_t c : Text(asset, L"digest")) {
                    found.digest.push_back(static_cast<char>(c));
                }
            }
        }
    }
    nextCheck_ = GetTickCount64() + 6ULL * 60 * 60 * 1000;
    std::lock_guard<std::mutex> const lock(mutex_);
    status_ = found;
}

void Updater::Install() {
    const UpdateStatus target = Status();
    if (busy_ || target.downloadUrl.empty() ||
        (target.state != UpdateState::Available && target.state != UpdateState::Failed)) {
        return;
    }
    if (worker_.joinable()) worker_.join();
    {
        std::lock_guard<std::mutex> const lock(mutex_);
        status_.state = UpdateState::Downloading;
    }
    busy_ = true;
    worker_ = std::thread([this, target] {
        Download(target);
        busy_ = false;
    });
}

void Updater::Download(UpdateStatus target) {
    std::string data;
    progress_.store(0);
    const std::function<void(size_t, size_t)> onProgress =
        [this](size_t received, size_t total) {
            progress_.store(total != 0 ? static_cast<int>(received * 100 / total) : -1);
        };
    bool ok = HttpGet(target.downloadUrl, data, 96 * 1024 * 1024, &stop_, &onProgress) &&
              data.size() > 2 && data[0] == 'M' && data[1] == 'Z' &&
              DigestMatches(data, target.digest);
    std::wstring staged;
    if (ok) {
        wchar_t temp[MAX_PATH * 2]{};
        const DWORD tempLength = GetTempPathW(MAX_PATH * 2, temp);
        if (tempLength == 0 || tempLength >= MAX_PATH * 2) {
            ok = false;
        } else {
            staged = std::wstring(temp, tempLength) + L"segah-setup-" + target.version + L".exe";
            HANDLE file = CreateFileW(staged.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
            DWORD written = 0;
            ok = file != INVALID_HANDLE_VALUE &&
                 WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written,
                           nullptr) &&
                 written == data.size();
            if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        }
    }
    std::lock_guard<std::mutex> const lock(mutex_);
    if (ok) {
        status_.stagedPath = std::move(staged);
    }
    status_.state = ok ? UpdateState::Ready : UpdateState::Failed;
    if (ok) {
        progress_.store(100);
    } else {
        log::Error(L"update: download or verification failed for setup-%s.exe",
                  target.version.c_str());
    }
}

bool Updater::Apply() {
    const UpdateStatus target = Status();
    if (target.stagedPath.empty()) {
        return false;
    }
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", target.stagedPath.c_str(),
                                                L"", nullptr, SW_SHOWNORMAL)) <= 32) {
        log::Error(L"update: cannot launch installer %s (error %lu)", target.stagedPath.c_str(),
                  GetLastError());
        std::lock_guard<std::mutex> const lock(mutex_);
        status_.state = UpdateState::Failed;
        return false;
    }
    return true;
}

}
