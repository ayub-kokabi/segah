#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <wrl/client.h>

namespace segah {

inline D2D1_COLOR_F Color(int r, int g, int b, float alpha = 1.0F) {
    return D2D1::ColorF(static_cast<float>(r) / 255.0F, static_cast<float>(g) / 255.0F,
                        static_cast<float>(b) / 255.0F, alpha);
}

struct ThemeColors;

// The card's vertical gradient, from the theme's top color to its bottom edge.
Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> CreateCardBrush(ID2D1DeviceContext* context,
                                                                 const D2D1_RECT_F& bodyRect,
                                                                 const ThemeColors& theme);

}  // namespace segah
