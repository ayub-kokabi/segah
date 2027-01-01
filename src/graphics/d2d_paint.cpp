#include "d2d_paint.hpp"

namespace segah {

Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> CreateCardBrush(ID2D1DeviceContext* context,
                                                                 const D2D1_RECT_F& bodyRect,
                                                                 const D2D1_COLOR_F& top,
                                                                 const D2D1_COLOR_F& bottom) {
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    if (context == nullptr) {
        return brush;
    }
    const D2D1_GRADIENT_STOP stops[] = {
        {0.0F, top},
        {1.0F, bottom},
    };
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> stopCollection;
    if (FAILED(context->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2,
                                                     D2D1_EXTEND_MODE_CLAMP,
                                                     stopCollection.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(bodyRect.left, bodyRect.top),
                                                D2D1::Point2F(bodyRect.left, bodyRect.bottom)),
            stopCollection.Get(), brush.ReleaseAndGetAddressOf()))) {
        brush.Reset();
    }
    return brush;
}

void DrawFadeRule(ID2D1DeviceContext* context, const D2D1_COLOR_F& color, D2D1_POINT_2F from,
                  D2D1_POINT_2F to, float thickness, float edge, bool fadeEnd) {
    if (context == nullptr) {
        return;
    }
    constexpr float kRuleAlpha = 0.45F;
    const auto stop = [&color](float position, float alpha) {
        return D2D1_GRADIENT_STOP{position, D2D1::ColorF(color.r, color.g, color.b, alpha)};
    };
    D2D1_GRADIENT_STOP stops[4]{};
    UINT32 count = 0;
    stops[count++] = stop(0.0F, 0.0F);
    stops[count++] = stop(edge, kRuleAlpha);
    if (fadeEnd) {
        stops[count++] = stop(1.0F - edge, kRuleAlpha);
        stops[count++] = stop(1.0F, 0.0F);
    } else {
        stops[count++] = stop(1.0F, kRuleAlpha);
    }
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    if (SUCCEEDED(context->CreateGradientStopCollection(stops, count, D2D1_GAMMA_2_2,
                                                        D2D1_EXTEND_MODE_CLAMP,
                                                        collection.GetAddressOf())) &&
        SUCCEEDED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(from, to), collection.Get(),
            brush.GetAddressOf()))) {
        context->DrawLine(from, to, brush.Get(), thickness);
    }
}

}
