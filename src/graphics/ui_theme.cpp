#include "ui_theme.hpp"

#include <winreg.h>

#include "d2d_paint.hpp"

namespace segah {
namespace {

const UiPalette kLight = {
    Color(255, 253, 248),
    Color(246, 240, 229),
    Color(221, 211, 196),
    Color(37, 33, 28),
    Color(122, 110, 93),
    Color(63, 57, 49),
    Color(190, 43, 43),
    Color(231, 223, 211),
    Color(150, 94, 42),
    Color(190, 43, 43),
    Color(122, 110, 93),
    Color(255, 252, 246),
    Color(236, 227, 213),
};

const UiPalette kDark = {
    Color(46, 41, 37),
    Color(35, 31, 28),
    Color(74, 64, 56),
    Color(240, 233, 224),
    Color(168, 154, 134),
    Color(216, 205, 189),
    Color(224, 96, 85),
    Color(69, 59, 51),
    Color(216, 155, 95),
    Color(224, 96, 85),
    Color(168, 154, 134),
    Color(51, 44, 38),
    Color(74, 64, 56),
};

}

const UiPalette& PaletteFor(ThemeId id) {
    return id == ThemeId::Dark ? kDark : kLight;
}

bool SystemThemeIsLight() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return true;
    }
    DWORD value = 1;
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type,
                                         reinterpret_cast<BYTE*>(&value), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_DWORD || bytes != sizeof(value)) {
        return true;
    }
    return value != 0;
}

bool SystemTaskbarIsLight() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return true;
    }
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, L"SystemUsesLightTheme", nullptr, &type,
                                         reinterpret_cast<BYTE*>(&value), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_DWORD || bytes != sizeof(value)) {
        return SystemThemeIsLight();
    }
    return value != 0;
}

}
