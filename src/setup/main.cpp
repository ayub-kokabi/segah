#include <windows.h>

#include <objbase.h>
#include <shlobj.h>

#include <atomic>
#include <string>
#include <thread>

#include "install.hpp"
#include "setup_resources.hpp"
#include "splash.hpp"

namespace {

// The splash should stay on screen long enough for the fade-in and the bar
// animation to read even when the payload copy finishes instantly.
constexpr ULONGLONG kMinimumVisibleMs = 1400;

bool LaunchedFromCommandLine(const wchar_t* flag) {
    const wchar_t* commandLine = GetCommandLineW();
    if (commandLine == nullptr) {
        return false;
    }
    return std::wstring(commandLine).find(flag) != std::wstring::npos;
}

// The copied uninstaller is named uninstall.exe; running it directly (no
// /uninstall flag) must still trigger the uninstall path.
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
    // --after-install makes the app reveal its popover once so the user sees
    // it actually started; manual launches never pass this flag.
    ShellExecuteW(nullptr, L"open", exePath.c_str(), L"--after-install", nullptr,
                  SW_SHOWNOACTIVATE);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    const bool uninstall = LaunchedFromCommandLine(L"/uninstall") || IsUninstallImage();

    SplashWindow splash;
    if (!splash.Create(instance)) {
        if (uninstall) {
            segah::setup::Uninstall([](float) {});
        }
        return uninstall ? 0 : 1;
    }

    const ULONGLONG started = GetTickCount64();
    std::atomic<bool> installOk{false};
    std::thread worker([&splash, &installOk, instance, uninstall, started]() {
        if (uninstall) {
            segah::setup::Uninstall(
                [&splash](float progress) { splash.SetTargetProgress(progress); });
            installOk = true;
        } else {
            installOk = segah::setup::Install(
                instance, [&splash](float progress) { splash.SetTargetProgress(progress); });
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

    if (!uninstall) {
        if (!installOk.load()) {
            MessageBoxW(nullptr,
                        L"Segah could not finish installing.\n\n"
                        L"Close any open Segah window and run setup again. If your antivirus "
                        L"blocked setup.exe, add it to the allowed list first.",
                        L"Segah", MB_OK | MB_ICONERROR);
            return 1;
        }
        const std::wstring dir = InstallDir();
        if (!dir.empty()) {
            LaunchApp(dir + L"\\" + segah::setup::kAppExeName);
        }
    }
    return 0;
}
