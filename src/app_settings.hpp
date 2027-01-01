#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace segah {

enum class ThemeMode : std::uint8_t {
    Light = 0,
    Dark = 1,
    System = 2,
    SunriseSunset = 3,
};

struct AppSettings {

    bool holidaysOnly = false;

    bool prayerTimes = false;
    bool showHijri = false;
    bool startAtLogon = true;
    ThemeMode theme = ThemeMode::SunriseSunset;

    std::wstring cityName;
};

void ApplyStartupEntry(bool enabled);

class SettingsStore {
public:
    bool Load(AppSettings& out) const;
    bool Save(const AppSettings& settings) const;
};

}
