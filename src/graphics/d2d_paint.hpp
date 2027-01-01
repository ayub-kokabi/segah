#pragma once

#include <windows.h>

#include <cmath>

#include <d2d1_1.h>
#include <wrl/client.h>

namespace segah {

inline D2D1_COLOR_F Color(int r, int g, int b, float alpha = 1.0F) {
    return D2D1::ColorF(static_cast<float>(r) / 255.0F, static_cast<float>(g) / 255.0F,
                        static_cast<float>(b) / 255.0F, alpha);
}

inline float Approach(float value, float target) {
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    const float next = value + (target - value) * 0.3F;
    return !animate || std::abs(target - next) < 0.02F ? target : next;
}

inline D2D1_COLOR_F Mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) {
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                        a.a + (b.a - a.a) * t);
}

Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> CreateCardBrush(ID2D1DeviceContext* context,
                                                                 const D2D1_RECT_F& bodyRect,
                                                                 const D2D1_COLOR_F& top,
                                                                 const D2D1_COLOR_F& bottom);

// Hairline from `from` to `to` that fades in over the first `edge` fraction of its
// length (and, when `fadeEnd` is set, fades out over the last `edge` fraction).
void DrawFadeRule(ID2D1DeviceContext* context, const D2D1_COLOR_F& color, D2D1_POINT_2F from,
                  D2D1_POINT_2F to, float thickness, float edge, bool fadeEnd);

}
