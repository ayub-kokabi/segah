#include "about_window.hpp"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "app_info.hpp"
#include "d2d_paint.hpp"
#include "log.hpp"
#include "window_proc.hpp"
#include "jalali.hpp"

namespace segah {
namespace {

constexpr wchar_t kAboutClass[] = L"SegahAboutWindow";
constexpr UINT_PTR kAnimationTimerId = 1;
constexpr UINT_PTR kCopyTimerId = 2;
constexpr UINT_PTR kUiTimerId = 3;
constexpr UINT kCopyFeedbackMs = 1600;

constexpr wchar_t kCardNumber[] = L"6219861914432272";
constexpr wchar_t kCardDisplay[] = L"۶۲۱۹ ۸۶۱۹ ۱۴۴۳ ۲۲۷۲";
constexpr wchar_t kAuthorName[] = L"سیدایوب کوکبی";
constexpr wchar_t kAuthorUrl[] = L"https://x.com/ayub_kokabi";
constexpr wchar_t kRepoUrl[] = L"https://github.com/ayub-kokabi/segah";
constexpr wchar_t kStarText[] = L"ارسال ستاره در گیت‌هاب";
constexpr wchar_t kCardLabel[] = L"شماره کارت";

constexpr wchar_t kTitle[] = L"درباره سه‌گاه";
constexpr wchar_t kSubtitle[] =
    L"تاریخ خورشیدی، قمری، میلادی به همراه مناسبت‌ها و "
    L"تعطیلات";
constexpr wchar_t kThanksHeading[] = L"با سپاس از:";
constexpr wchar_t kDataSourceNote[] =
    L"تاریخ و مناسبت‌ها بر اساس داده‌های مرکز تقویم موسسهٔ ژئوفیزیک دانشگاه "
    L"تهران است.";
constexpr wchar_t kThanksPrefix[] = L"امین عابدی برای فونت زیبای ";
constexpr wchar_t kThanksLinkWord[] = L"استعداد";
constexpr wchar_t kEstedadUrl[] = L"https://github.com/aminabedi68/Estedad";
constexpr wchar_t kSupportTitle[] = L"حمایت از سه‌گاه";
constexpr wchar_t kSupportBody[] =
    L"هر حمایتی، از ثبت ستاره در گیت‌هاب و حمایت مالی گرفته تا گزارش "
    L"مشکلات، پیشنهاد قابلیت‌های جدید و معرفی پروژه در شبکه‌های اجتماعی، "
    L"به رشد و تداوم توسعه این محصول کمک می‌کند.";
constexpr wchar_t kAuthorLine[] = L"سیدایوب کوکبی";

}

AboutWindow::~AboutWindow() {
    Destroy();
}

bool AboutWindow::Create(GraphicsDevice& device, HINSTANCE instance) {
    if (!CreateCardWindow(kAboutClass, WindowProc, device, instance,
                          WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                          LoadCursorW(nullptr, IDC_ARROW))) {
        return false;
    }
    return true;
}

void AboutWindow::Destroy() {
    if (window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
        KillTimer(window_, kCopyTimerId);
    }
    DestroyCardWindow(kAboutClass);
    hovered_ = Target::None;
    copied_ = false;
}

bool AboutWindow::Render() {
    ID2D1DeviceContext* const context = surface_.Context();
    ID2D1Factory1 const* const d2dFactory = device_->D2DFactory();
    IDWriteFactory5* const dwriteFactory = device_->TextFactory();
    if (context == nullptr || d2dFactory == nullptr || dwriteFactory == nullptr) {
        return false;
    }
    scale_ = static_cast<float>(dpi_) / 96.0F;
    const float s = scale_;
    const int margin = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int extraBottom = std::max(6, static_cast<int>(std::lround(10.0F * s)));
    const int padding = std::max(12, static_cast<int>(std::lround(16.0F * s)));
    const int verticalPadding = std::max(14, static_cast<int>(std::lround(22.0F * s)));
    const int bodyWidth = std::max(290, static_cast<int>(std::lround(344.0F * s)));
    const int contentWidth = bodyWidth - (padding * 2);
    const int radius = std::max(8, static_cast<int>(std::lround(12.0F * s)));

    const auto titleFormat = device_->CreateTextFormat(
        16.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, DWRITE_FONT_WEIGHT_MEDIUM);
    const auto subtitleFormat = device_->CreateTextFormat(11.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING,
                                                          DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
                                                          DWRITE_WORD_WRAPPING_WRAP);
    const auto headingFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        DWRITE_FONT_WEIGHT_MEDIUM);
    const auto bodyFormat = device_->CreateTextFormat(11.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING,
                                                      DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
                                                      DWRITE_WORD_WRAPPING_WRAP);
    const auto thanksLinkFormat = device_->CreateTextFormat(
        11.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        DWRITE_FONT_WEIGHT_MEDIUM);
    const auto cardFormat = device_->CreateTextFormat(
        13.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        DWRITE_FONT_WEIGHT_REGULAR);
    const auto footerFormat = device_->CreateTextFormat(
        10.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        DWRITE_FONT_WEIGHT_LIGHT);
    const auto versionFormat = device_->CreateTextFormat(
        11.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        DWRITE_FONT_WEIGHT_MEDIUM);
    const auto cardLabelFormat = device_->CreateTextFormat(
        10.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_LIGHT);
    if (titleFormat == nullptr || subtitleFormat == nullptr || headingFormat == nullptr ||
        bodyFormat == nullptr || cardFormat == nullptr || footerFormat == nullptr ||
        cardLabelFormat == nullptr) {
        return false;
    }

    const auto makeLayout = [&](const wchar_t* text, IDWriteTextFormat* format, float layoutWidth,
                                Microsoft::WRL::ComPtr<IDWriteTextLayout>& out) -> float {
        out.Reset();
        if (FAILED(dwriteFactory->CreateTextLayout(text, static_cast<UINT32>(wcslen(text)), format,
                                                   layoutWidth, 4096.0F,
                                                   out.ReleaseAndGetAddressOf())) ||
            out == nullptr) {
            return 12.0F * s;
        }
        DWRITE_TEXT_METRICS metrics{};
        if (FAILED(out->GetMetrics(&metrics))) {
            return 12.0F * s;
        }
        return std::ceil(metrics.height + 0.5F);
    };

    const auto glyphCenterOffset = [&](IDWriteTextLayout* layout) -> float {
        if (layout == nullptr) {
            return 0.0F;
        }
        DWRITE_LINE_METRICS line{};
        UINT32 lineCount = 0;
        if (FAILED(layout->GetLineMetrics(&line, 1, &lineCount)) || lineCount == 0 ||
            line.height <= 0.0F) {
            return line.height / 2.0F;
        }
        Microsoft::WRL::ComPtr<IDWriteFontCollection> collection;
        Microsoft::WRL::ComPtr<IDWriteFontFamily> family;
        Microsoft::WRL::ComPtr<IDWriteFont> font;
        Microsoft::WRL::ComPtr<IDWriteFontFace> face;
        DWRITE_FONT_METRICS fontMetrics{};
        const UINT32 nameLength = layout->GetFontFamilyNameLength();
        std::wstring familyName(nameLength + 1, L'\0');
        UINT32 familyIndex = 0;
        BOOL familyExists = FALSE;
        if (FAILED(layout->GetFontCollection(collection.ReleaseAndGetAddressOf())) ||
            collection == nullptr ||
            FAILED(layout->GetFontFamilyName(familyName.data(), nameLength + 1)) ||
            FAILED(collection->FindFamilyName(familyName.c_str(), &familyIndex, &familyExists)) ||
            familyExists == FALSE ||
            FAILED(collection->GetFontFamily(familyIndex, family.ReleaseAndGetAddressOf())) ||
            family == nullptr ||
            FAILED(family->GetFirstMatchingFont(layout->GetFontWeight(), layout->GetFontStretch(),
                                                layout->GetFontStyle(),
                                                font.ReleaseAndGetAddressOf())) ||
            font == nullptr ||
            FAILED(font->CreateFontFace(face.ReleaseAndGetAddressOf())) || face == nullptr) {
            return line.height / 2.0F;
        }
        face->GetMetrics(&fontMetrics);
        if (fontMetrics.designUnitsPerEm == 0) {
            return line.height / 2.0F;
        }
        const float scale =
            layout->GetFontSize() / static_cast<float>(fontMetrics.designUnitsPerEm);
        const float capHeight = static_cast<float>(fontMetrics.capHeight) * scale;
        return line.baseline - (capHeight / 2.0F);
    };

    const float cardPad = std::round(10.0F * s);
    const float chipHeight = std::round(28.0F * s);
    const float copySize = std::round(24.0F * s);
    const float innerWidth = static_cast<float>(contentWidth) - (cardPad * 2.0F);

    Microsoft::WRL::ComPtr<IDWriteTextLayout> titleLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> subtitleLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> thanksHeadingLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> dataNoteLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> thanksFontLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> supportTitleLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> supportBodyLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> cardLayout;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> authorLineLayout;

    Microsoft::WRL::ComPtr<IDWriteTextLayout> versionLayout;
    float versionHeight = 0.0F;
    float versionWidth = 0.0F;
    const std::wstring version = AppVersion();
    const std::wstring versionBadgeText =
        version.empty() ? std::wstring{} : L"نسخهٔ " + ToPersianDigits(version);
    if (!versionBadgeText.empty() && versionFormat != nullptr) {
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                versionBadgeText.c_str(), static_cast<UINT32>(versionBadgeText.size()),
                versionFormat.Get(), 4096.0F, 4096.0F,
                versionLayout.ReleaseAndGetAddressOf()))) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(versionLayout->GetMetrics(&metrics))) {
                versionWidth = metrics.width;
                versionHeight = std::ceil(metrics.height + 0.5F);
            }
        }
    }
    const bool hasVersionBadge = versionHeight > 0.0F;

    const float backIconSize = std::round(15.0F * s);
    const float backArea = backIconSize + (12.0F * s);
    const float appIconSize = std::round(22.0F * s);
    const float appIconGap = 6.0F * s;
    const float textWidth = static_cast<float>(contentWidth) - backArea;
    const float titleWidth = textWidth - appIconSize - appIconGap;
    const float titleHeight = makeLayout(kTitle, titleFormat.Get(), titleWidth, titleLayout);
    const float subtitleHeight =
        makeLayout(kSubtitle, subtitleFormat.Get(), textWidth, subtitleLayout);
    const float thanksHeadingHeight = makeLayout(
        kThanksHeading, headingFormat.Get(), static_cast<float>(contentWidth), thanksHeadingLayout);
    const float dataNoteHeight = makeLayout(kDataSourceNote, bodyFormat.Get(),
                                            static_cast<float>(contentWidth), dataNoteLayout);
    const float thanksFontHeight = makeLayout(kThanksPrefix, bodyFormat.Get(),
                                              static_cast<float>(contentWidth), thanksFontLayout);
    float thanksWordWidth = 0.0F;
    if (thanksLinkFormat != nullptr) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> wordProbe;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                kThanksLinkWord, static_cast<UINT32>(std::size(kThanksLinkWord) - 1),
                thanksLinkFormat.Get(), 4096.0F, 4096.0F,
                wordProbe.ReleaseAndGetAddressOf())) &&
            wordProbe != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(wordProbe->GetMetrics(&metrics))) {
                thanksWordWidth = metrics.width;
            }
        }
    }
    const float supportTitleHeight =
        makeLayout(kSupportTitle, headingFormat.Get(), innerWidth, supportTitleLayout);
    const float supportBodyHeight =
        makeLayout(kSupportBody, bodyFormat.Get(), innerWidth, supportBodyLayout);
    const float authorLineHeight = makeLayout(kAuthorLine, footerFormat.Get(),
                                              static_cast<float>(contentWidth), authorLineLayout);

    const float cardHeight = (cardPad * 2.0F) + supportTitleHeight + (3.0F * s) +
                             supportBodyHeight + (6.0F * s) + chipHeight +
                             (6.0F * s) + chipHeight;

    float contentHeight = titleHeight + (3.0F * s) + subtitleHeight;
    contentHeight += (10.0F * s) + 1.0F + (10.0F * s);
    contentHeight += dataNoteHeight + (6.0F * s);
    contentHeight += thanksHeadingHeight + (3.0F * s) + thanksFontHeight;
    contentHeight += (10.0F * s) + 1.0F + (10.0F * s);
    contentHeight += cardHeight;
    contentHeight += 10.0F * s;
    contentHeight += authorLineHeight + (4.0F * s);
    const int bodyHeight =
        static_cast<int>(std::lround(contentHeight + (static_cast<float>(verticalPadding) * 2.0F)));

    bodyLeft_ = margin;
    bodyTop_ = margin;
    bodyWidth_ = bodyWidth;
    bodyHeight_ = bodyHeight;
    radius_ = static_cast<float>(radius);

    const int windowWidth = bodyWidth + (margin * 2);
    const int windowHeight = bodyHeight + margin + extraBottom;
    const int gap = std::max(6, static_cast<int>(std::lround(10.0F * s)));
    const int anchorCenter = (anchor_.left + anchor_.right) / 2;
    int windowX = anchorCenter - (windowWidth / 2);
    const int minimumX = static_cast<int>(monitor_.left) + 4;
    const int maximumX = std::max(minimumX, static_cast<int>(monitor_.right) - windowWidth - 4);
    windowX = std::clamp(windowX, minimumX, maximumX);
    int windowY = anchor_.top - gap - bodyHeight - margin;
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
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> badgeBrush;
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
            D2D1::ColorF(palette_.link.r, palette_.link.g, palette_.link.b, 0.12F),
            badgeBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }

    context->FillRoundedRectangle(bodyShape, bodyBrush.Get());
    context->DrawRoundedRectangle(bodyShape, borderBrush.Get(), 1.0F);

    const float left = static_cast<float>(bodyLeft_ + padding);
    const float right = static_cast<float>(bodyLeft_ + bodyWidth_ - padding);
    float y = static_cast<float>(bodyTop_ + verticalPadding);

    context->DrawTextLayout(D2D1::Point2F(left, y), titleLayout.Get(), textBrush.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
    icons_.Draw(context, appIcon_, left + titleWidth + appIconGap + (appIconSize / 2.0F),
                y + (titleHeight / 2.0F), appIconSize, palette_.icon);

    if (hasVersionBadge && versionLayout != nullptr) {
        const float badgeWidth = versionWidth + (18.0F * s);
        const float badgeHeight = versionHeight + (6.0F * s);
        const float badgeX = left;
        const float badgeY = y + ((titleHeight - badgeHeight) / 2.0F);
        const float cornerRadius = badgeHeight * 0.32F;
        context->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(badgeX, badgeY, badgeX + badgeWidth,
                                          badgeY + badgeHeight),
                              cornerRadius, cornerRadius),
            badgeBrush.Get());
        const float textX = badgeX + ((badgeWidth - versionWidth) / 2.0F);
        const float textY = badgeY + ((badgeHeight - versionHeight) / 2.0F);
        versionLayout->SetMaxWidth(versionWidth);
        context->DrawTextLayout(D2D1::Point2F(textX, textY), versionLayout.Get(),
                                textBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    }

    const float backCenterX = right - (backIconSize / 2.0F) - (4.0F * s);
    const float backCenterY = y + (titleHeight / 2.0F);
    const float backHitPad = 3.0F;
    backRect_.left = static_cast<LONG>(backCenterX - (backIconSize / 2.0F) - backHitPad);
    backRect_.right = static_cast<LONG>(backCenterX + (backIconSize / 2.0F) + backHitPad);
    backRect_.top = static_cast<LONG>(backCenterY - (backIconSize / 2.0F) - backHitPad);
    backRect_.bottom = static_cast<LONG>(backCenterY + (backIconSize / 2.0F) + backHitPad);
    separatorBrush->SetOpacity(hoverAnim_[static_cast<int>(Target::Back)]);
    context->FillEllipse(D2D1::Ellipse({backCenterX, backCenterY}, 14 * s, 14 * s),
                         separatorBrush.Get());
    separatorBrush->SetOpacity(1.0F);
    icons_.Draw(context, IconId::Back, backCenterX, backCenterY, backIconSize, palette_.icon);

    y += titleHeight + (3.0F * s);
    context->DrawTextLayout(D2D1::Point2F(left, y), subtitleLayout.Get(), mutedBrush.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
    y += subtitleHeight + (10.0F * s);
    context->DrawLine(D2D1::Point2F(left, y), D2D1::Point2F(right, y), separatorBrush.Get(), 1.0F);
    y += 1.0F + (10.0F * s);

    context->DrawTextLayout(D2D1::Point2F(left, y), dataNoteLayout.Get(), mutedBrush.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
    y += dataNoteHeight + (6.0F * s);
    context->DrawTextLayout(D2D1::Point2F(left, y), thanksHeadingLayout.Get(), textBrush.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
    y += thanksHeadingHeight + (3.0F * s);
    context->DrawTextLayout(D2D1::Point2F(left, y), thanksFontLayout.Get(), mutedBrush.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
    thanksFontRect_ = {};
    if (thanksWordWidth > 0.0F && thanksLinkFormat != nullptr && thanksFontLayout != nullptr) {
        DWRITE_TEXT_METRICS prefixMetrics{};
        const float prefixWidth =
            SUCCEEDED(thanksFontLayout->GetMetrics(&prefixMetrics))
                ? prefixMetrics.widthIncludingTrailingWhitespace
                : 0.0F;
        const float lineWidth = prefixWidth + thanksWordWidth;
        const float wordLeft = right - lineWidth;
        const float wordRight = wordLeft + thanksWordWidth;
        thanksFontRect_ = {static_cast<LONG>(wordLeft), static_cast<LONG>(y),
                           static_cast<LONG>(wordRight),
                           static_cast<LONG>(y + thanksFontHeight)};
        linkBrush->SetColor(Mix(palette_.link, palette_.linkHover,
                                hoverAnim_[static_cast<int>(Target::ThanksFont)]));
        context->DrawText(kThanksLinkWord, static_cast<UINT32>(std::size(kThanksLinkWord) - 1),
                          thanksLinkFormat.Get(),
                          D2D1::RectF(wordLeft, y, wordRight, y + thanksFontHeight),
                          linkBrush.Get());
    }
    y += thanksFontHeight + (10.0F * s);
    context->DrawLine(D2D1::Point2F(left, y), D2D1::Point2F(right, y), separatorBrush.Get(), 1.0F);
    y += 1.0F + (10.0F * s);

    const D2D1_ROUNDED_RECT cardShape =
        D2D1::RoundedRect(D2D1::RectF(left, y, right, y + cardHeight), 10.0F * s, 10.0F * s);
    context->FillRoundedRectangle(cardShape, chipBrush.Get());
    context->DrawRoundedRectangle(cardShape, chipBorderBrush.Get(), 1.0F);

    float cardY = y + cardPad;
    context->DrawTextLayout(D2D1::Point2F(left + cardPad, cardY), supportTitleLayout.Get(),
                            textBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    cardY += supportTitleHeight + (3.0F * s);
    context->DrawTextLayout(D2D1::Point2F(left + cardPad, cardY), supportBodyLayout.Get(),
                            mutedBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    cardY += supportBodyHeight + (6.0F * s);

    const float chipLeft = left + cardPad;
    const float chipRight = right - cardPad;
    const D2D1_ROUNDED_RECT chipShape = D2D1::RoundedRect(
        D2D1::RectF(chipLeft, cardY, chipRight, cardY + chipHeight), 8.0F * s, 8.0F * s);
    context->FillRoundedRectangle(chipShape, bodyBrush.Get());
    context->DrawRoundedRectangle(chipShape, chipBorderBrush.Get(), 1.0F);

    copyRect_.right = static_cast<LONG>(chipRight - (8.0F * s));
    copyRect_.left = static_cast<LONG>(static_cast<float>(copyRect_.right) - copySize);
    copyRect_.top = static_cast<LONG>(cardY + ((chipHeight - copySize) / 2.0F));
    copyRect_.bottom = static_cast<LONG>(static_cast<float>(copyRect_.top) + copySize);

    const float bluIconSize = std::round(16.0F * s);
    const float bluIconGap = 10.0F * s;
    const float numberLeft = chipLeft + (12.0F * s) + bluIconSize + bluIconGap;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> cardLabelLayout;
    float cardLabelWidth = 0.0F;
    if (SUCCEEDED(dwriteFactory->CreateTextLayout(
            kCardLabel, static_cast<UINT32>(std::size(kCardLabel) - 1),
            cardLabelFormat.Get(), 4096.0F, 4096.0F,
            cardLabelLayout.ReleaseAndGetAddressOf()))) {
        DWRITE_TEXT_METRICS metrics{};
        if (SUCCEEDED(cardLabelLayout->GetMetrics(&metrics))) {
            cardLabelWidth = metrics.width;
        }
    }
    const float labelRight = static_cast<float>(copyRect_.left) - (10.0F * s);
    const float labelLeft = labelRight - cardLabelWidth;
    const float numberRight = labelLeft - (8.0F * s);
    makeLayout(kCardDisplay, cardFormat.Get(), std::max(1.0F, numberRight - numberLeft), cardLayout);
    const float chipCenterY = cardY + (chipHeight / 2.0F);
    icons_.Draw(context, IconId::Blu,
                chipLeft + (12.0F * s) + (bluIconSize / 2.0F), chipCenterY, bluIconSize,
                palette_.icon);
    if (cardLayout != nullptr) {
        context->DrawTextLayout(
            D2D1::Point2F(numberLeft, chipCenterY - glyphCenterOffset(cardLayout.Get())),
            cardLayout.Get(), textBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
    if (cardLabelLayout != nullptr && cardLabelWidth > 0.0F) {
        cardLabelLayout->SetMaxWidth(cardLabelWidth);
        context->DrawTextLayout(
            D2D1::Point2F(labelLeft, chipCenterY - glyphCenterOffset(cardLabelLayout.Get())),
            cardLabelLayout.Get(), mutedBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    }

    const D2D1_POINT_2F copyCenter = D2D1::Point2F(
        (static_cast<float>(copyRect_.left) + static_cast<float>(copyRect_.right)) / 2.0F,
        (static_cast<float>(copyRect_.top) + static_cast<float>(copyRect_.bottom)) / 2.0F);
    separatorBrush->SetOpacity(hoverAnim_[static_cast<int>(Target::Copy)]);
    context->FillEllipse(D2D1::Ellipse({copyCenter.x, copyCenter.y}, 14 * s, 14 * s),
                         separatorBrush.Get());
    separatorBrush->SetOpacity(1.0F);
    if (copied_) {
        icons_.Draw(context, IconId::Check, copyCenter.x, copyCenter.y, 13.0F * s,
                    Color(45, 120, 78));
    } else {
        icons_.Draw(context, IconId::Copy, copyCenter.x, copyCenter.y, 14.0F * s, palette_.icon);
    }

    {
        const float starTop = cardY + chipHeight + (6.0F * s);
        const D2D1_RECT_F rect = D2D1::RectF(chipLeft, starTop, chipRight, starTop + chipHeight);
        starRect_ = {static_cast<LONG>(rect.left), static_cast<LONG>(rect.top),
                     static_cast<LONG>(rect.right), static_cast<LONG>(rect.bottom)};
        const float hover = hoverAnim_[static_cast<int>(Target::Star)];
        const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(rect, 8.0F * s, 8.0F * s);
        context->FillRoundedRectangle(shape, bodyBrush.Get());
        separatorBrush->SetOpacity(hover);
        context->FillRoundedRectangle(shape, separatorBrush.Get());
        separatorBrush->SetOpacity(1.0F);
        context->DrawRoundedRectangle(shape, chipBorderBrush.Get(), 1.0F);
        icons_.Draw(context, IconId::Star, rect.right - 18.0F * s, starTop + chipHeight / 2,
                    15.0F * s, Color(212, 148, 36));
        const float githubIconSize = std::round(16.0F * s);
        icons_.Draw(context, IconId::Github,
                    rect.left + (12.0F * s) + (githubIconSize / 2.0F),
                    starTop + (chipHeight / 2.0F), githubIconSize, palette_.icon);
        const auto starFormat = device_->CreateTextFormat(
            11.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
            DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (starFormat != nullptr) {
            context->DrawText(kStarText, static_cast<UINT32>(std::size(kStarText) - 1),
                              starFormat.Get(),
                              D2D1::RectF(rect.left, rect.top, rect.right - 36.0F * s,
                                          rect.bottom),
                              textBrush.Get());
        }
    }
    y += cardHeight + (10.0F * s);

    const float centerX = (left + right) / 2.0F;

    DWRITE_TEXT_METRICS authorMetrics{};
    const float authorWidth =
        authorLineLayout != nullptr &&
                SUCCEEDED(authorLineLayout->GetMetrics(&authorMetrics))
            ? authorMetrics.widthIncludingTrailingWhitespace
            : 0.0F;
    const float authorY = y;
    const float authorDrawX = centerX + (authorWidth / 2.0F) - static_cast<float>(contentWidth);
    authorRect_ = {};
    const size_t authorStart = std::wstring_view(kAuthorLine).find(kAuthorName);
    if (authorStart != std::wstring_view::npos && authorLineLayout != nullptr) {
        linkBrush->SetColor(Mix(palette_.link, palette_.linkHover,
                                hoverAnim_[static_cast<int>(Target::Author)]));
        ID2D1SolidColorBrush* const authorBrush = linkBrush.Get();
        authorLineLayout->SetDrawingEffect(authorBrush,
                                           DWRITE_TEXT_RANGE{
                                               static_cast<UINT32>(authorStart),
                                               static_cast<UINT32>(std::size(kAuthorName) - 1),
                                           });
        DWRITE_HIT_TEST_METRICS hit{};
        UINT32 actual = 0;
        if (SUCCEEDED(authorLineLayout->HitTestTextRange(
                static_cast<UINT32>(authorStart), static_cast<UINT32>(std::size(kAuthorName) - 1),
                0.0F, 0.0F, &hit, 1, &actual)) &&
            actual > 0) {
            authorRect_.left = static_cast<LONG>(authorDrawX + hit.left);
            authorRect_.top = static_cast<LONG>(authorY + hit.top);
            authorRect_.right = static_cast<LONG>(authorDrawX + hit.left + hit.width);
            authorRect_.bottom = static_cast<LONG>(authorY + hit.top + hit.height);
        }
    }
    if (authorLineLayout != nullptr) {
        context->DrawTextLayout(D2D1::Point2F(authorDrawX, authorY), authorLineLayout.Get(),
                                mutedBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
    y += authorLineHeight + (4.0F * s);

    const HRESULT drawResult = context->EndDraw();
    if (FAILED(drawResult)) {
        log::Error(L"about: EndDraw failed (0x%08lX)", static_cast<unsigned long>(drawResult));
        if (drawResult == D2DERR_RECREATE_TARGET || drawResult == DXGI_ERROR_DEVICE_REMOVED ||
            drawResult == DXGI_ERROR_DEVICE_RESET) {
            device_->MarkDeviceLost();
        }
        return false;
    }
    if (!surface_.Present()) {
        log::Error(L"about: Present failed");
        return false;
    }
    if (window_ != nullptr) {
        SetWindowPos(window_, HWND_TOPMOST, windowX, windowY, windowWidth, windowHeight,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    return true;
}

AboutWindow::Target AboutWindow::HitTest(POINT screenPoint) const {
    if (window_ == nullptr) {
        return Target::None;
    }
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == 0) {
        return Target::None;
    }
    if (PtInRect(&backRect_, point) != 0) {
        return Target::Back;
    }
    if (PtInRect(&copyRect_, point) != 0) {
        return Target::Copy;
    }
    if (PtInRect(&authorRect_, point) != 0) {
        return Target::Author;
    }
    if (PtInRect(&starRect_, point) != 0) {
        return Target::Star;
    }
    if (PtInRect(&thanksFontRect_, point) != 0) {
        return Target::ThanksFont;
    }
    return Target::None;
}

void AboutWindow::UpdateHover(POINT screenPoint) {
    const Target target = HitTest(screenPoint);
    if (target != hovered_) {
        hovered_ = target;
        SetTimer(window_, kUiTimerId, 15, nullptr);
    }
    const bool link = target == Target::Back || target == Target::Copy ||
                      target == Target::Author || target == Target::Star ||
                      target == Target::ThanksFont;
    SetCursor(LoadCursorW(nullptr, link ? IDC_HAND : IDC_ARROW));
}

void AboutWindow::CopyCardNumber() {
    if (window_ == nullptr) {
        return;
    }
    const size_t bytes = std::size(kCardNumber) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory == nullptr) {
        return;
    }
    void* data = GlobalLock(memory);
    if (data == nullptr) {
        GlobalFree(memory);
        return;
    }
    std::memcpy(data, kCardNumber, bytes);
    GlobalUnlock(memory);
    if (OpenClipboard(window_) == 0) {
        GlobalFree(memory);
        return;
    }
    EmptyClipboard();
    if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr) {
        GlobalFree(memory);
    }
    CloseClipboard();

    copied_ = true;
    copiedUntil_ = GetTickCount64() + kCopyFeedbackMs;
    SetTimer(window_, kCopyTimerId, 100, nullptr);
    Render();
    motion_.ApplyFrame(motion_.alpha(), 0);
}

void AboutWindow::OnCopyTimer() {
    if (window_ == nullptr) {
        return;
    }
    if (GetTickCount64() < copiedUntil_) {
        return;
    }
    KillTimer(window_, kCopyTimerId);
    if (!copied_) {
        return;
    }
    copied_ = false;
    Render();
    motion_.ApplyFrame(motion_.alpha(), 0);
}

LRESULT CALLBACK AboutWindow::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    return WindowProcDispatch<AboutWindow>(window, message, wParam, lParam,
                                           &AboutWindow::HandleMessage);
}

LRESULT AboutWindow::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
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
            UpdateHover(point);
            return 0;
        }
        case WM_MOUSELEAVE:
            hovered_ = Target::None;
            SetTimer(window, kUiTimerId, 15, nullptr);
            return 0;
        case WM_SETCURSOR:
            return TRUE;
        case WM_LBUTTONDOWN: {
            POINT point{};
            GetCursorPos(&point);
            pressed_ = HitTest(point);
            if (pressed_ != Target::None) {
                SetCapture(window);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            const Target pressed = pressed_;
            pressed_ = Target::None;
            if (GetCapture() == window) {
                ReleaseCapture();
            }
            if (pressed == Target::None) {
                return 0;
            }
            POINT point{};
            GetCursorPos(&point);
            if (HitTest(point) != pressed) {
                return 0;
            }
            switch (pressed) {
                case Target::Back:
                    Hide();
                    if (backHandler_) {
                        backHandler_();
                    }
                    break;
                case Target::Copy:
                    CopyCardNumber();
                    break;
                case Target::Star:
                    ShellExecuteW(nullptr, L"open", kRepoUrl, nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                case Target::Author:
                    ShellExecuteW(nullptr, L"open", kAuthorUrl, nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                case Target::ThanksFont:
                    ShellExecuteW(nullptr, L"open", kEstedadUrl, nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                default:
                    break;
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            pressed_ = Target::None;
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
            }
            return 0;
        case WM_TIMER:
            if (wParam == kUiTimerId) {
                bool settled = true;
                for (int i = 0; i < 6; ++i) {
                    const float target = static_cast<int>(hovered_) == i ? 1.0F : 0.0F;
                    hoverAnim_[i] = Approach(hoverAnim_[i], target);
                    settled = settled && hoverAnim_[i] == target;
                }
                Render();
                motion_.ApplyFrame(motion_.alpha(), 0);
                if (settled) KillTimer(window, kUiTimerId);
                return 0;
            }
            if (wParam == kAnimationTimerId) {
                Animate();
                return 0;
            }
            if (wParam == kCopyTimerId) {
                OnCopyTimer();
                return 0;
            }
            break;
        case WM_NCHITTEST:
        case WM_ERASEBKGND:
            return HTCLIENT;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        case WM_DESTROY:
            KillTimer(window, kAnimationTimerId);
            KillTimer(window, kCopyTimerId);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool AboutWindow::Show(HWND owner, const RECT& anchor, const RECT& monitor, UINT dpi) {
    if (window_ == nullptr) {
        return false;
    }
    anchor_ = anchor;
    monitor_ = monitor;
    dpi_ = dpi;
    hovered_ = Target::None;
    std::fill(std::begin(hoverAnim_), std::end(hoverAnim_), 0.0F);
    copied_ = false;
    KillTimer(window_, kCopyTimerId);

    SetWindowLongPtrW(window_, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner));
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

void AboutWindow::Hide() {
    if (!motion_.IsVisible()) {
        return;
    }
    KillTimer(window_, kCopyTimerId);
    StopAnimationTimer();
    motion_.HideNow();
    if (window_ != nullptr) {
        ShowWindow(window_, SW_HIDE);
    }
    hovered_ = Target::None;
    pressed_ = Target::None;
    copied_ = false;
}

void AboutWindow::Animate() {
    if (motion_.phase() != CardMotion::Phase::Showing) {
        StopAnimationTimer();
        return;
    }
    if (motion_.Tick()) {
        StopAnimationTimer();
    }
}

void AboutWindow::StartAnimationTimer() {
    if (window_ == nullptr) {
        return;
    }
    KillTimer(window_, kAnimationTimerId);
    SetTimer(window_, kAnimationTimerId, 15, nullptr);
}

void AboutWindow::StopAnimationTimer() {
    if (window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
    }
}

}
