#include <windows.h>

#include <objbase.h>
#include <shlobj.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "install.hpp"
#include "log.hpp"
#include "setup_resources.hpp"
#include "splash.hpp"

namespace {

constexpr ULONGLONG kMinimumVisibleMs = 1400;

bool LaunchedFromCommandLine(const wchar_t* flag) {
    const wchar_t* commandLine = GetCommandLineW();
    if (commandLine == nullptr) {
        return false;
    }
    return std::wstring(commandLine).find(flag) != std::wstring::npos;
}

bool IsUninstallImage() {
    wchar_t path[MAX_PATH * 2]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (length == 0 || length >= std::size(path)) {
        return false;
    }
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name != nullptr ? name + 1 : path;
    return _wcsicmp(name, L"uninstall.exe") == 0;
}

std::wstring InstallDir() {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &path)) ||
        path == nullptr) {
        return {};
    }
    std::wstring dir(path);
    CoTaskMemFree(path);
    dir += L"\\Programs\\segah";
    return dir;
}

void LaunchApp(const std::wstring& exePath) {

    ShellExecuteW(nullptr, L"open", exePath.c_str(), L"--after-install", nullptr,
                  SW_SHOWNOACTIVATE);
}

bool RelaunchUninstallerFromTemp() {
    wchar_t self[MAX_PATH * 2]{};
    const DWORD selfLength = GetModuleFileNameW(nullptr, self, static_cast<DWORD>(std::size(self)));
    wchar_t temp[MAX_PATH * 2]{};
    const DWORD tempLength = GetTempPathW(static_cast<DWORD>(std::size(temp)), temp);
    if (selfLength == 0 || selfLength >= std::size(self) || tempLength == 0 ||
        tempLength >= std::size(temp)) {
        return false;
    }
    const std::wstring target = std::wstring(temp, tempLength) + L"segah-setup-uninstall.exe";
    if (!CopyFileW(self, target.c_str(), FALSE)) {
        return false;
    }
    std::wstring command = L"\"" + target + L"\" /uninstall";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(target.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, temp,
                        &startup, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    segah::log::InstallCrashHandlers();
    const bool uninstall = LaunchedFromCommandLine(L"/uninstall") || IsUninstallImage();
    const bool quiet = LaunchedFromCommandLine(L"/quiet");

    if (uninstall && IsUninstallImage() && RelaunchUninstallerFromTemp()) {
        return 0;
    }

    if (quiet && !uninstall) {
        const bool ok = segah::setup::Install(instance, [](float) {});
        if (ok) {
            const std::wstring dir = InstallDir();
            if (!dir.empty()) {
                LaunchApp(dir + L"\\" + segah::setup::kAppExeName);
            }
        } else {
            segah::log::NotifyError(L"نصب سه‌گاه با خطا متوقف شد.");
        }
        return 0;
    }

    SplashWindow splash;
    if (!splash.Create(instance)) {
        if (uninstall) {
            segah::setup::Uninstall([](float) {});
        }
        return uninstall ? 0 : 1;
    }

    std::atomic<bool> installOk{uninstall};
    const ULONGLONG started = GetTickCount64();
    std::thread worker([&splash, instance, uninstall, started, &installOk]() {
        if (uninstall) {
            segah::setup::Uninstall(
                [&splash](float progress) { splash.SetTargetProgress(progress); });
        } else {
            installOk = segah::setup::Install(
                instance, [&splash](float progress) { splash.SetTargetProgress(progress); });
            if (!installOk) {
                segah::log::NotifyError(L"نصب سه‌گاه با خطا متوقف شد.");
            }
        }
        const ULONGLONG elapsed = GetTickCount64() - started;
        if (elapsed < kMinimumVisibleMs) {
            Sleep(static_cast<DWORD>(kMinimumVisibleMs - elapsed));
        }
        splash.Finish();
    });
    worker.detach();

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    splash.Destroy();

    if (!uninstall && installOk) {
        const std::wstring dir = InstallDir();
        if (!dir.empty()) {
            LaunchApp(dir + L"\\" + segah::setup::kAppExeName);
        }
    }
    return 0;
}
