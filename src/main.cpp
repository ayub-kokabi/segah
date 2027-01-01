#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <cwchar>

#include "app_messages.hpp"
#include "clock_app.hpp"
#include "log.hpp"

int WINAPI wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE previousInstance,
                    _In_ PWSTR commandLine,
                    _In_ int showCommand) {
    UNREFERENCED_PARAMETER(previousInstance);
    UNREFERENCED_PARAMETER(commandLine);
    UNREFERENCED_PARAMETER(showCommand);

    segah::log::InstallCrashHandlers();

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) {
        return 1;
    }

    HANDLE instanceMutex = CreateMutexW(nullptr, TRUE, segah::kInstanceMutexName);
    if (instanceMutex == nullptr) {
        if (SUCCEEDED(comResult)) {
            CoUninitialize();
        }
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(instanceMutex);
        if (SUCCEEDED(comResult)) {
            CoUninitialize();
        }
        return 0;
    }

    bool initialized = false;
    int result = 1;
    {
        segah::ClockApp app(instance);
        if (app.Initialize()) {
            initialized = true;
            result = app.Run();
        } else {
            segah::log::NotifyError(L"راه‌اندازی سه‌گاه ممکن نشد.");
        }
    }

    CloseHandle(instanceMutex);
    if (SUCCEEDED(comResult)) {
        CoUninitialize();
    }
    return initialized ? result : 1;
}
