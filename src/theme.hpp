#pragma once

#include <d2d1_1.h>

#include "d2d_paint.hpp"
#include "settings.hpp"

namespace segah {

// The resolved colors of one card. The theme is resolved per render, so a
// system light/dark switch takes effect the next time the card opens.
struct ThemeColors {
    D2D1_COLOR_F cardTop{};
    D2D1_COLOR_F cardBottom{};
    D2D1_COLOR_F border{};
    D2D1_COLOR_F text{};
    D2D1_COLOR_F occasion{};
    D2D1_COLOR_F holiday{};
    D2D1_COLOR_F separator{};
    D2D1_COLOR_F link{};
    D2D1_COLOR_F dayNumber{};
    D2D1_COLOR_F arrowTop{};
    D2D1_COLOR_F arrowBottom{};
    bool dark = false;
};

ThemeColors ResolveTheme(const AppSettings& settings);

}  // namespace segah
