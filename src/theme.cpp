#include "theme.hpp"

namespace segah {
namespace {

struct AccentColors {
    D2D1_COLOR_F lightLink;
    D2D1_COLOR_F darkLink;
    D2D1_COLOR_F lightDay;
    D2D1_COLOR_F darkDay;
};

AccentColors Accent(int index) {
    switch (index) {
        case 1:
            return {Color(37, 99, 166), Color(108, 176, 245), Color(94, 132, 174),
                    Color(116, 158, 205)};
        case 2:
            return {Color(25, 112, 102), Color(91, 204, 190), Color(82, 137, 128),
                    Color(114, 177, 168)};
        case 3:
            return {Color(156, 55, 91), Color(240, 128, 166), Color(163, 102, 124),
                    Color(187, 126, 148)};
        case 4:
            return {Color(102, 72, 153), Color(181, 153, 243), Color(127, 104, 158),
                    Color(156, 133, 188)};
        default:
            return {Color(150, 94, 42), Color(232, 170, 98), Color(168, 128, 80),
                    Color(181, 143, 94)};
    }
}

}  // namespace

ThemeColors ResolveTheme(const AppSettings& settings) {
    const bool dark = settings.themeMode == ThemeMode::Dark ||
                      (settings.themeMode == ThemeMode::System && SystemUsesDarkTheme());
    const AccentColors accent = Accent(settings.accent);

    ThemeColors theme;
    theme.dark = dark;
    if (dark) {
        theme.cardTop = Color(42, 40, 37);
        theme.cardBottom = Color(29, 28, 26);
        theme.border = Color(79, 72, 63);
        theme.text = Color(246, 241, 232);
        theme.occasion = Color(207, 197, 181);
        theme.holiday = Color(255, 118, 118);
        theme.separator = Color(70, 63, 55);
        theme.link = accent.darkLink;
        theme.dayNumber = accent.darkDay;
        theme.arrowTop = theme.cardTop;
        theme.arrowBottom = theme.cardBottom;
    } else {
        theme.cardTop = Color(255, 253, 248);
        theme.cardBottom = Color(246, 240, 229);
        theme.border = Color(221, 211, 196);
        theme.text = Color(37, 33, 28);
        theme.occasion = Color(63, 57, 49);
        theme.holiday = Color(190, 43, 43);
        theme.separator = Color(231, 223, 211);
        theme.link = accent.lightLink;
        theme.dayNumber = accent.lightDay;
        theme.arrowTop = theme.cardTop;
        theme.arrowBottom = theme.cardBottom;
    }
    return theme;
}

}  // namespace segah
