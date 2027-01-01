#pragma once

#include <windows.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace segah {

struct ClockPlacement {
    RECT clock{};
    RECT monitor{};
    HWND taskbarWindow = nullptr;
    UINT dpi = 96;
    bool valid = false;
    bool taskbarVisible = true;
};

class TaskbarClockLocator {
public:
    TaskbarClockLocator();
    ~TaskbarClockLocator();

    TaskbarClockLocator(const TaskbarClockLocator&) = delete;
    TaskbarClockLocator& operator=(const TaskbarClockLocator&) = delete;

    void Start();
    void Stop();

    std::vector<ClockPlacement> Placements() const;

private:
    struct Impl;

    void Run();

    std::unique_ptr<Impl> impl_;
    mutable std::mutex mutex_;
    std::vector<ClockPlacement> placements_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> started_{false};
};

}
