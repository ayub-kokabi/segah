#pragma once

#include <d2d1.h>

#include "icon_cache.hpp"
#include "ui_theme.hpp"

namespace segah::menu_paint {

inline constexpr const wchar_t* kLabels[3] = {L"تنظیمات", L"درباره سه‌گاه", L"خروج"};
inline constexpr IconId kIcons[3] = {IconId::Settings, IconId::Info, IconId::Power};

void DrawPanel(ID2D1DeviceContext* context, ID2D1SolidColorBrush* brush, const UiPalette& palette,
               const D2D1_RECT_F& body, float s);
void DrawRow(ID2D1DeviceContext* context, ID2D1SolidColorBrush* brush, IconCache& icons,
             const UiPalette& palette, IDWriteTextFormat* format, const D2D1_RECT_F& row,
             int index, bool hot, float s);

}
