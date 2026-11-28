#include "settings.hpp"

#include <winreg.h>

#include <algorithm>
#include <cwchar>
#include <iterator>

namespace segah {
namespace {

constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"Segah";

std::wstring QuotedExecutablePath() {
    wchar_t buffer[MAX_PATH * 2]{};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) {
        return {};
    }
    return L"\"" + std::wstring(buffer, length) + L"\"";
}

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD fallback) {
    DWORD value = fallback;
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &bytes) !=
            ERROR_SUCCESS ||
        type != REG_DWORD || bytes != sizeof(value)) {
        return fallback;
    }
    return value;
}

std::wstring ReadString(HKEY key, const wchar_t* name, const std::wstring& fallback) {
    wchar_t buffer[128]{};
    DWORD bytes = sizeof(buffer);
    DWORD type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer), &bytes) !=
            ERROR_SUCCESS ||
        type != REG_SZ || bytes < sizeof(wchar_t)) {
        return fallback;
    }
    buffer[(std::min)(static_cast<size_t>(bytes / sizeof(wchar_t)), std::size(buffer) - 1)] = L'\0';
    return buffer;
}

void WriteDword(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void WriteString(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

int ClampInt(int value, int minimum, int maximum) {
    return (std::max)(minimum, (std::min)(maximum, value));
}

}  // namespace

AppSettings LoadSettings() {
    AppSettings settings;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKeyPath, 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS) {
        return settings;
    }

    settings.startAtLogon = ReadDword(key, L"StartAtLogon", 1) != 0;
    const int theme = static_cast<int>(ReadDword(key, L"ThemeMode", 0));
    settings.themeMode = theme == 1 ? ThemeMode::Light
                                    : (theme == 2 ? ThemeMode::Dark : ThemeMode::System);
    settings.accent = ClampInt(static_cast<int>(ReadDword(key, L"Accent", 0)), 0, 4);
    settings.fontFamily = ReadString(key, L"FontFamily", L"Vazirmatn");
    if (settings.fontFamily != L"Vazirmatn" && settings.fontFamily != L"Segoe UI") {
        settings.fontFamily = L"Vazirmatn";
    }
    settings.scalePercent = ClampInt(static_cast<int>(ReadDword(key, L"ScalePercent", 100)), 60, 150);
    settings.showJalali = ReadDword(key, L"ShowJalali", 1) != 0;
    settings.showGregorian = ReadDword(key, L"ShowGregorian", 1) != 0;
    settings.showHijri = ReadDword(key, L"ShowHijri", 1) != 0;
    settings.showOccasions = ReadDword(key, L"ShowOccasions", 1) != 0;
    settings.showHoliday = ReadDword(key, L"ShowHoliday", 1) != 0;
    settings.hoverDelayMs =
        ClampInt(static_cast<int>(ReadDword(key, L"HoverDelayMs", 500)), 0, 2000);

    RegCloseKey(key);

    // A card with no date row is not useful, so a corrupted combination falls
    // back to the local Jalali row rather than showing an empty popover.
    if (!settings.showJalali && !settings.showGregorian && !settings.showHijri) {
        settings.showJalali = true;
    }
    return settings;
}

void SaveSettings(const AppSettings& settings) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return;
    }

    WriteDword(key, L"StartAtLogon", settings.startAtLogon ? 1 : 0);
    WriteDword(key, L"ThemeMode", static_cast<DWORD>(settings.themeMode));
    WriteDword(key, L"Accent", static_cast<DWORD>(ClampInt(settings.accent, 0, 4)));
    WriteString(key, L"FontFamily", settings.fontFamily);
    WriteDword(key, L"ScalePercent",
               static_cast<DWORD>(ClampInt(settings.scalePercent, 60, 150)));
    WriteDword(key, L"ShowJalali", settings.showJalali ? 1 : 0);
    WriteDword(key, L"ShowGregorian", settings.showGregorian ? 1 : 0);
    WriteDword(key, L"ShowHijri", settings.showHijri ? 1 : 0);
    WriteDword(key, L"ShowOccasions", settings.showOccasions ? 1 : 0);
    WriteDword(key, L"ShowHoliday", settings.showHoliday ? 1 : 0);
    WriteDword(key, L"HoverDelayMs",
               static_cast<DWORD>(ClampInt(settings.hoverDelayMs, 0, 2000)));
    RegCloseKey(key);

    SetStartupEntry(settings.startAtLogon);
}

bool StartupEntryEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t value[1024]{};
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, kRunValueName, nullptr, &type,
                                         reinterpret_cast<BYTE*>(value), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_SZ) {
        return false;
    }
    const std::wstring command = QuotedExecutablePath();
    return !command.empty() && command == value;
}

bool SetStartupEntry(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG status = ERROR_SUCCESS;
    const std::wstring command = QuotedExecutablePath();
    if (!enabled) {
        status = RegDeleteValueW(key, kRunValueName);
        if (status == ERROR_FILE_NOT_FOUND) {
            status = ERROR_SUCCESS;
        }
    } else if (command.empty()) {
        status = ERROR_INVALID_PARAMETER;
    } else {
        status = RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(command.c_str()),
                                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

bool SystemUsesDarkTheme() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD value = ReadDword(key, L"AppsUseLightTheme", 1);
    RegCloseKey(key);
    return value == 0;
}

const wchar_t* ThemeModeName(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Light:
            return L"روشن";
        case ThemeMode::Dark:
            return L"تیره";
        default:
            return L"خودکار (هماهنگ با ویندوز)";
    }
}

const wchar_t* AccentName(int index) {
    static const wchar_t* const kNames[] = {
        L"کهربایی",
        L"آبی",
        L"فیروزه‌ای",
        L"گلبهی",
        L"بنفش",
    };
    if (index < 0 || index >= static_cast<int>(std::size(kNames))) {
        return kNames[0];
    }
    return kNames[index];
}

const wchar_t* FontName(const std::wstring& family) {
    return family == L"Segoe UI" ? L"سگوئی UI (سیستم)" : L"وزیرمتن";
}

}  // namespace segah