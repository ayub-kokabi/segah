#include "app_settings.hpp"

#include <winreg.h>

#include <cwchar>

namespace segah {
namespace {

constexpr wchar_t kSettingsKeyPath[] = L"Software\\AyubSoftware\\Segah";
constexpr wchar_t kHolidaysOnlyValue[] = L"HolidaysOnly";
constexpr wchar_t kPrayerTimesValue[] = L"PrayerTimes";
constexpr wchar_t kShowHijriValue[] = L"ShowHijri";
constexpr wchar_t kHijriDisabledLegacyValue[] = L"HijriDisabled";
constexpr wchar_t kStartAtLogonValue[] = L"StartAtLogon";
constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"Segah";
constexpr wchar_t kThemeValue[] = L"Theme";
constexpr wchar_t kCityNameValue[] = L"CityName";

bool ReadDword(HKEY key, const wchar_t* name, DWORD& value) {
    DWORD type = 0;
    DWORD bytes = sizeof(value);
    return RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &bytes) ==
               ERROR_SUCCESS &&
           type == REG_DWORD && bytes == sizeof(value);
}

bool ReadString(HKEY key, const wchar_t* name, std::wstring& value) {
    wchar_t buffer[256]{};
    DWORD bytes = sizeof(buffer);
    DWORD type = 0;
    const LONG status =
        RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer), &bytes);
    if (status != ERROR_SUCCESS || type != REG_SZ) {
        return false;
    }
    value.assign(buffer);
    return true;
}

}

void ApplyStartupEntry(bool enabled) {
    wchar_t path[MAX_PATH * 2]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH * 2);
    HKEY key = nullptr;
    if (length == 0 || length >= MAX_PATH * 2 ||
        RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    if (enabled) {
        const std::wstring command = L"\"" + std::wstring(path, length) + L"\"";
        RegSetValueExW(key, kRunValueName, 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(command.c_str()),
                       static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kRunValueName);
    }
    RegCloseKey(key);
}

bool SettingsStore::Load(AppSettings& out) const {
    AppSettings settings;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKeyPath, 0, KEY_QUERY_VALUE, &key) ==
        ERROR_SUCCESS) {
        DWORD value = 0;
        if (ReadDword(key, kHolidaysOnlyValue, value)) {
            settings.holidaysOnly = value != 0;
        }
        if (ReadDword(key, kPrayerTimesValue, value)) {
            settings.prayerTimes = value != 0;
        }
        if (ReadDword(key, kShowHijriValue, value)) {
            settings.showHijri = value != 0;
        } else if (ReadDword(key, kHijriDisabledLegacyValue, value)) {
            settings.showHijri = value == 0;
        }
        if (ReadDword(key, kStartAtLogonValue, value)) {
            settings.startAtLogon = value != 0;
        }
        if (ReadDword(key, kThemeValue, value) && value <= 3) {
            settings.theme = static_cast<ThemeMode>(value);
        }
        ReadString(key, kCityNameValue, settings.cityName);
        RegCloseKey(key);
    }
    out = settings;
    return true;
}

bool SettingsStore::Save(const AppSettings& settings) const {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const auto writeDword = [&](const wchar_t* name, DWORD value) {
        RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value),
                       sizeof(value));
    };
    const auto writeString = [&](const wchar_t* name, const std::wstring& text) {
        RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(text.c_str()),
                       static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
    };
    writeDword(kHolidaysOnlyValue, settings.holidaysOnly ? 1 : 0);
    writeDword(kPrayerTimesValue, settings.prayerTimes ? 1 : 0);
    writeDword(kShowHijriValue, settings.showHijri ? 1 : 0);
    RegDeleteValueW(key, kHijriDisabledLegacyValue);
    writeDword(kThemeValue, static_cast<DWORD>(settings.theme));
    writeString(kCityNameValue, settings.cityName);
    writeDword(kStartAtLogonValue, settings.startAtLogon ? 1 : 0);
    ApplyStartupEntry(settings.startAtLogon);
    RegCloseKey(key);
    return true;
}

}
