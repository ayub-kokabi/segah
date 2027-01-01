#pragma once

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace segah {

enum class UpdateState { None, Available, Downloading, Ready, Failed };

struct UpdateStatus {
    UpdateState state = UpdateState::None;
    std::wstring version;
    std::wstring notesUrl;
    std::wstring downloadUrl;
    std::wstring stagedPath;
    std::string digest;
    int progress = -1;
};

class Updater {
public:
    ~Updater();
    void Tick();
    void Install();
    bool Apply();
    UpdateStatus Status() const;

private:
    void Check();
    void Download(UpdateStatus target);

    mutable std::mutex mutex_;
    UpdateStatus status_;
    std::thread worker_;
    std::atomic<bool> busy_{false};
    std::atomic<bool> stop_{false};
    std::atomic<int> progress_{-1};
    ULONGLONG nextCheck_ = 0;
};

}
