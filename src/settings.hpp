#pragma once

#include <windows.h>

#include <string>

namespace segah {

enum class ThemeMode : int {
    System = 0,
    Light = 1,
    Dark = 2,
};

// Everything the user can change from the settings window. The defaults are
// deliberately the values a fresh install starts with: Vazirmatn, the full
// date card, occasions on, a 500 ms hover delay and automatic startup.
struct AppSettings {
    bool startAtLogon = true;
    ThemeMode themeMode = ThemeMode::System;
    int accent = 0;
    std::wstring fontFamily = L"Vazirmatn";
    int scalePercent = 100;
    bool showJalali = true;
    bool showGregorian = true;
    bool showHijri = true;
    bool showOccasions = true;
    bool showHoliday = true;
    int hoverDelayMs = 500;
};

inline constexpr wchar_t kSettingsKeyPath[] = L"Software\\AyubSoftware\\Segah";

AppSettings LoadSettings();
void SaveSettings(const AppSettings& settings);

bool StartupEntryEnabled();
bool SetStartupEntry(bool enabled);

bool SystemUsesDarkTheme();

const wchar_t* ThemeModeName(ThemeMode mode);
const wchar_t* AccentName(int index);
const wchar_t* FontName(const std::wstring& family);

}  // namespace segah
