#include "taskbar_clock_locator.hpp"

#include <UIAutomationClient.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cwchar>
#include <vector>

namespace segah {
namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kTaskbarClass[] = L"Shell_TrayWnd";
constexpr wchar_t kTrayNotifyClass[] = L"TrayNotifyWnd";
constexpr wchar_t kClockAutomationClass[] = L"SystemTray.OmniButton";

bool IsPlausibleClockRect(const RECT& candidate, const RECT& taskbar) {
    const int width = candidate.right - candidate.left;
    const int height = candidate.bottom - candidate.top;
    if (width < 20 || height < 20 || width > 500 || height > 160) {
        return false;
    }

    RECT intersection{};
    if (IntersectRect(&intersection, &candidate, &taskbar) == 0) {
        return false;
    }

    const auto candidateArea = static_cast<int64_t>(width) * height;
    const auto visibleArea = static_cast<int64_t>(intersection.right - intersection.left) *
                             (intersection.bottom - intersection.top);
    return candidateArea > 0 && visibleArea * 2 >= candidateArea;
}

bool IsTaskbarMostlyVisible(const RECT& taskbar, const RECT& monitor) {
    RECT intersection{};
    if (IntersectRect(&intersection, &taskbar, &monitor) == 0) {
        return false;
    }

    const auto taskbarArea =
        static_cast<int64_t>(taskbar.right - taskbar.left) * (taskbar.bottom - taskbar.top);
    const auto visibleArea = static_cast<int64_t>(intersection.right - intersection.left) *
                             (intersection.bottom - intersection.top);
    return taskbarArea > 0 && visibleArea * 2 >= taskbarArea;
}

UINT DpiForWindowSafe(HWND window) {
    const UINT dpi = GetDpiForWindow(window);
    return dpi == 0 ? 96 : dpi;
}

bool IsWindows10() {
    static const bool result = [] {
        using Fn = LONG(WINAPI*)(OSVERSIONINFOW*);
        const auto get = reinterpret_cast<Fn>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        OSVERSIONINFOW info{};
        info.dwOSVersionInfoSize = sizeof(info);
        return get != nullptr && get(&info) == 0 && info.dwBuildNumber < 22000;
    }();
    return result;
}

bool GetClockRectWin10(HWND taskbar, const RECT& taskbarRect, RECT& result) {
    HWND notify = FindWindowExW(taskbar, nullptr, L"TrayNotifyWnd", nullptr);
    HWND clock = notify != nullptr
                     ? FindWindowExW(notify, nullptr, L"TrayClockWClass", nullptr)
                     : FindWindowExW(taskbar, nullptr, L"ClockButton", nullptr);
    return clock != nullptr && IsWindowVisible(clock) && GetWindowRect(clock, &result) &&
           IsPlausibleClockRect(result, taskbarRect);
}

BOOL CALLBACK CollectTaskbarsProc(HWND window, LPARAM lParam) {
    auto* list = reinterpret_cast<std::vector<HWND>*>(lParam);
    wchar_t className[64]{};
    if (GetClassNameW(window, className, static_cast<int>(std::size(className))) > 0 &&
        (wcscmp(className, kTaskbarClass) == 0 ||
         (IsWindows10() && wcscmp(className, L"Shell_SecondaryTrayWnd") == 0))) {
        list->push_back(window);
    }
    return TRUE;
}

bool GetClockRectFromNotifyWindow(HWND taskbar, const RECT& taskbarRect, RECT& result) {
    HWND notify = FindWindowExW(taskbar, nullptr, kTrayNotifyClass, nullptr);
    if (notify == nullptr) {
        return false;
    }

    RECT notifyRect{};
    if (GetWindowRect(notify, &notifyRect) == 0) {
        return false;
    }

    const UINT dpi = DpiForWindowSafe(taskbar);
    const int showDesktopStrip = std::max(8, MulDiv(12, static_cast<int>(dpi), 96));
    const int clockWidth = std::max(50, MulDiv(70, static_cast<int>(dpi), 96));

    if (taskbarRect.right - taskbarRect.left >= taskbarRect.bottom - taskbarRect.top) {
        result.left = notifyRect.right - showDesktopStrip - clockWidth;
        result.top = notifyRect.top;
        result.right = notifyRect.right - showDesktopStrip;
        result.bottom = notifyRect.bottom;
    } else {
        const int clockHeight = std::max(50, MulDiv(70, static_cast<int>(dpi), 96));
        result.left = notifyRect.left;
        result.top = notifyRect.bottom - showDesktopStrip - clockHeight;
        result.right = notifyRect.right;
        result.bottom = notifyRect.bottom - showDesktopStrip;
    }

    return IsPlausibleClockRect(result, taskbarRect);
}

}

struct TaskbarClockLocator::Impl {
    ComPtr<IUIAutomation> automation;
    ComPtr<IUIAutomationCondition> clockCondition;

    struct CachedTaskbar {
        HWND hwnd = nullptr;
        ComPtr<IUIAutomationElement> root;
        ComPtr<IUIAutomationElement> clock;
    };
    std::vector<CachedTaskbar> taskbars;
};

TaskbarClockLocator::TaskbarClockLocator() : impl_(std::make_unique<Impl>()) {}

TaskbarClockLocator::~TaskbarClockLocator() {
    Stop();
}

void TaskbarClockLocator::Start() {
    if (started_.exchange(true)) {
        return;
    }
    stop_.store(false);
    thread_ = std::thread(&TaskbarClockLocator::Run, this);
}

void TaskbarClockLocator::Stop() {
    stop_.store(true);
    if (thread_.joinable()) {
        thread_.join();
    }
    started_.store(false);
}

std::vector<ClockPlacement> TaskbarClockLocator::Placements() const {
    std::lock_guard<std::mutex> const lock(mutex_);
    return placements_;
}

void TaskbarClockLocator::Run() {
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool comInitialized = SUCCEEDED(comResult);

    auto ensureAutomation = [this]() -> bool {
        if (impl_->automation) {
            return true;
        }
        ComPtr<IUIAutomation> automation;
        const HRESULT hr = CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                            IID_PPV_ARGS(automation.ReleaseAndGetAddressOf()));
        if (FAILED(hr) || !automation) {
            return false;
        }

        VARIANT propertyValue;
        VariantInit(&propertyValue);
        propertyValue.vt = VT_BSTR;
        propertyValue.bstrVal = SysAllocString(kClockAutomationClass);
        if (propertyValue.bstrVal == nullptr) {
            VariantClear(&propertyValue);
            return false;
        }

        ComPtr<IUIAutomationCondition> condition;
        const HRESULT conditionResult = automation->CreatePropertyCondition(
            UIA_ClassNamePropertyId, propertyValue, condition.ReleaseAndGetAddressOf());
        VariantClear(&propertyValue);
        if (FAILED(conditionResult) || !condition) {
            return false;
        }

        impl_->automation = std::move(automation);
        impl_->clockCondition = std::move(condition);
        return true;
    };

    auto const publish = [this](std::vector<ClockPlacement> value) {
        std::lock_guard<std::mutex> const lock(mutex_);
        placements_ = std::move(value);
    };

    auto const locateClock = [&](Impl::CachedTaskbar& cached, const RECT& taskbarRect,
                                 ClockPlacement& placement) {
        if (!comInitialized || !ensureAutomation()) {
            return false;
        }
        if (cached.hwnd != placement.taskbarWindow) {
            cached.hwnd = placement.taskbarWindow;
            cached.root.Reset();
            cached.clock.Reset();
        }
        if (!cached.root) {
            impl_->automation->ElementFromHandle(cached.hwnd, cached.root.ReleaseAndGetAddressOf());
        }
        if (!cached.root) {
            return false;
        }

        RECT clockRect{};
        bool clockValid = false;
        if (cached.clock && SUCCEEDED(cached.clock->get_CurrentBoundingRectangle(&clockRect)) &&
            IsPlausibleClockRect(clockRect, taskbarRect)) {
            clockValid = true;
        } else {
            cached.clock.Reset();
        }

        if (!clockValid) {
            ComPtr<IUIAutomationElementArray> elements;
            if (SUCCEEDED(cached.root->FindAll(TreeScope_Descendants, impl_->clockCondition.Get(),
                                               elements.ReleaseAndGetAddressOf())) &&
                elements) {
                int count = 0;
                elements->get_Length(&count);
                ComPtr<IUIAutomationElement> best;
                RECT bestRect{};
                for (int i = 0; i < count; ++i) {
                    ComPtr<IUIAutomationElement> candidate;
                    if (FAILED(elements->GetElement(i, candidate.ReleaseAndGetAddressOf())) ||
                        !candidate) {
                        continue;
                    }
                    RECT candidateRect{};
                    if (FAILED(candidate->get_CurrentBoundingRectangle(&candidateRect)) ||
                        !IsPlausibleClockRect(candidateRect, taskbarRect)) {
                        continue;
                    }
                    if (!best || candidateRect.right > bestRect.right) {
                        best = candidate;
                        bestRect = candidateRect;
                    }
                }
                if (best) {
                    cached.clock = std::move(best);
                    clockRect = bestRect;
                    clockValid = true;
                }
            }
        }

        if (!clockValid) {
            return false;
        }
        placement.clock = clockRect;
        return true;
    };

    bool firstPass = true;
    while (!stop_.load()) {
        std::vector<ClockPlacement> found;

        std::vector<HWND> taskbarWindows;
        EnumWindows(CollectTaskbarsProc, reinterpret_cast<LPARAM>(&taskbarWindows));

        for (HWND taskbar : taskbarWindows) {
            ClockPlacement placement;
            placement.taskbarWindow = taskbar;

            RECT taskbarRect{};
            MONITORINFO monitorInfo{};
            monitorInfo.cbSize = sizeof(monitorInfo);
            if ((GetWindowRect(taskbar, &taskbarRect) == 0) ||
                (GetMonitorInfoW(MonitorFromWindow(taskbar, MONITOR_DEFAULTTONEAREST),
                                 &monitorInfo) == 0)) {
                continue;
            }

            const UINT dpi = DpiForWindowSafe(taskbar);
            Impl::CachedTaskbar* cached = nullptr;
            for (Impl::CachedTaskbar& entry : impl_->taskbars) {
                if (entry.hwnd == taskbar) {
                    cached = &entry;
                    break;
                }
            }
            if (cached == nullptr) {
                impl_->taskbars.push_back(Impl::CachedTaskbar{});
                cached = &impl_->taskbars.back();
                cached->hwnd = taskbar;
            }

            bool located = false;
            if (IsWindows10()) {
                located = GetClockRectWin10(taskbar, taskbarRect, placement.clock);
            }
            if (!located && !firstPass) {
                located = locateClock(*cached, taskbarRect, placement);
            }
            if (!located && GetClockRectFromNotifyWindow(taskbar, taskbarRect, placement.clock)) {
                located = true;
            }
            if (!located) {
                continue;
            }

            placement.monitor = monitorInfo.rcMonitor;
            placement.dpi = dpi;
            placement.valid = true;
            placement.taskbarVisible = IsTaskbarMostlyVisible(taskbarRect, monitorInfo.rcMonitor);
            found.push_back(std::move(placement));
        }

        impl_->taskbars.erase(
            std::remove_if(impl_->taskbars.begin(), impl_->taskbars.end(),
                           [&taskbarWindows](const Impl::CachedTaskbar& entry) {
                               return std::find(taskbarWindows.begin(), taskbarWindows.end(),
                                                entry.hwnd) == taskbarWindows.end();
                           }),
            impl_->taskbars.end());

        publish(std::move(found));
        firstPass = false;

        for (int i = 0; i < 8 && !stop_.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
        }
    }

    for (Impl::CachedTaskbar& entry : impl_->taskbars) {
        entry.clock.Reset();
        entry.root.Reset();
    }
    impl_->taskbars.clear();
    impl_->clockCondition.Reset();
    impl_->automation.Reset();
    if (comInitialized) {
        CoUninitialize();
    }
}

}
