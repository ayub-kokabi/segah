#include "menu_paint.hpp"

#include <cwchar>

#include "menu_metrics.hpp"

namespace segah::menu_paint {

void DrawPanel(ID2D1DeviceContext* context, ID2D1SolidColorBrush* brush, const UiPalette& palette,
               const D2D1_RECT_F& body, float s) {
    brush->SetColor(D2D1::ColorF(0, 0, 0, 0.06F));
    const float d = 1.5F * s;
    context->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(body.left - d, body.top - d + 1.0F * s, body.right + d,
                                      body.bottom + d + 1.0F * s),
                          10 * s + d, 10 * s + d),
        brush);
    const auto shape = D2D1::RoundedRect(body, menu::kRadius * s, menu::kRadius * s);
    brush->SetColor(palette.chip);
    context->FillRoundedRectangle(shape, brush);
    brush->SetColor(palette.chipBorder);
    context->DrawRoundedRectangle(shape, brush, 1.0F);
    const float separatorY =
        body.top + menu::kRowHeight * s * 2.0F + menu::kSeparatorGap * s * 0.5F;
    brush->SetColor(D2D1::ColorF(palette.separator.r, palette.separator.g, palette.separator.b,
                                 0.8F));
    context->DrawLine(D2D1::Point2F(body.left + 8.0F * s, separatorY),
                      D2D1::Point2F(body.right - 8.0F * s, separatorY), brush, 1.0F * s);
}

void DrawRow(ID2D1DeviceContext* context, ID2D1SolidColorBrush* brush, IconCache& icons,
             const UiPalette& palette, IDWriteTextFormat* format, const D2D1_RECT_F& row,
             int index, bool hot, float s) {
    if (hot) {
        const float inset = menu::kHoverInset * s;
        const float radius = menu::kHoverRadius * s;
        const D2D1_RECT_F hoverRect = D2D1::RectF(row.left + inset, row.top + inset,
                                                  row.right - inset, row.bottom - inset);
        brush->SetColor(
            D2D1::ColorF(palette.separator.r, palette.separator.g, palette.separator.b,
                         menu::kHoverAlpha));
        context->FillRoundedRectangle(D2D1::RoundedRect(hoverRect, radius, radius), brush);
    }
    const D2D1_COLOR_F iconColor = hot ? palette.text : palette.icon;
    icons.Draw(context, kIcons[index], row.right - menu::kIconSize * s,
               (row.top + row.bottom) / 2.0F, menu::kIconSize * s, iconColor);
    if (format != nullptr) {
        brush->SetColor(palette.text);
        context->DrawText(kLabels[index], static_cast<UINT32>(wcslen(kLabels[index])), format,
                          D2D1::RectF(row.left, row.top, row.right - menu::kIconArea * s,
                                      row.bottom),
                          brush);
    }
}

}
