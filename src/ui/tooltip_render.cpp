#include "tooltip_window.hpp"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

#include "app_info.hpp"
#include "d2d_paint.hpp"
#include "jalali.hpp"
#include "menu_metrics.hpp"
#include "menu_paint.hpp"

namespace segah {
namespace {

struct EventLayout {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    int height = 0;
    float firstLineCenter = 0.0F;
    bool holiday = false;
};

constexpr wchar_t kOfflineNote[] =
    L"داده‌های تقویم در دسترس نیست؛ برای نمایش تاریخ‌ها فایل db.sqlite باید "
    L"کنار برنامه باشد.";

constexpr const wchar_t* kPrayerLabels[6] = {
    L"اذان صبح",     L"طلوع خورشید", L"اذان ظهر",
    L"غروب خورشید", L"اذان مغرب",    L"نیمه‌شب شرعی",
};
constexpr int kPrayerPanelRight[3] = {0, 2, 4};
constexpr int kPrayerPanelLeft[3] = {1, 3, 5};
constexpr IconId kPrayerCellIcons[6] = {IconId::Dawn,   IconId::Sunrise, IconId::Sun,
                                        IconId::Sunset, IconId::Moon,    IconId::Midnight};

}

bool TooltipWindow::Render(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                           UINT dpi) {
    ID2D1DeviceContext* const context = surface_.Context();
    ID2D1Factory1* const d2dFactory = device_->D2DFactory();
    IDWriteFactory5* const dwriteFactory = device_->TextFactory();
    if (context == nullptr || d2dFactory == nullptr || dwriteFactory == nullptr) {
        return false;
    }
    scale_ = static_cast<float>(dpi) / 96.0F;
    const float s = scale_;
    const int margin = std::max(8, static_cast<int>(std::lround(12.0F * s)));
    const int padding = std::max(11, static_cast<int>(std::lround(15.0F * s)));
    const int minimumBodyWidth = std::max(220, static_cast<int>(std::lround(248.0F * s)));
    const int rowHeight = std::max(21, static_cast<int>(std::lround(29.0F * s)));
    const int arrowWidth = std::max(10, static_cast<int>(std::lround(14.0F * s)));
    const int arrowHeight = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int radius = std::max(9, static_cast<int>(std::lround(16.0F * s)));
    const int gap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    const int separatorGap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    int headerHeight = std::max(19, static_cast<int>(std::lround(26.0F * s)));
    const int headerGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    const int holidayHeight = std::max(16, static_cast<int>(std::lround(21.0F * s)));
    const int holidayGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));

    struct DateSegment {
        std::wstring text;
        std::wstring tip;
    };
    const bool hasDates = content.jalali.year > 0 && content.jalali.month >= 1 &&
                          content.jalali.month <= 12;
    std::vector<DateSegment> segments;
    segments.reserve(3);
    if (hasDates) {
        segments.push_back(
            {ToPersianDigits(std::to_wstring(content.jalali.day)) + L" " +
                 content.jalaliMonthName,
             ToPersianDigits(FormatDate(content.jalali))});
        if (content.hasHijri && content.showHijri) {
            segments.push_back(
                {ToPersianDigits(std::to_wstring(content.hijri.day)) + L" " +
                     content.hijriMonthName,
                 ToPersianDigits(FormatDate(content.hijri))});
        }
        segments.push_back({ToPersianDigits(std::to_wstring(content.gregorian.day)) + L" " +
                                content.gregorianMonthName,
                            ToPersianDigits(FormatDate(content.gregorian))});
    }

    const std::wstring headerText = content.weekday;

    const auto dateLineFormat = device_->CreateTextFormat(
        15.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_MEDIUM);
    const auto tipFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto weekdayFormat = device_->CreateTextFormat(
        18.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_MEDIUM);
    const auto occasionFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto holidayFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_MEDIUM);

    const auto noteFormat = device_->CreateTextFormat(
        11.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, DWRITE_FONT_WEIGHT_LIGHT);
    const auto prayerNameFormat = device_->CreateTextFormat(
        11.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_LIGHT);
    const auto prayerTimeFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_MEDIUM);
    const auto prayerTitleFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        DWRITE_FONT_WEIGHT_MEDIUM);
    if (dateLineFormat == nullptr || tipFormat == nullptr || weekdayFormat == nullptr ||
        occasionFormat == nullptr || holidayFormat == nullptr || noteFormat == nullptr ||
        prayerNameFormat == nullptr || prayerTimeFormat == nullptr ||
        prayerTitleFormat == nullptr) {
        return false;
    }

    occasionFormat->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_PROPORTIONAL, 1.05F, 1.0F);
    occasionFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

    if (!headerText.empty()) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> weekdayLayout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                headerText.c_str(), static_cast<UINT32>(headerText.size()), weekdayFormat.Get(),
                4096.0F, 4096.0F, weekdayLayout.ReleaseAndGetAddressOf()))) {
            DWRITE_TEXT_METRICS weekdayMetrics{};
            if (SUCCEEDED(weekdayLayout->GetMetrics(&weekdayMetrics)) &&
                weekdayMetrics.height > 0.0F) {
                headerHeight = static_cast<int>(std::ceil(weekdayMetrics.height));
            }
        }
    }

    const int bulletSpace = std::max(9, static_cast<int>(std::lround(13.0F * s)));
    std::vector<Occasion> events;
    events.reserve(content.occasions.size());
    for (const Occasion& occasion : content.occasions) {
        if (!occasion.text.empty()) {
            events.push_back(occasion);
        }
    }
    const int maximumBodyWidth = std::min(
        std::max(minimumBodyWidth, static_cast<int>(std::lround(380.0F * s))),
        std::max(minimumBodyWidth, static_cast<int>(monitor.right - monitor.left) - (margin * 4)));
    const int bodyWidth = maximumBodyWidth;

    const int noteGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    int noteHeight = 0;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> noteLayout;
    if (!content.hasData) {
        const float noteWidth = static_cast<float>(bodyWidth - (padding * 2));
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                kOfflineNote, static_cast<UINT32>(std::size(kOfflineNote) - 1), noteFormat.Get(),
                noteWidth, 4096.0F, noteLayout.ReleaseAndGetAddressOf())) &&
            noteLayout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(noteLayout->GetMetrics(&metrics))) {
                noteHeight = std::max(1, static_cast<int>(std::ceil(metrics.height + 1.0F)));
            }
        }
        if (noteHeight <= 0) {
            noteLayout.Reset();
        }
    }

    const int eventGap = std::max(2, static_cast<int>(std::lround(6.0F * s)));
    std::vector<EventLayout> eventLayouts;
    int eventsHeight = 0;
    for (size_t eventIndex = 0; eventIndex < events.size(); ++eventIndex) {
        const Occasion& occasion = events[eventIndex];
        EventLayout event;
        event.holiday = occasion.holiday;
        const float layoutWidth = static_cast<float>(bodyWidth - (padding * 2) - bulletSpace);
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(occasion.text.c_str(),
                                                      static_cast<UINT32>(occasion.text.size()),
                                                      occasionFormat.Get(), layoutWidth, 4096.0F,
                                                      event.layout.ReleaseAndGetAddressOf())) &&
            event.layout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(event.layout->GetMetrics(&metrics))) {
                if (metrics.lineCount > 0) {
                    std::vector<DWRITE_LINE_METRICS> lines(metrics.lineCount);
                    UINT32 lineCount = 0;
                    if (SUCCEEDED(event.layout->GetLineMetrics(lines.data(), metrics.lineCount,
                                                               &lineCount)) &&
                        lineCount > 0) {
                        event.firstLineCenter = std::max(4.0F, lines[0].baseline - (4.2F * s));
                    }
                }
                event.height = std::max(1, static_cast<int>(std::ceil(metrics.height + 1.0F)));
            }
        }
        if (event.firstLineCenter <= 0.0F) {
            event.firstLineCenter = 8.0F * s;
        }
        if (event.height <= 0) {
            event.height = std::max(20, static_cast<int>(std::lround(24.0F * s)));
        }
        eventsHeight += event.height;
        eventLayouts.push_back(std::move(event));
    }
    if (eventLayouts.size() > 1) {
        eventsHeight += eventGap * static_cast<int>(eventLayouts.size() - 1);
    }

    const int footerGap = content.prayer.visible
                              ? std::max(4, static_cast<int>(std::lround(8.0F * s)))
                              : std::max(6, static_cast<int>(std::lround(12.0F * s)));

    const int prayerPad = std::max(4, static_cast<int>(std::lround(8.0F * s)));
    const int prayerRowHeight = std::max(22, static_cast<int>(std::lround(30.0F * s)));

    int contentHeight = headerHeight + padding + headerGap + (hasDates ? rowHeight : 0);
    if (content.holiday) {
        contentHeight += holidayGap + holidayHeight;
    }
    if (noteLayout != nullptr) {
        contentHeight += noteGap + noteHeight;
    }
    if (!eventLayouts.empty()) {

        contentHeight += separatorGap + 1 + padding + eventsHeight;
    }
    if (content.prayer.visible) {
        contentHeight += separatorGap + 1 + prayerPad + prayerRowHeight;
    }
    contentHeight += footerGap;
    int bodyHeight = padding + contentHeight;
    bodyHeight = std::max(bodyHeight, (padding * 2) + headerHeight);
    const int updateHeight =
        update_.state == UpdateState::None ? 0 : static_cast<int>(std::lround(47.0F * s));
    const int baseHeight = bodyHeight + updateHeight;
    int calendarHeight = 0;

    const int sideWidth =
        expand_ > 0.0F ? std::min(bodyWidth,
                                  static_cast<int>(monitor.right - monitor.left) - bodyWidth -
                                      (margin * 4))
                       : 0;

    const int columnGap = std::max(8, static_cast<int>(std::lround(20.0F * s)));
    const int prayerCellH = std::max(22, static_cast<int>(std::lround(28.0F * s)));
    const int prayerPanelPad = std::max(5, static_cast<int>(std::lround(9.0F * s)));
    const int prayerTitleGap = std::max(2, static_cast<int>(std::lround(4.0F * s)));
    const std::wstring prayerTitle =
        L"اوقات شرعی به وقت " +
        (content.prayerCity.empty() ? std::wstring(kDefaultCityName) : content.prayerCity);
    int prayerTitleHeight = std::max(16, static_cast<int>(std::lround(20.0F * s)));
    {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> titleLayout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                prayerTitle.c_str(), static_cast<UINT32>(prayerTitle.size()),
                prayerTitleFormat.Get(), static_cast<float>(bodyWidth - (padding * 2)), 4096.0F,
                titleLayout.ReleaseAndGetAddressOf())) &&
            titleLayout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(titleLayout->GetMetrics(&metrics)) && metrics.height > 0.0F) {
                prayerTitleHeight = static_cast<int>(std::ceil(metrics.height + 0.5F));
            }
        }
    }
    if ((!content.prayer.visible || !content.prayerTimes.valid) && prayerExpand_ > 0.0F) {
        prayerExpanded_ = false;
    }
    const bool prayerPanelWanted =
        prayerExpand_ > 0.0F && content.prayer.visible && content.prayerTimes.valid;
    const int prayerPanelHeight =
        prayerPanelWanted
            ? (prayerPanelPad * 2 + prayerTitleHeight + prayerTitleGap + prayerCellH * 3)
            : 0;
    const int prayerPanelExtra = prayerPanelWanted ? (separatorGap + 1) : 0;
    const int prayerPanelTotal = prayerPanelHeight + prayerPanelExtra;
    if (expand_ > 0.0F) {
        month_.SetToday(content.jalali, content.holidaysOnly, content.showHijri);
        const int room = static_cast<int>(monitor.bottom - monitor.top) -
                         static_cast<int>(clock.bottom - clock.top) - baseHeight -
                         prayerPanelTotal - gap - arrowHeight - (margin * 2) - 4;
        calendarHeight = month_.Measure(*device_, static_cast<float>(bodyWidth - padding * 2),
                                        static_cast<float>(sideWidth - padding - columnGap),
                                        static_cast<float>(room), s);
    }
    const float eased = expand_ * expand_ * (3.0F - 2.0F * expand_);
    const float eventsEased = eventsExpand_ * eventsExpand_ * (3.0F - 2.0F * eventsExpand_);
    const int reveal = static_cast<int>(std::lround(calendarHeight * eased));
    const float prayerEased = prayerExpand_ * prayerExpand_ * (3.0F - 2.0F * prayerExpand_);
    const int prayerReveal =
        static_cast<int>(std::lround(static_cast<float>(prayerPanelHeight) * prayerEased));
    const int prayerExtraReveal =
        static_cast<int>(std::lround(static_cast<float>(prayerPanelExtra) * prayerEased));
    bodyHeight = baseHeight + reveal + prayerReveal + prayerExtraReveal;

    const int layoutHeight = baseHeight + calendarHeight + prayerPanelTotal;

    bodyLeft_ = margin;
    bodyWidth_ = bodyWidth;
    bodyHeight_ = bodyHeight;
    arrowWidth_ = arrowWidth;
    arrowHeight_ = arrowHeight;
    radius_ = static_cast<float>(radius);

    const int sideNow =
        static_cast<int>(std::lround(static_cast<float>(sideWidth) * eased * eventsEased));
    const int width = bodyWidth + sideWidth + (margin * 2);
    const int aboveHeight = margin + layoutHeight + arrowHeight + margin;
    const int aboveTargetY = clock.top - gap - (margin + layoutHeight + arrowHeight);
    const int belowHeight = margin + arrowHeight + layoutHeight + margin;
    above_ = true;
    if (aboveTargetY < monitor.top + 2) {
        above_ = false;
    }
    if (!above_) {
        const int belowTargetY = clock.bottom + gap - margin;
        if (belowTargetY + belowHeight > monitor.bottom - 2) {
            above_ = true;
        }
    }

    const int clockCenter = (clock.left + clock.right) / 2;
    const int mainWindow = bodyWidth + (margin * 2);
    const int minimumX = static_cast<int>(monitor.left) + 2;
    const int maximumX = std::max(minimumX, static_cast<int>(monitor.right) - mainWindow - 2);
    const int mainX = std::clamp(clockCenter - (mainWindow / 2), minimumX, maximumX);
    targetX_ = std::max(minimumX, mainX - sideWidth);
    bodyLeft_ = margin + (sideWidth - sideNow);
    bodyWidth_ = bodyWidth + sideNow;
    if (above_) {
        bodyTop_ = margin + (layoutHeight - bodyHeight);
        targetY_ = std::max(static_cast<int>(monitor.top) + 2, aboveTargetY);
    } else {
        bodyTop_ = margin + arrowHeight;
        targetY_ = clock.bottom + gap - margin;
    }
    const int leftArrowLimit = bodyLeft_ + radius + (arrowWidth / 2);
    const int rightArrowLimit = bodyLeft_ + bodyWidth_ - radius - (arrowWidth / 2);
    arrowCenter_ = std::clamp(clockCenter - targetX_, leftArrowLimit, rightArrowLimit);
    slideDistance_ = std::max(4, static_cast<int>(std::lround(6.0F * s)));

    const int windowHeight = above_ ? aboveHeight : belowHeight;
    if (!surface_.EnsureSurface(width, windowHeight)) {
        return false;
    }

    context->BeginDraw();
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->Clear(D2D1::ColorF(0.0F, 0.0F, 0.0F, 0.0F));

    const D2D1_RECT_F bodyRect = D2D1::RectF(
        static_cast<float>(bodyLeft_), static_cast<float>(bodyTop_),
        static_cast<float>(bodyLeft_ + bodyWidth_), static_cast<float>(bodyTop_ + bodyHeight));
    const D2D1_ROUNDED_RECT bodyShape = D2D1::RoundedRect(bodyRect, radius_, radius_);

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> const bodyBrush =
        CreateCardBrush(context, bodyRect, palette_.cardTop, palette_.cardBottom);
    if (bodyBrush == nullptr) {
        context->EndDraw();
        return false;
    }
    context->FillRoundedRectangle(bodyShape, bodyBrush.Get());

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> occasionBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> holidayBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> separatorBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> linkBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> mutedBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> tipTextBrush;
    if (FAILED(context->CreateSolidColorBrush(palette_.border,
                                              borderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.text, textBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.occasion,
                                              occasionBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.holiday,
                                              holidayBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.separator,
                                              separatorBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.link, linkBrush.ReleaseAndGetAddressOf())) ||
        FAILED(
            context->CreateSolidColorBrush(palette_.muted, mutedBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette_.cardTop,
                                              tipTextBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }
    context->DrawRoundedRectangle(bodyShape, borderBrush.Get(), 1.0F);

    const float baseY = above_ ? bodyRect.bottom - 1.0F : bodyRect.top + 1.0F;
    const float tipY = above_ ? bodyRect.bottom + static_cast<float>(arrowHeight)
                              : bodyRect.top - static_cast<float>(arrowHeight);
    const D2D1_POINT_2F arrowPoints[3] = {
        D2D1::Point2F(static_cast<float>(arrowCenter_) - (static_cast<float>(arrowWidth) / 2.0F),
                      baseY),
        D2D1::Point2F(static_cast<float>(arrowCenter_) + (static_cast<float>(arrowWidth) / 2.0F),
                      baseY),
        D2D1::Point2F(static_cast<float>(arrowCenter_), tipY),
    };
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> arrowBrush;
    const D2D1_COLOR_F arrowColor = above_ ? palette_.cardBottom : palette_.cardTop;
    if (FAILED(context->CreateSolidColorBrush(arrowColor, arrowBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> arrowGeometry;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> arrowSink;
    if (SUCCEEDED(d2dFactory->CreatePathGeometry(arrowGeometry.ReleaseAndGetAddressOf())) &&
        SUCCEEDED(arrowGeometry->Open(arrowSink.ReleaseAndGetAddressOf()))) {
        arrowSink->BeginFigure(arrowPoints[0], D2D1_FIGURE_BEGIN_FILLED);
        arrowSink->AddLine(arrowPoints[1]);
        arrowSink->AddLine(arrowPoints[2]);
        arrowSink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(arrowSink->Close())) {
            context->FillGeometry(arrowGeometry.Get(), arrowBrush.Get());
            context->DrawLine(arrowPoints[0], arrowPoints[2], borderBrush.Get(), 1.0F);
            context->DrawLine(arrowPoints[1], arrowPoints[2], borderBrush.Get(), 1.0F);
        }
    }

    const float right = static_cast<float>(bodyLeft_ + bodyWidth_ - padding);
    const float left = right - static_cast<float>(bodyWidth - (padding * 2));

    const float blockTop = static_cast<float>(bodyTop_ + padding);
    float rowTop = blockTop;
    if (!headerText.empty()) {
        const D2D1_RECT_F weekdayRect =
            D2D1::RectF(left, rowTop, right, rowTop + static_cast<float>(headerHeight));
        context->DrawText(headerText.c_str(), static_cast<UINT32>(headerText.size()),
                          weekdayFormat.Get(), weekdayRect,
                          content.holiday ? holidayBrush.Get() : textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
    }

    {
        const float iconSize =
            std::max(14.0F, std::min(19.0F, static_cast<float>(headerHeight) * 0.68F));
        const float step = iconSize + std::max(10.0F, 12.0F * s);
        const float centerY = rowTop + (static_cast<float>(headerHeight) / 2.0F);
        const auto button = [&](int index, IconId icon, int hotId, bool selected, RECT& hit) {
            const float centerX = left + (iconSize / 2.0F) + step * index;
            const float half = iconSize / 2.0F + 4.0F * s;
            const D2D1_RECT_F area = D2D1::RectF(centerX - half, centerY - half, centerX + half,
                                                 centerY + half);
            hit = {static_cast<LONG>(area.left), static_cast<LONG>(area.top),
                   static_cast<LONG>(area.right), static_cast<LONG>(area.bottom)};
            const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(area, 7.0F * s, 7.0F * s);
            if (selected) {
                linkBrush->SetOpacity(hotFooter_ == hotId ? 0.28F : 0.18F);
                context->FillRoundedRectangle(shape, linkBrush.Get());
                linkBrush->SetOpacity(1.0F);
            } else if (hotFooter_ == hotId) {
                context->FillRoundedRectangle(shape, separatorBrush.Get());
            }
            icons_.Draw(context, icon, centerX, centerY, iconSize,
                        selected ? palette_.link : palette_.icon);
        };
        button(0, IconId::More, 6, false, menuRect_);
        button(1, IconId::Pin, 5, pinned_, pinRect_);
        button(2, IconId::Calendar, 4, expanded_, openRect_);
    }
    rowTop += static_cast<float>(headerHeight);
    if (content.holiday) {
        rowTop += static_cast<float>(holidayGap);
        const D2D1_RECT_F holidayRect =
            D2D1::RectF(left, rowTop, right, rowTop + static_cast<float>(holidayHeight));
        const wchar_t* const kHolidayNote = L"امروز تعطیل است";
        context->DrawText(kHolidayNote, static_cast<UINT32>(std::size(L"امروز تعطیل است") - 1),
                          holidayFormat.Get(), holidayRect, holidayBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(holidayHeight);
    }
    rowTop += static_cast<float>(padding);
    DrawFadeRule(context, palette_.border, {left, rowTop}, {right, rowTop}, 1.0F * s,
        0.35F, false);
    rowTop += static_cast<float>(headerGap);

    float dateLineTop = rowTop;
    if (hasDates) {
        dateLineTop = rowTop;
        dateSegments_.clear();
        {
        const auto measureWidth = [&](const std::wstring& text,
                                      IDWriteTextFormat* format) -> float {
            Microsoft::WRL::ComPtr<IDWriteTextLayout> probe;
            if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                    text.c_str(), static_cast<UINT32>(text.size()), format, 4096.0F, 4096.0F,
                    probe.ReleaseAndGetAddressOf())) &&
                probe != nullptr) {
                DWRITE_TEXT_METRICS metrics{};
                if (SUCCEEDED(probe->GetMetrics(&metrics))) {
                    return std::ceil(
                        std::max(metrics.widthIncludingTrailingWhitespace, metrics.width));
                }
            }
            return 0.0F;
        };
        const std::wstring separator = L" · ";
        const float separatorWidth = measureWidth(separator, dateLineFormat.Get());
        float cursor = right;
        for (size_t index = 0; index < segments.size(); ++index) {
            const DateSegment& segment = segments[index];
            const float segmentWidth = measureWidth(segment.text, dateLineFormat.Get());
            const float segmentLeft = cursor - segmentWidth;
            const D2D1_RECT_F segmentRect = D2D1::RectF(
                segmentLeft, dateLineTop, cursor, dateLineTop + static_cast<float>(rowHeight));
            textBrush->SetColor(Mix(palette_.text, palette_.link, dateAnim_[index]));
            context->DrawText(segment.text.c_str(), static_cast<UINT32>(segment.text.size()),
                              dateLineFormat.Get(), segmentRect, textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            textBrush->SetColor(palette_.text);
            DateSegmentHit hit;
            hit.rect.left = static_cast<LONG>(std::floor(segmentLeft));
            hit.rect.right = static_cast<LONG>(std::ceil(cursor));
            hit.rect.top = static_cast<LONG>(std::floor(dateLineTop));
            hit.rect.bottom =
                static_cast<LONG>(std::ceil(dateLineTop + static_cast<float>(rowHeight)));
            hit.tip = segment.tip;
            dateSegments_.push_back(std::move(hit));
            cursor = segmentLeft;
            if (index + 1 < segments.size()) {
                const float separatorLeft = cursor - separatorWidth;
                context->DrawText(
                    separator.c_str(), static_cast<UINT32>(separator.size()), dateLineFormat.Get(),
                    D2D1::RectF(separatorLeft, dateLineTop, cursor,
                                dateLineTop + static_cast<float>(rowHeight)),
                    mutedBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
                cursor = separatorLeft;
            }
        }
    }
    rowTop += static_cast<float>(rowHeight);
    } else {
        dateSegments_.clear();
    }

    if (noteLayout != nullptr) {
        rowTop += static_cast<float>(noteGap);
        context->DrawTextLayout(D2D1::Point2F(left, rowTop), noteLayout.Get(), mutedBrush.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_NONE);
        rowTop += static_cast<float>(noteHeight);
    }

    if (!eventLayouts.empty()) {
        rowTop += static_cast<float>(separatorGap);
        const float separatorTop = rowTop;
        DrawFadeRule(context, palette_.border, {left, separatorTop}, {right, separatorTop}, 1.0F,
            0.35F, false);
        rowTop += 1.0F + static_cast<float>(padding);
        for (const EventLayout& event : eventLayouts) {
            ID2D1Brush* const eventBrush = event.holiday ? holidayBrush.Get() : occasionBrush.Get();
            context->DrawTextLayout(D2D1::Point2F(left, rowTop), event.layout.Get(), eventBrush,
                                    D2D1_DRAW_TEXT_OPTIONS_NONE);
            const float bulletRadius = std::max(1.5F, 1.9F * s);
            const float bulletX = right - bulletRadius - (2.0F * s);
            context->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(bulletX, rowTop + event.firstLineCenter), bulletRadius,
                              bulletRadius),
                eventBrush);
            rowTop += static_cast<float>(event.height) + static_cast<float>(eventGap);
        }
    }

    const auto paintPrayerPanel = [&](float panelFlowTop, bool upward) {
        const float flowBottom = panelFlowTop + static_cast<float>(prayerReveal);
        const float pad = static_cast<float>(prayerPanelPad);
        const float cellH = static_cast<float>(prayerCellH);
        const float titleH = static_cast<float>(prayerTitleHeight);
        const float titleGapF = static_cast<float>(prayerTitleGap);
        const float cellsHeight = cellH * 3.0F;
        const float titleTop =
            upward ? flowBottom - static_cast<float>(prayerPanelHeight) + pad
                   : panelFlowTop + pad;
        const float cellBottom =
            upward ? flowBottom - pad : panelFlowTop + pad + titleH + titleGapF + cellsHeight;
        const float cellTop = cellBottom - cellsHeight;
        const float midX = (left + right) / 2.0F;
        const float colGap = std::max(10.0F, 14.0F * s);
        const D2D1_RECT_F rightCol =
            D2D1::RectF(midX + colGap, cellTop, right, cellBottom);
        const D2D1_RECT_F leftCol =
            D2D1::RectF(left, cellTop, midX - colGap, cellBottom);

        context->PushAxisAlignedClip(
            D2D1::RectF(left, panelFlowTop, right, flowBottom),
            D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        prayerTitleRect_ = {static_cast<LONG>(left), static_cast<LONG>(titleTop),
                            static_cast<LONG>(right),
                            static_cast<LONG>(titleTop + titleH + titleGapF)};
        context->DrawText(prayerTitle.c_str(), static_cast<UINT32>(prayerTitle.size()),
                          prayerTitleFormat.Get(),
                          D2D1::RectF(left, titleTop, right, titleTop + titleH), textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);

        DrawFadeRule(context, palette_.border, {midX, cellTop}, {midX, cellBottom}, 1.0F * s,
            0.25F, true);

        const PrayerTimes& times = content.prayerTimes;
        const int allTimes[6] = {times.fajr,   times.sunrise, times.dhuhr,
                                 times.sunset, times.maghrib, times.midnight};
        const float timeW = 48.0F * s;
        const auto cellText = [&](const D2D1_RECT_F& col, int slot, int index) {
            const D2D1_RECT_F cell =
                D2D1::RectF(col.left, cellTop + slot * cellH, col.right,
                            cellTop + (slot + 1) * cellH);
            const int minutes = allTimes[index];
            const bool current = index == content.prayer.icon;
            std::wstring clock;
            if (minutes < 0) {
                clock = L"—";
            } else {
                wchar_t buffer[16]{};
                swprintf(buffer, std::size(buffer), L"%d:%02d", minutes / 60,
                         minutes % 60);
                clock = ToPersianDigits(std::wstring(buffer));
            }
            const D2D1_RECT_F timeRect =
                D2D1::RectF(cell.left, cell.top, cell.left + timeW, cell.bottom);
            context->DrawText(clock.c_str(), static_cast<UINT32>(clock.size()),
                              prayerTimeFormat.Get(), timeRect,
                              current ? linkBrush.Get() : textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            icons_.Draw(context, kPrayerCellIcons[index], cell.right - (10.0F * s),
                        cell.top + cellH * 0.5F, 14.0F * s,
                        current ? palette_.link : palette_.muted);
            const D2D1_RECT_F nameRect = D2D1::RectF(
                cell.left + timeW + (8.0F * s), cell.top,
                cell.right - (22.0F * s), cell.bottom);
            context->DrawText(kPrayerLabels[index],
                              static_cast<UINT32>(wcslen(kPrayerLabels[index])),
                              prayerNameFormat.Get(), nameRect,
                              current ? linkBrush.Get() : mutedBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        };
        for (int row = 0; row < 3; ++row) {
            cellText(rightCol, row, kPrayerPanelRight[row]);
            cellText(leftCol, row, kPrayerPanelLeft[row]);
        }

        context->PopAxisAlignedClip();
    };

    prayerToggleRect_ = {};
    prayerTitleRect_ = {};
    if (content.prayer.visible) {
        if (!eventLayouts.empty()) {
            rowTop -= static_cast<float>(eventGap);
        }
        if (above_ && prayerReveal > 0) {
            const float extra = static_cast<float>(prayerExtraReveal);
            if (extra > 0.0F) {
                const float ruleTop = rowTop + extra - 1.0F;
                DrawFadeRule(context, palette_.border, {left, ruleTop}, {right, ruleTop}, 1.0F * s,
                    0.35F, false);
                rowTop += extra;
            }
            paintPrayerPanel(rowTop, true);
            rowTop += static_cast<float>(prayerReveal);
        }
        rowTop += static_cast<float>(separatorGap);

        DrawFadeRule(context, palette_.border, {left, rowTop}, {right, rowTop}, 1.0F * s,
            0.35F, false);
        rowTop += 1.0F + static_cast<float>(prayerPad);
        const bool blinking = content.prayer.alert && blinkOn_;
        const int icon = content.prayer.icon;
        if (icon >= 0 && icon < 6) {
            icons_.Draw(context, kPrayerCellIcons[icon], right - 9.0F * s,
                        rowTop + static_cast<float>(prayerRowHeight) / 2.0F, 17.0F * s,
                        blinking ? palette_.holiday : palette_.link);
        }
        const D2D1_RECT_F prayerTextRect = D2D1::RectF(
            left, rowTop, right - (24.0F * s), rowTop + static_cast<float>(prayerRowHeight));
        context->DrawText(content.prayer.text.c_str(),
                          static_cast<UINT32>(content.prayer.text.size()), holidayFormat.Get(),
                          prayerTextRect, blinking ? holidayBrush.Get() : linkBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        prayerToggleRect_ = {static_cast<LONG>(left), static_cast<LONG>(rowTop),
                             static_cast<LONG>(right),
                             static_cast<LONG>(rowTop + static_cast<float>(prayerRowHeight))};
        rowTop += static_cast<float>(prayerRowHeight);
        if (!above_ && prayerReveal > 0) {
            const float extra = static_cast<float>(prayerExtraReveal);
            if (extra > 0.0F) {
                const float ruleTop = rowTop + extra - 1.0F;
                DrawFadeRule(context, palette_.border, {left, ruleTop}, {right, ruleTop}, 1.0F * s,
                    0.35F, false);
                rowTop += extra;
            }
            paintPrayerPanel(rowTop, false);
            rowTop += static_cast<float>(prayerReveal);
        }
    }

    {
        const float bottom = static_cast<float>(bodyTop_ + bodyHeight);
        const float toggleTop = bottom;
        const float calendarTop = toggleTop - static_cast<float>(reveal);
        if (reveal > 0) {
            const D2D1_RECT_F side = D2D1::RectF(
                static_cast<float>(margin + padding), static_cast<float>(bodyTop_ + padding),
                static_cast<float>(margin + sideWidth - columnGap),
                bottom - static_cast<float>(padding));
            context->PushAxisAlignedClip(
                D2D1::RectF(static_cast<float>(bodyLeft_ + 1), static_cast<float>(bodyTop_),
                            right + 2.0F, bottom),
                D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            month_.Draw(*device_, context, icons_, palette_, left, calendarTop, side);
            context->PopAxisAlignedClip();

            if (eventsEased > 0.01F) {
                const float ruleX = (side.right + left) / 2.0F;
                const float ruleTop = static_cast<float>(bodyTop_ + padding);
                const float ruleBottom = bottom - static_cast<float>(padding);
                DrawFadeRule(context, palette_.border, {ruleX, ruleTop}, {ruleX, ruleBottom}, 1.0F * s,
                    0.15F, true);
            }
        }
        const auto line = [&](const std::wstring& value, float x1, float y1, float x2,
                              ID2D1Brush* brush) {
            context->DrawText(value.c_str(), static_cast<UINT32>(value.size()),
                              holidayFormat.Get(), D2D1::RectF(x1, y1, x2, y1 + 24.0F * s),
                              brush);
        };
        notesRect_ = {};
        installRect_ = {};
        if (updateHeight > 0) {
            float y = calendarTop - static_cast<float>(updateHeight);
            DrawFadeRule(context, palette_.border, {left, y}, {right, y}, 1.0F * s,
                0.35F, false);
            y += 1.0F + static_cast<float>(prayerPad);
            const float rowH = static_cast<float>(prayerRowHeight);
            const float buttonW = 96.0F * s;
            const float buttonH = 26.0F * s;
            const float buttonTop = y + ((rowH - buttonH) / 2.0F);
            const D2D1_RECT_F button =
                D2D1::RectF(left, buttonTop, left + buttonW, buttonTop + buttonH);
            const auto buttonFormat = device_->CreateTextFormat(
                12.5F * s, DWRITE_TEXT_ALIGNMENT_CENTER,
                DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_NO_WRAP,
                DWRITE_PARAGRAPH_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_MEDIUM);
            const bool busy = update_.state == UpdateState::Downloading ||
                              update_.state == UpdateState::Ready;
            const bool downloading = update_.state == UpdateState::Downloading;
            const std::wstring updateTitle =
                L"نسخهٔ جدید (" + update_.version + L") منتشر شد";
            const float titleLeft =
                left + (update_.downloadUrl.empty() ? 0.0F : buttonW + 8.0F * s);
            Microsoft::WRL::ComPtr<IDWriteTextLayout> titleProbe;
            float titleTextWidth = 0.0F;
            if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                    updateTitle.c_str(), static_cast<UINT32>(updateTitle.size()),
                    holidayFormat.Get(), 4096.0F, 4096.0F,
                    titleProbe.ReleaseAndGetAddressOf())) &&
                titleProbe != nullptr) {
                DWRITE_TEXT_METRICS metrics{};
                if (SUCCEEDED(titleProbe->GetMetrics(&metrics))) {
                    titleTextWidth = std::max(metrics.widthIncludingTrailingWhitespace,
                                              metrics.width);
                }
            }
            if (!update_.notesUrl.empty() && titleTextWidth > 0.0F) {
                notesRect_ = {
                    static_cast<LONG>(std::max(titleLeft, right - titleTextWidth - 4.0F * s)),
                    static_cast<LONG>(y), static_cast<LONG>(right),
                    static_cast<LONG>(y + rowH)};
            }
            const bool updateBlinking = updateAlert_ && blinkOn_;
            ID2D1Brush* const titleBrush =
                updateBlinking ? holidayBrush.Get()
                               : (!update_.notesUrl.empty() ? linkBrush.Get()
                                                            : textBrush.Get());
            if (titleTextWidth > 0.0F) {
                context->DrawText(updateTitle.c_str(), static_cast<UINT32>(updateTitle.size()),
                                  holidayFormat.Get(),
                                  D2D1::RectF(right - titleTextWidth, y, right, y + rowH),
                                  titleBrush, D2D1_DRAW_TEXT_OPTIONS_NONE,
                                  DWRITE_MEASURING_MODE_NATURAL);
            }
            if (!update_.downloadUrl.empty()) {
                context->FillRoundedRectangle(
                    D2D1::RoundedRect(button, 6 * s, 6 * s),
                    (hotFooter_ == 3 ? borderBrush.Get() : separatorBrush.Get()));
                if (!busy) {
                    installRect_ = {static_cast<LONG>(button.left),
                                    static_cast<LONG>(button.top),
                                    static_cast<LONG>(button.right),
                                    static_cast<LONG>(button.bottom)};
                }
                if (downloading) {
                    const int pct = update_.progress;
                    if (pct >= 0 && buttonFormat != nullptr) {
                        const std::wstring pctText =
                            ToPersianDigits(std::to_wstring(pct)) + L"٪";
                        context->DrawText(pctText.c_str(),
                                          static_cast<UINT32>(pctText.size()),
                                          buttonFormat.Get(), button, linkBrush.Get());
                    } else {
                        const float cx = (button.left + button.right) * 0.5F;
                        const float cy = (button.top + button.bottom) * 0.5F;
                        const float ringRadius = 6.0F * s;
                        context->DrawEllipse(
                            D2D1::Ellipse(D2D1::Point2F(cx, cy), ringRadius, ringRadius),
                            borderBrush.Get(), 1.6F * s);
                        constexpr float kPi = 3.14159265F;
                        constexpr int kArcSegments = 40;
                        const float startAngle =
                            static_cast<float>(GetTickCount64() % 2000) * 0.18F - 90.0F;
                        const float startRad = startAngle * kPi / 180.0F;
                        const float sweepRad = 100.0F * kPi / 180.0F;
                        D2D1_POINT_2F previous{cx + ringRadius * std::cos(startRad),
                                              cy + ringRadius * std::sin(startRad)};
                        for (int i = 1; i <= kArcSegments; ++i) {
                            const float angle =
                                startRad + sweepRad * static_cast<float>(i) / kArcSegments;
                            const D2D1_POINT_2F point{cx + ringRadius * std::cos(angle),
                                                     cy + ringRadius * std::sin(angle)};
                            context->DrawLine(previous, point, linkBrush.Get(), 2.0F * s);
                            previous = point;
                        }
                    }
                } else if (update_.state == UpdateState::Ready) {
                    const float cx = (button.left + button.right) * 0.5F;
                    const float cy = (button.top + button.bottom) * 0.5F;
                    const float k = 3.5F * s;
                    context->DrawLine({cx - k, cy}, {cx - k * 0.2F, cy + k * 0.9F},
                                      linkBrush.Get(), 2.0F * s);
                    context->DrawLine({cx - k * 0.2F, cy + k * 0.9F}, {cx + k * 1.3F, cy - k},
                                      linkBrush.Get(), 2.0F * s);
                } else if (buttonFormat != nullptr) {
                    const wchar_t* label =
                        update_.state == UpdateState::Failed ? L"تلاش دوباره" : L"به‌روزرسانی";
                    context->DrawText(label, static_cast<UINT32>(wcslen(label)),
                                      buttonFormat.Get(), button,
                                      busy ? mutedBrush.Get() : linkBrush.Get());
                }
            }
        }

    }

    if (menuOpen_) {
        const float menuMargin = menu::kMargin * s;
        const float menuRowH = menu::kRowHeight * s;
        const auto menuFormat = device_->CreateTextFormat(
            menu::kFontSize * s, DWRITE_TEXT_ALIGNMENT_LEADING,
            DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_NO_WRAP,
            DWRITE_PARAGRAPH_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_MEDIUM);
        const float menuGap = menu::kSeparatorGap * s;
        const float menuW = menu::kWidth * s + menuMargin * 2.0F;
        const float menuH = menuRowH * 3.0F + menuGap + menuMargin * 2.0F;
        float menuLeft = static_cast<float>(menuRect_.left);
        float menuTop = static_cast<float>(menuRect_.bottom) + 4.0F * s;

        menuLeft = std::clamp(menuLeft, static_cast<float>(bodyLeft_) + 6.0F * s,
                              static_cast<float>(bodyLeft_ + bodyWidth_) - menuW - 6.0F * s);
        if (menuTop + menuH > static_cast<float>(bodyTop_ + bodyHeight_) - 6.0F * s) {
            menuTop = static_cast<float>(menuRect_.top) - menuH - 4.0F * s;
        }
        menuTop = std::clamp(menuTop, static_cast<float>(bodyTop_) + 6.0F * s,
                             std::max(static_cast<float>(bodyTop_) + 6.0F * s,
                                      static_cast<float>(bodyTop_ + bodyHeight_) - menuH - 6.0F * s));
        const D2D1_RECT_F menuBody = D2D1::RectF(menuLeft + menuMargin, menuTop + menuMargin,
                                                 menuLeft + menuW - menuMargin,
                                                 menuTop + menuH - menuMargin);

        {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> menuBrush;
            if (SUCCEEDED(context->CreateSolidColorBrush(palette_.text, menuBrush.ReleaseAndGetAddressOf()))) {
                menu_paint::DrawPanel(context, menuBrush.Get(), palette_, menuBody, s);
                for (int i = 0; i < 3; ++i) {
                    const float menuRowTop =
                        menuBody.top + i * menuRowH + (i == 2 ? menuGap : 0.0F);
                    const float rowBottom = menuRowTop + menuRowH;
                    menuRows_[i] = {static_cast<LONG>(menuBody.left),
                                    static_cast<LONG>(menuRowTop),
                                    static_cast<LONG>(menuBody.right),
                                    static_cast<LONG>(rowBottom)};
                    menu_paint::DrawRow(context, menuBrush.Get(), icons_, palette_,
                                        menuFormat.Get(),
                                        D2D1::RectF(menuBody.left, menuRowTop, menuBody.right,
                                                    rowBottom),
                                        i, i == menuHot_, s);
                }
            }
        }
    }

    if (hoveredDate_ >= 0 && hoveredDate_ < static_cast<int>(dateSegments_.size())) {
        const DateSegmentHit& segment = dateSegments_[static_cast<size_t>(hoveredDate_)];
        float tipWidth = 0.0F;
        float tipHeight = 0.0F;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> tipLayout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                segment.tip.c_str(), static_cast<UINT32>(segment.tip.size()), tipFormat.Get(),
                4096.0F, 4096.0F, tipLayout.ReleaseAndGetAddressOf())) &&
            tipLayout != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(tipLayout->GetMetrics(&metrics))) {
                tipWidth =
                    std::ceil(std::max(metrics.widthIncludingTrailingWhitespace, metrics.width));
                tipHeight = std::ceil(metrics.height);
            }
        }
        if (tipWidth > 0.0F && tipHeight > 0.0F) {
            const float tipPadX = std::max(7.0F, 9.0F * s);
            const float tipPadY = std::max(4.0F, 5.0F * s);
            const float boxWidth = tipWidth + (tipPadX * 2.0F);
            const float boxHeight = tipHeight + (tipPadY * 2.0F);
            const float segmentCenter =
                (static_cast<float>(segment.rect.left) + static_cast<float>(segment.rect.right)) /
                2.0F;
            const float boxLeft = std::clamp(segmentCenter - (boxWidth / 2.0F), left + 1.0F,
                                             std::max(left + 1.0F, right - boxWidth - 1.0F));
            const float bodyTop = static_cast<float>(bodyTop_);
            const float bodyBottom = static_cast<float>(bodyTop_ + bodyHeight_) - 1.0F;
            float boxTop = static_cast<float>(segment.rect.top) - boxHeight - (3.0F * s);
            boxTop = std::min(std::max(boxTop, bodyTop + 1.0F),
                              std::max(bodyTop + 1.0F, bodyBottom - boxHeight));
            const D2D1_ROUNDED_RECT tipShape = D2D1::RoundedRect(
                D2D1::RectF(boxLeft, boxTop, boxLeft + boxWidth, boxTop + boxHeight), 6.0F * s,
                6.0F * s);
            textBrush->SetOpacity(dateAnim_[hoveredDate_]);
            borderBrush->SetOpacity(dateAnim_[hoveredDate_]);
            tipTextBrush->SetOpacity(dateAnim_[hoveredDate_]);
            context->FillRoundedRectangle(tipShape, textBrush.Get());
            context->DrawRoundedRectangle(tipShape, borderBrush.Get(), 1.0F);
            context->DrawText(
                segment.tip.c_str(), static_cast<UINT32>(segment.tip.size()), tipFormat.Get(),
                D2D1::RectF(boxLeft + tipPadX, boxTop + tipPadY, boxLeft + boxWidth - tipPadX,
                            boxTop + boxHeight - tipPadY),
                tipTextBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        }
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
        SetWindowPos(window_, HWND_TOPMOST, targetX_, targetY_, width, windowHeight,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    return true;
}

}
