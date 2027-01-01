#pragma once

#include <windows.h>

#include <d2d1_1.h>

#include <cstdint>

namespace segah {

enum class ThemeId : std::uint8_t {
    Light,
    Dark,
};

struct UiPalette {
    D2D1_COLOR_F cardTop;
    D2D1_COLOR_F cardBottom;
    D2D1_COLOR_F border;
    D2D1_COLOR_F text;
    D2D1_COLOR_F muted;
    D2D1_COLOR_F occasion;
    D2D1_COLOR_F holiday;
    D2D1_COLOR_F separator;
    D2D1_COLOR_F link;
    D2D1_COLOR_F linkHover;
    D2D1_COLOR_F icon;
    D2D1_COLOR_F chip;
    D2D1_COLOR_F chipBorder;
};

const UiPalette& PaletteFor(ThemeId id);

bool SystemThemeIsLight();
bool SystemTaskbarIsLight();

}
