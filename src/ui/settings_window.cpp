#include "settings_window.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <string>
#include <utility>

#include "d2d_paint.hpp"
#include "text_search.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kSettingsClass[] = L"SegahSettingsWindow";
constexpr UINT_PTR kAnimationTimerId = 1;
constexpr UINT_PTR kUiTimerId = 2;
constexpr UINT_PTR kCaretTimerId = 3;

constexpr wchar_t kTitle[] = L"تنظیمات";
constexpr wchar_t kHolidaysLabel[] = L"فقط نمایش مناسبت‌های تعطیل";
constexpr wchar_t kPrayerLabel[] = L"اعلام اوقات شرعی";
constexpr wchar_t kShowHijriLabel[] = L"نمایش تاریخ قمری";
constexpr wchar_t kStartAtLogonLabel[] = L"اجرا همراه با ویندوز";
constexpr wchar_t kThemeLabel[] = L"تم";
constexpr wchar_t kCityLabel[] = L"شهر";
constexpr wchar_t kCityPlaceholder[] = L"انتخاب شهر";
constexpr wchar_t kSearchHint[] = L"جستجوی شهر…";
constexpr wchar_t kNoResults[] = L"شهری یافت نشد";
constexpr wchar_t kThemeDesc[4][80] = {
    L"تم روشن",
    L"تم تاریک",
    L"هماهنگ با تم ویندوز",
    L"هماهنگ با طلوع و غروب خورشید",
};
constexpr IconId kThemeIcons[4] = {IconId::Sun, IconId::Moon, IconId::Windows, IconId::Sunrise};

}

SettingsWindow::~SettingsWindow() {
    Destroy();
}

bool SettingsWindow::Create(GraphicsDevice& device, HINSTANCE instance) {
    return CreateCardWindow(kSettingsClass, WindowProc, device, instance,
                            WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                            LoadCursorW(nullptr, IDC_ARROW));
}

void SettingsWindow::Destroy() {
    themeDropdownOpen_ = false;
    themeHoveredRow_ = -1;
    CloseDropdown();
    if (window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
    }
    DestroyCardWindow(kSettingsClass);
    hovered_ = Target::None;
}

void SettingsWindow::SetCities(std::vector<CityInfo> cities) {
    cities_ = std::move(cities);
    if (dropdownOpen_) {
        RefilterCities();
        Redraw();
    }
}

void SettingsWindow::SetSettings(const AppSettings& settings) {
    settings_ = settings;
    if (motion_.IsVisible()) {
        Redraw();
    }
}

void SettingsWindow::SetPalette(const UiPalette& palette) {
    palette_ = palette;
    if (motion_.IsVisible()) {
        Redraw();
    }
}

bool SettingsWindow::Render() {
    ID2D1DeviceContext* const context = surface_.Context();
    IDWriteFactory5* const dwriteFactory = device_->TextFactory();
    if (context == nullptr || dwriteFactory == nullptr) {
        return false;
    }
    scale_ = static_cast<float>(dpi_) / 96.0F;
    const float s = scale_;
    const int margin = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int padding = std::max(12, static_cast<int>(std::lround(14.0F * s)));
    const int bodyWidth = std::max(300, static_cast<int>(std::lround(330.0F * s)));
    const int contentWidth = bodyWidth - (padding * 2);
    const int radius = std::max(8, static_cast<int>(std::lround(12.0F * s)));
    const int verticalPadding = std::max(12, static_cast<int>(std::lround(16.0F * s)));

    const auto titleFormat = device_->CreateTextFormat(
        16.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, DWRITE_FONT_WEIGHT_MEDIUM);
    const auto fieldFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto listFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (titleFormat == nullptr || fieldFormat == nullptr || listFormat == nullptr) {
        return false;
    }

    const auto makeLayout = [&](const wchar_t* text, IDWriteTextFormat* format, float layoutWidth,
                                Microsoft::WRL::ComPtr<IDWriteTextLayout>& out) -> float {
        out.Reset();
        if (FAILED(dwriteFactory->CreateTextLayout(text, static_cast<UINT32>(wcslen(text)), format,
                                                   layoutWidth, 4096.0F,
                                                   out.ReleaseAndGetAddressOf())) ||
            out == nullptr) {
            return 14.0F * s;
        }
        DWRITE_TEXT_METRICS metrics{};
        if (FAILED(out->GetMetrics(&metrics))) {
            return 14.0F * s;
        }
        return std::ceil(metrics.height + 0.5F);
    };

    const float backIconSize = std::round(15.0F * s);
    const float backArea = backIconSize + (12.0F * s);
    const float titleWidth = static_cast<float>(contentWidth) - backArea;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> titleLayout;
    const float titleHeight = makeLayout(kTitle, titleFormat.Get(), titleWidth, titleLayout);

    const float toggleRowH = std::round(30.0F * s);
    const float toggleRowGap = std::round(3.0F * s);

    const float fieldHeight = std::round(34.0F * s);
    const float labelH = std::round(18.0F * s);
    const float itemH = std::round(30.0F * s);
    const int listRows = std::max(1, static_cast<int>(filteredCities_.size()));
    const float listHeight =
        dropdownOpen_ ? itemH * static_cast<float>(std::min(listRows, 6)) + 8.0F * s : 0.0F;
    const float themeFieldTop = titleHeight + 10.0F * s + labelH;
    const float cityFieldTop = themeFieldTop + fieldHeight + 8.0F * s + labelH;
    const float above = static_cast<float>(verticalPadding);
    float overflow = 0.0F;
    if (dropdownOpen_) overflow = listHeight + 6.0F * s - cityFieldTop - above;
    if (themeDropdownOpen_) overflow = itemH * 4 + 14.0F * s - themeFieldTop - above;
    const int dropdownPad = static_cast<int>(std::ceil(std::max(0.0F, overflow)));
    const int toggleRows = 4;
    const float contentHeight = cityFieldTop + fieldHeight + 10.0F * s +
                                toggleRowH * toggleRows + toggleRowGap * (toggleRows - 1);
    const int bodyHeight = static_cast<int>(std::lround(contentHeight + above * 2));

    bodyLeft_ = margin;
    bodyTop_ = margin + dropdownPad;
    bodyWidth_ = bodyWidth;
    bodyHeight_ = bodyHeight;
    radius_ = static_cast<float>(radius);

    const int windowWidth = bodyWidth + (margin * 2);
    const int windowHeight =
        bodyHeight + bodyTop_ + std::max(6, static_cast<int>(std::lround(14.0F * s)));
    const int gap = std::max(6, static_cast<int>(std::lround(10.0F * s)));
    const int anchorCenter = (anchor_.left + anchor_.right) / 2;
    int windowX = anchorCenter - (windowWidth / 2);
    const int minimumX = static_cast<int>(monitor_.left) + 4;
    const int maximumX = std::max(minimumX, static_cast<int>(monitor_.right) - windowWidth - 4);
    windowX = std::clamp(windowX, minimumX, maximumX);
    int windowY = anchor_.top - gap - bodyHeight - bodyTop_;
    windowY = std::max<LONG>(windowY, monitor_.top + 4);
    if (windowY + windowHeight > monitor_.bottom - 4) {
        windowY = std::max(monitor_.top + 4, monitor_.bottom - 4 - windowHeight);
    }

    if (!surface_.EnsureSurface(windowWidth, windowHeight)) {
        return false;
    }

    context->BeginDraw();
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->Clear(D2D1::ColorF(0.0F, 0.0F, 0.0F, 0.0F));

    const D2D1_RECT_F bodyRect = D2D1::RectF(
        static_cast<float>(bodyLeft_), static_cast<float>(bodyTop_),
        static_cast<float>(bodyLeft_ + bodyWidth_), static_cast<float>(bodyTop_ + bodyHeight_));
    const D2D1_ROUNDED_RECT bodyShape = D2D1::RoundedRect(bodyRect, radius_, radius_);

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> const bodyBrush =
        CreateCardBrush(context, bodyRect, palette_.cardTop, palette_.cardBottom);
    if (bodyBrush == nullptr) {
        context->EndDraw();
        return false;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> mutedBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> linkBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> separatorBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> chipBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> chipBorderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> rowHoverBrush;
    if (FAILED(context->CreateSolidColorBrush(palette_.border,
                                              borderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.text, textBrush.ReleaseAndGetAddressOf())) ||
        FAILED(
            context->CreateSolidColorBrush(palette_.muted, mutedBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.link, linkBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.separator,
                                              separatorBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.chip, chipBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.chipBorder,
                                              chipBorderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(
            D2D1::ColorF(palette_.link.r, palette_.link.g, palette_.link.b, 0.10F),
            rowHoverBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }

    context->FillRoundedRectangle(bodyShape, bodyBrush.Get());
    context->DrawRoundedRectangle(bodyShape, borderBrush.Get(), 1.0F);

    const float left = static_cast<float>(bodyLeft_ + padding);
    const float right = static_cast<float>(bodyLeft_ + bodyWidth_ - padding);
    const float titleY = static_cast<float>(bodyTop_ + verticalPadding);

    const float backCenterX = right - (backIconSize / 2.0F) - (4.0F * s);
    const float backCenterY = titleY + (titleHeight / 2.0F);
    const float backHitPad = 3.0F;
    backRect_.left = static_cast<LONG>(backCenterX - (backIconSize / 2.0F) - backHitPad);
    backRect_.right = static_cast<LONG>(backCenterX + (backIconSize / 2.0F) + backHitPad);
    backRect_.top = static_cast<LONG>(backCenterY - (backIconSize / 2.0F) - backHitPad);
    backRect_.bottom = static_cast<LONG>(backCenterY + (backIconSize / 2.0F) + backHitPad);
    context->DrawTextLayout(D2D1::Point2F(left, titleY), titleLayout.Get(), textBrush.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
    separatorBrush->SetOpacity(hoverAnim_[1]);
    context->FillEllipse(D2D1::Ellipse({backCenterX, backCenterY}, 14 * s, 14 * s),
                         separatorBrush.Get());
    separatorBrush->SetOpacity(1.0F);
    icons_.Draw(context, IconId::Back, backCenterX, backCenterY, backIconSize, palette_.icon);

    const auto captionFormat = device_->CreateTextFormat(
        11.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_LIGHT);
    if (captionFormat == nullptr) {
        context->EndDraw();
        return false;
    }
    const auto text = [&](const std::wstring& value, IDWriteTextFormat* format, D2D1_RECT_F rect,
                          ID2D1Brush* brush) {
        context->DrawText(value.c_str(), static_cast<UINT32>(value.size()), format, rect, brush);
    };
    const auto box = [&](D2D1_RECT_F rect, float r, ID2D1Brush* fill, ID2D1Brush* stroke,
                         float width) {
        const auto shape = D2D1::RoundedRect(rect, r * s, r * s);
        if (fill != nullptr) context->FillRoundedRectangle(shape, fill);
        if (stroke != nullptr) context->DrawRoundedRectangle(shape, stroke, width);
    };
    const auto toRect = [](float l, float t, float r, float b) {
        return RECT{static_cast<LONG>(l), static_cast<LONG>(t), static_cast<LONG>(r),
                    static_cast<LONG>(b)};
    };

    const auto field = [&](float top, bool open, float hover) {
        chipBorderBrush->SetColor(Mix(palette_.chipBorder, palette_.muted, hover));
        box(D2D1::RectF(left, top, right, top + fieldHeight), 10, chipBrush.Get(),
            open ? linkBrush.Get() : chipBorderBrush.Get(), 1.0F * s);
        chipBorderBrush->SetColor(palette_.chipBorder);
        const D2D1_POINT_2F center = D2D1::Point2F(left + 20.0F * s, top + fieldHeight / 2);
        if (open) context->SetTransform(D2D1::Matrix3x2F::Rotation(180.0F, center));
        icons_.Draw(context, IconId::ChevronDown, center.x, center.y, 14.0F * s, palette_.icon);
        context->SetTransform(D2D1::Matrix3x2F::Identity());
    };

    const float top = static_cast<float>(bodyTop_ + verticalPadding);
    const float themeTop = top + themeFieldTop;
    const float cityTop = top + cityFieldTop;

    const float labelShiftX = 6.0F * s;
    const float labelShiftY = 2.0F * s;
    text(kThemeLabel, captionFormat.Get(),
         D2D1::RectF(left, themeTop - labelH - labelShiftY, right - labelShiftX,
                     themeTop - labelShiftY),
         mutedBrush.Get());
    field(themeTop, themeDropdownOpen_, hoverAnim_[5]);
    const int theme = std::clamp(static_cast<int>(settings_.theme), 0, 3);
    icons_.Draw(context, kThemeIcons[theme], right - 18.0F * s, themeTop + fieldHeight / 2,
                14.0F * s, palette_.icon);
    text(kThemeDesc[theme], fieldFormat.Get(),
         D2D1::RectF(left + 32.0F * s, themeTop, right - 34.0F * s, themeTop + fieldHeight),
         textBrush.Get());
    themeRect_ = toRect(left, themeTop, right, themeTop + fieldHeight);

    text(kCityLabel, captionFormat.Get(),
         D2D1::RectF(left, cityTop - labelH - labelShiftY, right - labelShiftX,
                     cityTop - labelShiftY),
         mutedBrush.Get());
    field(cityTop, dropdownOpen_, hoverAnim_[4]);
    cityRect_ = toRect(left, cityTop, right, cityTop + fieldHeight);
    cityTextLeft_ = left + 32.0F * s;
    const float inputWidth = right - 12.0F * s - cityTextLeft_;
    const D2D1_RECT_F inputRect =
        D2D1::RectF(cityTextLeft_, cityTop, cityTextLeft_ + inputWidth, cityTop + fieldHeight);
    if (!dropdownOpen_) {
        text(settings_.cityName.empty() ? kCityPlaceholder : settings_.cityName,
             fieldFormat.Get(), inputRect,
             settings_.cityName.empty() ? mutedBrush.Get() : textBrush.Get());
    } else {
        if (filterText_.empty()) {
            text(kSearchHint, fieldFormat.Get(), inputRect, mutedBrush.Get());
        }
        const bool hasSuggestion =
            suggestionCity_ >= 0 && suggestionCity_ < static_cast<int>(cities_.size()) &&
            suggestionTypedLen_ > 0 &&
            suggestionTypedLen_ < cities_[suggestionCity_].name.size();
        const std::wstring& displayText =
            hasSuggestion ? cities_[suggestionCity_].name : filterText_;
        const float caretTop = cityTop + 9.0F * s;
        const float caretBottom = cityTop + fieldHeight - 9.0F * s;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                displayText.c_str(), static_cast<UINT32>(displayText.size()), fieldFormat.Get(),
                inputWidth, fieldHeight, inputLayout_.ReleaseAndGetAddressOf()))) {
            bool caretDrawn = false;
            if (hasSuggestion) {
                const std::wstring typedPart = displayText.substr(0, suggestionTypedLen_);
                Microsoft::WRL::ComPtr<IDWriteTextLayout> typedLayout;
                DWRITE_TEXT_METRICS fullMetrics{};
                DWRITE_TEXT_METRICS typedMetrics{};
                if (SUCCEEDED(inputLayout_->GetMetrics(&fullMetrics)) &&
                    SUCCEEDED(dwriteFactory->CreateTextLayout(
                        typedPart.c_str(), static_cast<UINT32>(typedPart.size()),
                        fieldFormat.Get(), inputWidth, fieldHeight,
                        typedLayout.ReleaseAndGetAddressOf())) &&
                    typedLayout != nullptr && SUCCEEDED(typedLayout->GetMetrics(&typedMetrics))) {
                    const float fullW = std::clamp(fullMetrics.width, 0.0F, inputWidth);
                    const float typedW = std::clamp(typedMetrics.width, 0.0F, inputWidth);
                    const float selLeft = cityTextLeft_ + (inputWidth - fullW);
                    const float selRight = cityTextLeft_ + (inputWidth - typedW);
                    if (selRight > selLeft) {
                        linkBrush->SetOpacity(0.22F);
                        box(D2D1::RectF(selLeft - 2.0F * s, cityTop + 6.0F * s,
                                        selRight + 2.0F * s,
                                        cityTop + fieldHeight - 6.0F * s),
                            4.0F, linkBrush.Get(), nullptr, 0.0F);
                        linkBrush->SetOpacity(1.0F);
                    }
                    context->DrawTextLayout(D2D1::Point2F(cityTextLeft_, cityTop),
                                            inputLayout_.Get(), textBrush.Get());
                    if (caretOn_) {
                        context->DrawLine(D2D1::Point2F(selRight, caretTop),
                                          D2D1::Point2F(selRight, caretBottom), linkBrush.Get(),
                                          std::max(1.0F, 1.5F * s));
                    }
                    caretDrawn = true;
                }
            }
            if (!caretDrawn) {
                context->DrawTextLayout(D2D1::Point2F(cityTextLeft_, cityTop),
                                        inputLayout_.Get(), textBrush.Get());
                float x = 0.0F;
                float caretY = 0.0F;
                DWRITE_HIT_TEST_METRICS hit{};
                if (caretOn_ && SUCCEEDED(inputLayout_->HitTestTextPosition(
                                    static_cast<UINT32>(caret_), FALSE, &x, &caretY, &hit))) {
                    x = cityTextLeft_ + std::clamp(x, 0.0F, inputWidth - 1.0F);
                    context->DrawLine(D2D1::Point2F(x, caretTop),
                                      D2D1::Point2F(x, caretBottom), linkBrush.Get(),
                                      std::max(1.0F, 1.5F * s));
                }
            }
        }
    }

    float y = cityTop + fieldHeight + 10.0F * s;
    const auto toggle = [&](RECT& hit, const wchar_t* label, float t, float hover,
                            float indent) {
        hit = toRect(left, y, right, y + toggleRowH);
        rowHoverBrush->SetOpacity(hover);
        box(D2D1::RectF(left - 8 * s, y, right + 8 * s, y + toggleRowH), 8, rowHoverBrush.Get(),
            nullptr, 0);
        rowHoverBrush->SetOpacity(1.0F);
        const float w = 32.0F * s;
        const float h = 18.0F * s;
        const float trackTop = y + (toggleRowH - h) / 2;
        const float trackLeft = left + indent;
        const D2D1_RECT_F track = D2D1::RectF(trackLeft, trackTop, trackLeft + w, trackTop + h);
        box(track, 10, separatorBrush.Get(), nullptr, 0);
        linkBrush->SetOpacity(t);
        box(track, 10, linkBrush.Get(), nullptr, 0);
        linkBrush->SetOpacity(1.0F);

        const float x = trackLeft + w - h / 2 - (w - h) * t;
        context->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(x, trackTop + h / 2), h / 2 - 3 * s, h / 2 - 3 * s),
            chipBrush.Get());
        text(label, fieldFormat.Get(),
             D2D1::RectF(trackLeft + w + 10 * s, y, right, y + toggleRowH), textBrush.Get());
        y += toggleRowH + toggleRowGap;
    };
    toggle(holidaysRect_, kHolidaysLabel, holidaysAnim_, hoverAnim_[2], 0.0F);
    toggle(prayerRect_, kPrayerLabel, prayerAnim_, hoverAnim_[3], 0.0F);
    toggle(hijriRect_, kShowHijriLabel, hijriAnim_,
           hoverAnim_[static_cast<int>(Target::ShowHijri)], 0.0F);
    toggle(startAtLogonRect_, kStartAtLogonLabel, startAtLogonAnim_,
           hoverAnim_[static_cast<int>(Target::StartAtLogon)], 0.0F);

    const auto popup = [&](float bottom, float height) {
        context->SetTransform(D2D1::Matrix3x2F::Translation(0, (1 - openAnim_) * 6 * s));
        context->PushLayer(
            D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr,
                                   D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                   D2D1::IdentityMatrix(), openAnim_),
            nullptr);
        textBrush->SetOpacity(0.08F);
        box(D2D1::RectF(left, bottom - height + 3 * s, right, bottom + 3 * s), 10,
            textBrush.Get(), nullptr, 0);
        textBrush->SetOpacity(1.0F);
        box(D2D1::RectF(left, bottom - height, right, bottom), 10, chipBrush.Get(),
            chipBorderBrush.Get(), 1.0F);
        return toRect(left, bottom - height, right, bottom);
    };
    const auto endPopup = [&] {
        context->PopLayer();
        context->SetTransform(D2D1::Matrix3x2F::Identity());
    };
    const auto row = [&](float rowTop, const std::wstring& label, bool active, bool selected,
                         float rightInset) {
        if (active) {
            box(D2D1::RectF(left + 10 * s, rowTop + s, right - 4 * s, rowTop + itemH - s), 6,
                rowHoverBrush.Get(), nullptr, 0);
        }
        text(label, listFormat.Get(),
             D2D1::RectF(left + 34 * s, rowTop, right - rightInset, rowTop + itemH),
             selected ? linkBrush.Get() : textBrush.Get());
        if (selected) {
            icons_.Draw(context, IconId::Check, left + 20 * s, rowTop + itemH / 2, 13 * s,
                        palette_.link);
        }
    };

    dropdownListRect_ = {};
    dropdownThumbRect_ = {};
    if (dropdownOpen_) {
        dropdownListRect_ = popup(cityTop - 6 * s, listHeight);
        const float listTop = static_cast<float>(dropdownListRect_.top) + 4 * s;
        dropdownItemHeight_ = itemH;
        dropdownVisible_ = std::min(listRows, 6);
        dropdownScroll_ = std::clamp(dropdownScroll_, 0, listRows - dropdownVisible_);
        if (filteredCities_.empty()) {
            text(kNoResults, listFormat.Get(),
                 D2D1::RectF(left, listTop, right - 14 * s, listTop + itemH), mutedBrush.Get());
        }
        for (int i = 0; i < dropdownVisible_; ++i) {
            const int index = dropdownScroll_ + i;
            if (index >= static_cast<int>(filteredCities_.size())) break;
            const CityInfo& city = cities_[filteredCities_[static_cast<size_t>(index)]];
            row(listTop + i * itemH, city.name, hoveredRow_ == index,
                city.name == settings_.cityName, 14 * s);
        }
        if (listRows > dropdownVisible_) {
            const float trackH = listHeight - 8 * s;
            const float thumbH = std::max(24 * s, trackH * dropdownVisible_ / listRows);
            const float thumbTop = listTop + (trackH - thumbH) * dropdownScroll_ /
                                                 (listRows - dropdownVisible_);
            const D2D1_RECT_F thumb =
                D2D1::RectF(left + 4 * s, thumbTop, left + 8 * s, thumbTop + thumbH);
            box(thumb, 2, separatorBrush.Get(), nullptr, 0);
            dropdownThumbRect_ = toRect(thumb.left, thumb.top, thumb.right, thumb.bottom);
        }
        endPopup();
    }

    themeListRect_ = {};
    themeItemHeight_ = 0.0F;
    if (themeDropdownOpen_) {
        themeListRect_ = popup(themeTop - 6 * s, itemH * 4 + 8 * s);
        themeItemHeight_ = itemH;
        for (int i = 0; i < 4; ++i) {
            const float rowTop = themeListRect_.top + 4 * s + i * itemH;
            row(rowTop, kThemeDesc[i], themeHoveredRow_ == i, theme == i, 38 * s);
            icons_.Draw(context, kThemeIcons[i], right - 18 * s, rowTop + itemH / 2, 14 * s,
                        theme == i ? palette_.link : palette_.icon);
        }
        endPopup();
    }

    const HRESULT drawResult = context->EndDraw();
    if (FAILED(drawResult)) {
        if (drawResult == D2DERR_RECREATE_TARGET || drawResult == DXGI_ERROR_DEVICE_REMOVED ||
            drawResult == DXGI_ERROR_DEVICE_RESET) {
            device_->MarkDeviceLost();
        }
        return false;
    }
    if (!surface_.Present()) {
        return false;
    }
    if (window_ != nullptr) {
        SetWindowPos(window_, HWND_TOPMOST, windowX, windowY, windowWidth, windowHeight,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    return true;
}

void SettingsWindow::Redraw() {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return;
    }
    if (!Render()) {
        return;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    motion_.ApplyFrame(motion_.alpha(), 0);
}

SettingsWindow::Target SettingsWindow::HitTest(POINT screenPoint) const {
    if (window_ == nullptr) {
        return Target::None;
    }
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == 0) {
        return Target::None;
    }
    if (dropdownOpen_ && PtInRect(&dropdownListRect_, point)) return Target::CityField;
    if (themeDropdownOpen_ && PtInRect(&themeListRect_, point)) return Target::ThemeField;
    if (PtInRect(&backRect_, point) != 0) {
        return Target::Back;
    }
    if (PtInRect(&holidaysRect_, point) != 0) {
        return Target::HolidaysOnly;
    }
    if (PtInRect(&prayerRect_, point) != 0) {
        return Target::PrayerTimes;
    }
    if (PtInRect(&hijriRect_, point) != 0) {
        return Target::ShowHijri;
    }
    if (PtInRect(&startAtLogonRect_, point) != 0) {
        return Target::StartAtLogon;
    }
    if (PtInRect(&cityRect_, point) != 0) {
        return Target::CityField;
    }
    if (PtInRect(&themeRect_, point) != 0) {
        return Target::ThemeField;
    }
    return Target::None;
}

void SettingsWindow::UpdateHover(POINT screenPoint) {
    Target target = HitTest(screenPoint);
    int row = -1;
    int themeRow = -1;
    if (window_ != nullptr) {
        POINT point = screenPoint;
        if (ScreenToClient(window_, &point) != FALSE) {
            if (dropdownOpen_) {
                int cityIndex = -1;
                if (ListRowAt(point, cityIndex) == 1) {
                    row = cityIndex;
                }
            }
            if (themeDropdownOpen_ && themeItemHeight_ > 0.0F &&
                PtInRect(&themeListRect_, point) != FALSE) {
                themeRow = std::clamp(
                    static_cast<int>((point.y - themeListRect_.top) / themeItemHeight_), 0, 3);
            }
        }
    }
    if (target != hovered_ || row != hoveredRow_ || themeRow != themeHoveredRow_) {
        hovered_ = target;
        hoveredRow_ = row;
        themeHoveredRow_ = themeRow;
        StartUiTimer();
        Redraw();
    }
    SetCursor(LoadCursorW(nullptr, target != Target::None ? IDC_HAND : IDC_ARROW));
}

int SettingsWindow::PressZone(POINT screenPoint) const {
    if (window_ == nullptr) return 0;
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == FALSE) return 0;
    if (themeDropdownOpen_) {
        if (themeItemHeight_ > 0.0F && PtInRect(&themeListRect_, point)) {
            return 100 + std::clamp(
                             static_cast<int>((point.y - themeListRect_.top) /
                                              themeItemHeight_),
                             0, 3);
        }
        if (PtInRect(&themeRect_, point)) return 110;
        return 111;
    }
    if (dropdownOpen_) {
        if (dropdownThumbRect_.bottom > dropdownThumbRect_.top &&
            PtInRect(&dropdownThumbRect_, point)) {
            return 120;
        }
        if (PtInRect(&dropdownListRect_, point)) {
            int cityRow = -1;
            if (ListRowAt(point, cityRow) == 1 && cityRow >= 0 &&
                cityRow < static_cast<int>(filteredCities_.size())) {
                return 200 + cityRow;
            }
            return 129;
        }
        if (PtInRect(&cityRect_, point)) {
            return point.x < cityTextLeft_ ? 131 : 130;
        }
        return 111;
    }
    const Target hit = HitTest(screenPoint);
    return hit == Target::None ? 0 : static_cast<int>(hit);
}

void SettingsWindow::PerformClick(int zone) {
    if (zone >= 100 && zone <= 103) {
        SelectTheme(zone - 100);
        return;
    }
    if (zone >= 200 && zone < 200 + static_cast<int>(filteredCities_.size())) {
        SelectCity(filteredCities_[static_cast<size_t>(zone - 200)]);
        return;
    }
    switch (zone) {
        case 110:
            CloseThemeDropdown();
            return;
        case 111:
            CloseThemeDropdown();
            CloseDropdown();
            return;
        case 130:
        case 131:
            CloseDropdown();
            return;
        case 120:
        case 129:
            return;
        default:
            break;
    }
    switch (static_cast<Target>(zone)) {
        case Target::Back:
            Hide();
            if (backHandler_) {
                backHandler_();
            }
            break;
        case Target::HolidaysOnly:
            settings_.holidaysOnly = !settings_.holidaysOnly;
            ApplyChange();
            StartUiTimer();
            Redraw();
            break;
        case Target::PrayerTimes:
            settings_.prayerTimes = !settings_.prayerTimes;
            ApplyChange();
            StartUiTimer();
            Redraw();
            break;
        case Target::ShowHijri:
            settings_.showHijri = !settings_.showHijri;
            ApplyChange();
            StartUiTimer();
            Redraw();
            break;
        case Target::StartAtLogon:
            settings_.startAtLogon = !settings_.startAtLogon;
            ApplyChange();
            StartUiTimer();
            Redraw();
            break;
        case Target::CityField:
            if (dropdownOpen_) {
                CloseDropdown();
            } else {
                OpenDropdown();
            }
            break;
        case Target::ThemeField:
            if (themeDropdownOpen_) {
                CloseThemeDropdown();
            } else {
                OpenThemeDropdown();
            }
            break;
        default:
            break;
    }
}

void SettingsWindow::ApplyChange() {
    if (changedHandler_) {
        changedHandler_(settings_);
    }
}

void SettingsWindow::OpenDropdown() {
    if (dropdownOpen_) {
        return;
    }
    CloseThemeDropdown();
    dropdownOpen_ = true;
    SetQuery(L"", 0);
    for (size_t i = 0; i < filteredCities_.size(); ++i) {
        if (cities_[filteredCities_[i]].name == settings_.cityName) {
            hoveredRow_ = static_cast<int>(i);
        }
    }
    openAnim_ = 0.0F;
    dropdownVisible_ = std::min(6, static_cast<int>(filteredCities_.size()));
    EnsureRowVisible();
    SetTimer(window_, kCaretTimerId, 530, nullptr);
    StartUiTimer();
    Redraw();
}

void SettingsWindow::OpenThemeDropdown() {
    if (themeDropdownOpen_) {
        return;
    }
    CloseDropdown();
    themeDropdownOpen_ = true;
    themeHoveredRow_ = -1;
    openAnim_ = 0.0F;
    StartUiTimer();
    Redraw();
}

void SettingsWindow::CloseThemeDropdown() {
    if (!themeDropdownOpen_) {
        return;
    }
    themeDropdownOpen_ = false;
    themeHoveredRow_ = -1;
    Redraw();
}

void SettingsWindow::SelectTheme(int index) {
    if (index < 0 || index > 3) {
        return;
    }
    settings_.theme = static_cast<ThemeMode>(index);
    ApplyChange();
    CloseThemeDropdown();
}

void SettingsWindow::CloseDropdown() {
    if (!dropdownOpen_) {
        return;
    }
    dropdownOpen_ = false;
    dropdownScroll_ = 0;
    hoveredRow_ = -1;
    suggestionCity_ = -1;
    suggestionTypedLen_ = 0;
    scrollbarDragging_ = false;
    KillTimer(window_, kCaretTimerId);
    Redraw();
}

void SettingsWindow::RefilterCities() {
    filteredCities_.clear();
    const std::wstring needle = NormalizeSearchText(filterText_);
    for (size_t i = 0; i < cities_.size(); ++i) {
        const std::wstring a = NormalizeSearchText(cities_[i].name);
        if (needle.empty() || a.find(needle) != std::wstring::npos) {
            filteredCities_.push_back(i);
        }
    }
}

void SettingsWindow::UpdateSuggestion() {
    suggestionCity_ = -1;
    suggestionTypedLen_ = 0;
    if (caret_ != filterText_.size()) {
        return;
    }
    const std::wstring needle = NormalizeSearchText(filterText_);
    if (needle.empty()) {
        return;
    }
    for (size_t i = 0; i < cities_.size(); ++i) {
        const std::wstring norm = NormalizeSearchText(cities_[i].name);
        if (norm.size() <= needle.size() || norm.compare(0, needle.size(), needle) != 0) {
            continue;
        }
        size_t count = 0;
        size_t pos = 0;
        for (; pos < cities_[i].name.size() && count < needle.size(); ++pos) {
            const wchar_t c = cities_[i].name[pos];
            if (c == L' ' || c == L'\u200C') continue;
            ++count;
        }
        suggestionCity_ = static_cast<int>(i);
        suggestionTypedLen_ = pos;
        break;
    }
}

void SettingsWindow::SelectCity(size_t cityIndex) {
    if (cityIndex >= cities_.size()) {
        return;
    }
    settings_.cityName = cities_[cityIndex].name;
    CloseDropdown();
    ApplyChange();
}

int SettingsWindow::ListRowAt(POINT clientPoint, int& cityIndex) const {
    cityIndex = -1;
    if (!dropdownOpen_ || dropdownListRect_.right <= dropdownListRect_.left) {
        return 0;
    }
    if (!PtInRect(&dropdownListRect_, clientPoint)) {
        return 0;
    }
    if (dropdownItemHeight_ <= 0.0F) {
        return 0;
    }
    const int row =
        static_cast<int>((clientPoint.y - dropdownListRect_.top) / dropdownItemHeight_) +
        dropdownScroll_;
    if (row < 0 || row >= static_cast<int>(filteredCities_.size())) {
        return -1;
    }
    cityIndex = row;
    return 1;
}

void SettingsWindow::ScrollListBy(int deltaItems) {
    if (!dropdownOpen_) {
        return;
    }
    const int rows = std::max(1, static_cast<int>(filteredCities_.size()));
    dropdownScroll_ =
        std::clamp(dropdownScroll_ + deltaItems, 0, std::max(0, rows - dropdownVisible_));
    Redraw();
}

void SettingsWindow::SetQuery(std::wstring text, size_t caret) {
    filterText_ = std::move(text);
    caret_ = std::min(caret, filterText_.size());
    caretOn_ = true;
    RefilterCities();
    UpdateSuggestion();
    dropdownScroll_ = 0;
    hoveredRow_ = -1;
    if (suggestionCity_ >= 0) {
        for (size_t i = 0; i < filteredCities_.size(); ++i) {
            if (filteredCities_[i] == static_cast<size_t>(suggestionCity_)) {
                hoveredRow_ = static_cast<int>(i);
                break;
            }
        }
    }
    if (hoveredRow_ < 0 && !filteredCities_.empty()) {
        hoveredRow_ = 0;
    }
    EnsureRowVisible();
    Redraw();
}

void SettingsWindow::EnsureRowVisible() {
    if (hoveredRow_ < 0) return;
    dropdownScroll_ = std::min(dropdownScroll_, hoveredRow_);
    dropdownScroll_ = std::max(dropdownScroll_, hoveredRow_ - dropdownVisible_ + 1);
}

bool SettingsWindow::HandleSearchKey(WPARAM key) {
    const int count = static_cast<int>(filteredCities_.size());
    std::wstring text = filterText_;
    if (key == VK_UP || key == VK_DOWN) {
        suggestionCity_ = -1;
        suggestionTypedLen_ = 0;
        if (count > 0) {
            hoveredRow_ = std::clamp(hoveredRow_ + (key == VK_UP ? -1 : 1), 0, count - 1);
        }
        EnsureRowVisible();
    } else if (key == VK_RETURN) {
        if (suggestionCity_ >= 0) {
            SelectCity(static_cast<size_t>(suggestionCity_));
        } else if (hoveredRow_ >= 0 && hoveredRow_ < count) {
            SelectCity(filteredCities_[hoveredRow_]);
        }
    } else if (key == VK_BACK && caret_ > 0) {
        text.erase(caret_ - 1, 1);
        SetQuery(text, caret_ - 1);
    } else if (key == VK_DELETE && caret_ < text.size()) {
        text.erase(caret_, 1);
        SetQuery(text, caret_);
    } else if (key == VK_LEFT) {
        caret_ = std::min(caret_ + 1, text.size());
        suggestionCity_ = -1;
        suggestionTypedLen_ = 0;
    } else if (key == VK_RIGHT && caret_ > 0) {
        --caret_;
        suggestionCity_ = -1;
        suggestionTypedLen_ = 0;
    } else if (key == VK_HOME) {
        caret_ = 0;
        suggestionCity_ = -1;
        suggestionTypedLen_ = 0;
    } else if (key == VK_END) {
        caret_ = text.size();
        suggestionCity_ = -1;
        suggestionTypedLen_ = 0;
    } else if (key == VK_TAB) {
        CloseDropdown();
    } else if (key == 'V' && GetKeyState(VK_CONTROL) < 0 && OpenClipboard(window_)) {
        const HANDLE data = GetClipboardData(CF_UNICODETEXT);
        const auto* clip = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
        std::wstring paste = clip ? clip : L"";
        if (clip) GlobalUnlock(data);
        CloseClipboard();
        paste = paste.substr(0, std::min<size_t>(paste.find_first_of(L"\r\n\t"), 40));
        text.insert(caret_, paste);
        SetQuery(text, caret_ + paste.size());
    } else {
        return false;
    }
    caretOn_ = true;
    Redraw();
    return true;
}

void SettingsWindow::StartUiTimer() {
    SetTimer(window_, kUiTimerId, 15, nullptr);
}

bool SettingsWindow::StepUi() {
    const float holidays = settings_.holidaysOnly ? 1.0F : 0.0F;
    const float prayer = settings_.prayerTimes ? 1.0F : 0.0F;
    const float hijri = settings_.showHijri ? 1.0F : 0.0F;
    const float startAtLogon = settings_.startAtLogon ? 1.0F : 0.0F;
    openAnim_ = Approach(openAnim_, 1.0F);
    holidaysAnim_ = Approach(holidaysAnim_, holidays);
    prayerAnim_ = Approach(prayerAnim_, prayer);
    hijriAnim_ = Approach(hijriAnim_, hijri);
    startAtLogonAnim_ = Approach(startAtLogonAnim_, startAtLogon);
    bool settled = true;
    for (int i = 0; i < static_cast<int>(std::size(hoverAnim_)); ++i) {
        const float target = static_cast<int>(hovered_) == i ? 1.0F : 0.0F;
        hoverAnim_[i] = Approach(hoverAnim_[i], target);
        settled = settled && hoverAnim_[i] == target;
    }
    Redraw();
    return settled && openAnim_ == 1.0F && holidaysAnim_ == holidays && prayerAnim_ == prayer &&
           hijriAnim_ == hijri && startAtLogonAnim_ == startAtLogon;
}

LRESULT CALLBACK SettingsWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                            LPARAM lParam) {
    return WindowProcDispatch<SettingsWindow>(window, message, wParam, lParam,
                                              &SettingsWindow::HandleMessage);
}

LRESULT SettingsWindow::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_ACTIVATE;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                Hide();
            }
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            POINT point{};
            GetCursorPos(&point);
            if (scrollbarDragging_ && dropdownOpen_) {
                POINT client = point;
                if (ScreenToClient(window_, &client) != FALSE &&
                    dropdownThumbRect_.bottom > dropdownThumbRect_.top) {
                    const int rows = std::max(1, static_cast<int>(filteredCities_.size()));
                    const int thumbH = dropdownThumbRect_.bottom - dropdownThumbRect_.top;
                    const int listTop = dropdownListRect_.top + 4;
                    const int trackH = (dropdownListRect_.bottom - dropdownListRect_.top) - 8;
                    const int maxThumbTravel = std::max(1, trackH - thumbH);
                    const int thumbY = std::clamp(static_cast<int>(client.y) - scrollbarGrabOffset_,
                                                  listTop, listTop + maxThumbTravel);
                    const float fraction =
                        static_cast<float>(thumbY - listTop) / static_cast<float>(maxThumbTravel);
                    dropdownScroll_ = std::clamp(
                        static_cast<int>(std::lround(fraction * (rows - dropdownVisible_))), 0,
                        std::max(0, rows - dropdownVisible_));
                    Redraw();
                    return 0;
                }
                scrollbarDragging_ = false;
            }
            UpdateHover(point);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (hovered_ != Target::None || hoveredRow_ >= 0) {
                hovered_ = Target::None;
                hoveredRow_ = -1;
                StartUiTimer();
                Redraw();
            }
            return 0;
        case WM_SETCURSOR:
            return TRUE;
        case WM_MOUSEWHEEL:
            if (dropdownOpen_) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                ScrollListBy(delta > 0 ? -3 : 3);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            POINT point{};
            GetCursorPos(&point);
            POINT client = point;
            const bool haveClient = ScreenToClient(window_, &client) != FALSE;
            pressArmed_ = false;
            pressZone_ = 0;
            if (haveClient && dropdownOpen_ && !themeDropdownOpen_) {
                if (dropdownThumbRect_.bottom > dropdownThumbRect_.top &&
                    PtInRect(&dropdownThumbRect_, client)) {
                    scrollbarDragging_ = true;
                    scrollbarGrabOffset_ = client.y - dropdownThumbRect_.top;
                    return 0;
                }
            }
            pressZone_ = PressZone(point);
            if (pressZone_ != 0) {
                pressArmed_ = true;
                SetCapture(window_);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (scrollbarDragging_) {
                scrollbarDragging_ = false;
                return 0;
            }
            const int zone = pressArmed_ ? pressZone_ : 0;
            pressArmed_ = false;
            pressZone_ = 0;
            if (GetCapture() == window_) {
                ReleaseCapture();
            }
            if (zone == 0) {
                return 0;
            }
            POINT point{};
            GetCursorPos(&point);
            if (PressZone(point) != zone) {
                return 0;
            }
            PerformClick(zone);
            return 0;
        }
        case WM_CAPTURECHANGED:
            pressArmed_ = false;
            pressZone_ = 0;
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (dropdownOpen_) CloseDropdown();
                else if (themeDropdownOpen_) CloseThemeDropdown();
                else Hide();
            } else if (dropdownOpen_) {
                HandleSearchKey(wParam);
            }
            return 0;
        case WM_CHAR:
            if (dropdownOpen_ && wParam >= 32 && wParam != 127 && filterText_.size() < 40 &&
                !(wParam >= 0xD800 && wParam <= 0xDFFF)) {
                std::wstring text = filterText_;
                text.insert(caret_, 1, static_cast<wchar_t>(wParam));
                SetQuery(text, caret_ + 1);
            }
            return 0;
        case WM_TIMER:
            if (wParam == kAnimationTimerId) {
                Animate();
            } else if (wParam == kUiTimerId) {
                if (StepUi()) KillTimer(window, kUiTimerId);
            } else if (wParam == kCaretTimerId) {
                caretOn_ = !caretOn_;
                Redraw();
            }
            return 0;
        case WM_NCHITTEST:
        case WM_ERASEBKGND:
            return HTCLIENT;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        case WM_DESTROY:
            KillTimer(window, kAnimationTimerId);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool SettingsWindow::Show(HWND owner, const RECT& anchor, const RECT& monitor, UINT dpi) {
    if (window_ == nullptr) {
        return false;
    }
    anchor_ = anchor;
    monitor_ = monitor;
    dpi_ = dpi;
    hovered_ = Target::None;
    hoveredRow_ = -1;
    dropdownOpen_ = false;
    dropdownScroll_ = 0;
    scrollbarDragging_ = false;
    themeDropdownOpen_ = false;
    themeHoveredRow_ = -1;
    std::fill(std::begin(hoverAnim_), std::end(hoverAnim_), 0.0F);

    SetWindowLongPtrW(window_, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner));
    holidaysAnim_ = settings_.holidaysOnly ? 1.0F : 0.0F;
    prayerAnim_ = settings_.prayerTimes ? 1.0F : 0.0F;
    hijriAnim_ = settings_.showHijri ? 1.0F : 0.0F;
    startAtLogonAnim_ = settings_.startAtLogon ? 1.0F : 0.0F;
    if (!Render()) {
        return false;
    }

    motion_.BeginShow(slideDistance_, 1, 170.0);
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
    StartAnimationTimer();
    return true;
}

void SettingsWindow::Hide() {
    if (!motion_.IsVisible()) {
        return;
    }
    StopAnimationTimer();
    CloseDropdown();
    motion_.HideNow();
    if (window_ != nullptr) {
        ShowWindow(window_, SW_HIDE);
    }
    hovered_ = Target::None;
    pressArmed_ = false;
    pressZone_ = 0;
}

void SettingsWindow::Animate() {
    if (motion_.phase() != CardMotion::Phase::Showing) {
        StopAnimationTimer();
        return;
    }
    if (motion_.Tick()) {
        StopAnimationTimer();
    }
}

void SettingsWindow::StartAnimationTimer() {
    if (window_ == nullptr) {
        return;
    }
    KillTimer(window_, kAnimationTimerId);
    SetTimer(window_, kAnimationTimerId, 15, nullptr);
}

void SettingsWindow::StopAnimationTimer() {
    if (window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
    }
}

}
