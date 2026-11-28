#include "tooltip_window.hpp"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

#include "d2d_paint.hpp"
#include "jalali.hpp"
#include "theme.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kTooltipClass[] = L"SegahTooltipWindow";
constexpr UINT_PTR kAnimationTimerId = 1;

struct DateRow {
    std::wstring date;
    std::wstring month;
};

struct EventLayout {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    int height = 0;
    float firstLineCenter = 0.0F;
    bool holiday = false;
    std::wstring url;
    std::wstring text;
};

// An occasion that has no page of its own is searched on Google when it is
// clicked. The text is Persian, so it is percent-encoded from UTF-8; only the
// characters RFC 3986 leaves unreserved are kept as they are, and a space is
// written as the + that a search query expects.
std::wstring GoogleSearchUrl(const std::wstring& text) {
    static constexpr wchar_t kHexDigits[] = L"0123456789ABCDEF";
    std::wstring url = L"https://www.google.com/search?q=";
    const int length = static_cast<int>(text.size());
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return url;
    }
    std::string utf8(static_cast<size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, text.c_str(), length, utf8.data(), size, nullptr,
                            nullptr) <= 0) {
        return url;
    }
    for (const char raw : utf8) {
        const unsigned char byte = static_cast<unsigned char>(raw);
        if ((byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
            (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' || byte == '.' ||
            byte == '~') {
            url.push_back(static_cast<wchar_t>(byte));
        } else if (byte == ' ') {
            url.push_back(L'+');
        } else {
            url.push_back(L'%');
            url.push_back(kHexDigits[byte / 16]);
            url.push_back(kHexDigits[byte % 16]);
        }
    }
    return url;
}

}  // namespace

TooltipWindow::~TooltipWindow() {
    Destroy();
}

bool TooltipWindow::Create(GraphicsDevice& device, HINSTANCE instance) {
    if (window_ != nullptr) {
        return true;
    }
    device_ = &device;
    instance_ = instance;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = nullptr;
    windowClass.lpszClassName = kTooltipClass;

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Destroy();
        return false;
    }
    classRegistered_ = true;

    window_ = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kTooltipClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (window_ == nullptr || !surface_.Initialize(device) || !surface_.BindWindow(window_)) {
        Destroy();
        return false;
    }
    motion_.Attach(device.CompositionDevice(), surface_.Visual(), surface_.Effects());
    return true;
}

void TooltipWindow::Destroy() {
    StopAnimationTimer();
    if (window_ != nullptr && (IsWindow(window_) != 0)) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
    surface_.Shutdown();
    motion_.Attach(nullptr, nullptr, nullptr);
    if (classRegistered_ && instance_ != nullptr) {
        UnregisterClassW(kTooltipClass, instance_);
        classRegistered_ = false;
    }
    device_ = nullptr;
    links_.clear();
    hoveredLink_ = -1;
}

bool TooltipWindow::Render(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                           UINT dpi) {
    ID2D1DeviceContext* const context = surface_.Context();
    ID2D1Factory1* const d2dFactory = device_->D2DFactory();
    IDWriteFactory5* const dwriteFactory = device_->TextFactory();
    if (context == nullptr || d2dFactory == nullptr || dwriteFactory == nullptr) {
        return false;
    }
    const int scalePercent = std::clamp(settings_.scalePercent, 60, 150);
    scale_ = (static_cast<float>(dpi) / 96.0F) * (static_cast<float>(scalePercent) / 100.0F);
    const float s = scale_;
    const int margin = std::max(5, static_cast<int>(std::lround(12.0F * s)));
    const int padding = std::max(8, static_cast<int>(std::lround(15.0F * s)));
    const int minimumBodyWidth = std::max(170, static_cast<int>(std::lround(248.0F * s)));
    const int rowHeight = std::max(16, static_cast<int>(std::lround(29.0F * s)));
    const int arrowWidth = std::max(8, static_cast<int>(std::lround(14.0F * s)));
    const int arrowHeight = std::max(4, static_cast<int>(std::lround(8.0F * s)));
    const int radius = std::max(7, static_cast<int>(std::lround(15.0F * s)));
    const int gap = std::max(3, static_cast<int>(std::lround(6.0F * s)));
    const int separatorGap = std::max(3, static_cast<int>(std::lround(6.0F * s)));
    int headerHeight = std::max(14, static_cast<int>(std::lround(26.0F * s)));
    const int headerGap = std::max(3, static_cast<int>(std::lround(7.0F * s)));
    const int holidayHeight = std::max(12, static_cast<int>(std::lround(21.0F * s)));
    const int holidayGap = std::max(1, static_cast<int>(std::lround(3.0F * s)));

    std::vector<DateRow> rows;
    if (settings_.showJalali) {
        rows.push_back({ToPersianDigits(FormatDate(content.jalali)), content.jalaliMonthName});
    }
    if (settings_.showGregorian) {
        rows.push_back({ToPersianDigits(FormatDate(content.gregorian)), content.gregorianMonthName});
    }
    if (settings_.showHijri && content.hasHijri) {
        rows.push_back({ToPersianDigits(FormatDate(content.hijri)), content.hijriMonthName});
    }
    if (rows.empty()) {
        rows.push_back({ToPersianDigits(FormatDate(content.jalali)), content.jalaliMonthName});
    }

    const auto dateFormat = device_->CreateTextFormat(
        std::max(10.0F, 16.0F * s), DWRITE_TEXT_ALIGNMENT_TRAILING,
        DWRITE_READING_DIRECTION_LEFT_TO_RIGHT, DWRITE_WORD_WRAPPING_NO_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto monthFormat = device_->CreateTextFormat(
        std::max(10.0F, 16.0F * s), DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_NO_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto weekdayFormat = device_->CreateTextFormat(
        std::max(11.0F, 18.0F * s), DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_NO_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto occasionFormat = device_->CreateTextFormat(
        std::max(8.0F, 12.0F * s), DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto holidayFormat = device_->CreateTextFormat(
        std::max(9.0F, 12.5F * s), DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_NO_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto dayNumberFormat = device_->CreateTextFormat(
        std::max(30.0F, 54.0F * s), DWRITE_TEXT_ALIGNMENT_CENTER,
        DWRITE_READING_DIRECTION_LEFT_TO_RIGHT, DWRITE_WORD_WRAPPING_NO_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (dateFormat == nullptr || monthFormat == nullptr || weekdayFormat == nullptr ||
        occasionFormat == nullptr || holidayFormat == nullptr || dayNumberFormat == nullptr) {
        return false;
    }
    // A proportional baseline of 0 puts the first baseline at the layout top,
    // which makes the first occasion glyphs overlap the separator above them.
    // A factor of 1.0 keeps the normal font baseline.
    occasionFormat->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_PROPORTIONAL, 1.05F, 1.0F);
    occasionFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

    // The header box is exactly as tall as the weekday line, so the empty band
    // above that line equals the padding that closes the card at the bottom.
    if (!content.weekday.empty()) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> weekdayLayout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                content.weekday.c_str(), static_cast<UINT32>(content.weekday.size()),
                weekdayFormat.Get(), 4096.0F, 4096.0F, weekdayLayout.ReleaseAndGetAddressOf()))) {
            DWRITE_TEXT_METRICS weekdayMetrics{};
            if (SUCCEEDED(weekdayLayout->GetMetrics(&weekdayMetrics)) &&
                weekdayMetrics.height > 0.0F) {
                headerHeight = static_cast<int>(std::ceil(weekdayMetrics.height));
            }
        }
    }

    // The card always keeps its full width, so a day without events (offline,
    // no answer from time.ir, nothing listed) does not turn it into a different
    // shape. Only a monitor too narrow for that width pulls it back.
    const int bulletSpace = std::max(7, static_cast<int>(std::lround(13.0F * s)));
    std::vector<Occasion> events;
    if (settings_.showOccasions) {
        events.reserve(content.occasions.size());
        for (const Occasion& occasion : content.occasions) {
            if (!occasion.text.empty()) {
                events.push_back(occasion);
            }
        }
    }
    const int maximumBodyWidth = std::min(
        std::max(minimumBodyWidth, static_cast<int>(std::lround(340.0F * s))),
        std::max(minimumBodyWidth, static_cast<int>(monitor.right - monitor.left) - (margin * 4)));
    const int bodyWidth = maximumBodyWidth;

    const int eventGap = std::max(1, static_cast<int>(std::lround(3.0F * s)));
    std::vector<EventLayout> eventLayouts;
    int eventsHeight = 0;
    for (size_t eventIndex = 0; eventIndex < events.size(); ++eventIndex) {
        const Occasion& occasion = events[eventIndex];
        EventLayout event;
        event.url = occasion.url;
        event.text = occasion.text;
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

    int contentHeight = headerHeight + headerGap + (static_cast<int>(rows.size()) * rowHeight);
    if (settings_.showHoliday && content.holiday) {
        contentHeight += holidayGap + holidayHeight;
    }
    if (!eventLayouts.empty()) {
        // The events sit below the separator, with the same padding above and
        // below them as the rest of the card.
        contentHeight += separatorGap + 1 + padding + eventsHeight;
    }
    int bodyHeight = (padding * 2) + contentHeight;
    bodyHeight = std::max(bodyHeight, (padding * 2) + rowHeight);

    bodyLeft_ = margin;
    bodyWidth_ = bodyWidth;
    bodyHeight_ = bodyHeight;
    arrowWidth_ = arrowWidth;
    arrowHeight_ = arrowHeight;
    radius_ = static_cast<float>(radius);

    const int width = bodyWidth + (margin * 2);
    const int aboveHeight = margin + bodyHeight + arrowHeight + margin;
    const int aboveTargetY = clock.top - gap - (margin + bodyHeight + arrowHeight);
    const int belowHeight = margin + arrowHeight + bodyHeight + margin;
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
    const int minimumX = monitor.left + 2;
    int maximumX = monitor.right - width - 2;
    maximumX = std::max(maximumX, minimumX);
    targetX_ = std::clamp(clockCenter - (width / 2), minimumX, maximumX);
    if (above_) {
        bodyTop_ = margin;
        targetY_ = std::max(static_cast<int>(monitor.top) + 2, aboveTargetY);
    } else {
        bodyTop_ = margin + arrowHeight;
        targetY_ = clock.bottom + gap - margin;
    }
    const int leftArrowLimit = bodyLeft_ + radius + (arrowWidth / 2);
    const int rightArrowLimit = bodyLeft_ + bodyWidth - radius - (arrowWidth / 2);
    arrowCenter_ = std::clamp(clockCenter - targetX_, leftArrowLimit, rightArrowLimit);
    slideDistance_ = std::max(4, static_cast<int>(std::lround(6.0F * s)));

    const int windowHeight = above_ ? aboveHeight : belowHeight;
    if (window_ != nullptr) {
        SetWindowPos(window_, HWND_TOPMOST, targetX_, targetY_, width, windowHeight,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    if (!surface_.EnsureSurface(width, windowHeight)) {
        return false;
    }

    context->BeginDraw();
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->Clear(D2D1::ColorF(0.0F, 0.0F, 0.0F, 0.0F));

    const D2D1_RECT_F bodyRect = D2D1::RectF(
        static_cast<float>(bodyLeft_), static_cast<float>(bodyTop_),
        static_cast<float>(bodyLeft_ + bodyWidth), static_cast<float>(bodyTop_ + bodyHeight));
    const D2D1_ROUNDED_RECT bodyShape = D2D1::RoundedRect(bodyRect, radius_, radius_);
    const ThemeColors theme = ResolveTheme(settings_);

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> const bodyBrush =
        CreateCardBrush(context, bodyRect, theme);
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
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> dayNumberBrush;
    if (FAILED(context->CreateSolidColorBrush(theme.border,
                                              borderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(theme.text,
                                              textBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(theme.occasion,
                                              occasionBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(theme.holiday,
                                              holidayBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(theme.separator,
                                              separatorBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(theme.link,
                                              linkBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(theme.dayNumber,
                                              dayNumberBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }
    context->DrawRoundedRectangle(bodyShape, borderBrush.Get(), 1.0F);

    // The arrow fill starts one pixel inside the body so it does not paint over
    // the border seam; its two slanted edges are stroked to continue the line.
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
    const D2D1_COLOR_F arrowColor = above_ ? theme.arrowBottom : theme.arrowTop;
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

    const float right = static_cast<float>(bodyLeft_ + bodyWidth - padding);
    const float left = static_cast<float>(bodyLeft_ + padding);

    // The day number lives in the free column on the left, so the weekday and
    // the three date rows start where that column ends. The column is measured
    // from the number itself, so a one digit day takes a narrower column than a
    // two digit one, and the number is centred in whatever space that leaves.
    wchar_t dayBuffer[8]{};
    swprintf_s(dayBuffer, L"%d", content.jalali.day);
    const std::wstring dayText = ToPersianDigits(dayBuffer);
    float dayTextWidth = 0.0F;
    float dayTextHeight = 0.0F;
    {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> probe;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                dayText.c_str(), static_cast<UINT32>(dayText.size()), dayNumberFormat.Get(),
                4096.0F, 4096.0F, probe.ReleaseAndGetAddressOf())) &&
            probe != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(probe->GetMetrics(&metrics))) {
                dayTextWidth =
                    std::ceil(std::max(metrics.widthIncludingTrailingWhitespace, metrics.width));
                dayTextHeight = std::ceil(metrics.height);
            }
        }
    }
    const float dayColumnGap = std::max(3.0F, 6.0F * s);
    const float dayColumnWidth = (dayTextWidth > 0.0F ? dayTextWidth : 24.0F * s) + dayColumnGap;
    const float contentLeft = left + dayColumnWidth;
    const float dateColumnWidth = 90.0F * s;
    const float columnGap = 8.0F * s;
    const float monthColumnWidth = std::max(1.0F, static_cast<float>(bodyWidth - (padding * 2)) -
                                                      dayColumnWidth - dateColumnWidth - columnGap);
    const float dateLeft = right - dateColumnWidth;
    const float monthRight = dateLeft - columnGap;
    const float monthLeft = monthRight - monthColumnWidth;
    const float blockTop = static_cast<float>(bodyTop_ + padding);
    float rowTop = blockTop;
    if (!content.weekday.empty()) {
        const D2D1_RECT_F weekdayRect =
            D2D1::RectF(contentLeft, rowTop, right, rowTop + static_cast<float>(headerHeight));
        context->DrawText(content.weekday.c_str(), static_cast<UINT32>(content.weekday.size()),
                          weekdayFormat.Get(), weekdayRect,
                          (settings_.showHoliday && content.holiday) ? holidayBrush.Get()
                                                                     : textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
    }
    rowTop += static_cast<float>(headerHeight);
    if (settings_.showHoliday && content.holiday) {
        rowTop += static_cast<float>(holidayGap);
        const D2D1_RECT_F holidayRect =
            D2D1::RectF(contentLeft, rowTop, right, rowTop + static_cast<float>(holidayHeight));
        const wchar_t* const kHolidayNote = L"امروز تعطیل است";
        context->DrawText(kHolidayNote, static_cast<UINT32>(std::size(L"امروز تعطیل است") - 1),
                          holidayFormat.Get(), holidayRect, holidayBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(holidayHeight);
    }
    rowTop += static_cast<float>(headerGap);
    for (const DateRow& row : rows) {
        const D2D1_RECT_F dateRect =
            D2D1::RectF(dateLeft, rowTop, right, rowTop + static_cast<float>(rowHeight));
        const D2D1_RECT_F monthRect =
            D2D1::RectF(monthLeft, rowTop, monthRight, rowTop + static_cast<float>(rowHeight));
        context->DrawText(row.date.c_str(), static_cast<UINT32>(row.date.size()), dateFormat.Get(),
                          dateRect, textBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE,
                          DWRITE_MEASURING_MODE_NATURAL);
        context->DrawText(row.month.c_str(), static_cast<UINT32>(row.month.size()),
                          monthFormat.Get(), monthRect, textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(rowHeight);
    }

    // The day number lives in the free band on the left. That band runs from
    // the card's padding to the leftmost glyph of the header and date rows, so
    // the number is centred in the whitespace that is actually there instead of
    // hugging the card's edge.
    float textLeftEdge = right;
    const auto measureWidth = [&](const std::wstring& text, IDWriteTextFormat* format) -> float {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> probe;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                text.c_str(), static_cast<UINT32>(text.size()), format, 4096.0F, 4096.0F,
                probe.ReleaseAndGetAddressOf())) &&
            probe != nullptr) {
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(probe->GetMetrics(&metrics))) {
                return std::ceil(std::max(metrics.widthIncludingTrailingWhitespace, metrics.width));
            }
        }
        return 0.0F;
    };
    if (!content.weekday.empty()) {
        const float weekdayWidth = measureWidth(content.weekday, weekdayFormat.Get());
        if (weekdayWidth > 0.0F) {
            textLeftEdge = std::min(textLeftEdge, right - weekdayWidth);
        }
    }
    for (const DateRow& row : rows) {
        const float dateWidth = measureWidth(row.date, dateFormat.Get());
        if (dateWidth > 0.0F) {
            textLeftEdge = std::min(textLeftEdge, right - dateWidth);
        }
        const float monthWidth = measureWidth(row.month, monthFormat.Get());
        if (monthWidth > 0.0F) {
            textLeftEdge = std::min(textLeftEdge, monthRight - monthWidth);
        }
    }
    textLeftEdge = std::max(textLeftEdge, contentLeft);
    const float dayBandWidth = std::max(dayTextWidth, textLeftEdge - dayColumnGap - left);

    // The day number is the quiet counterweight to the date column: large, low
    // contrast, and centred both ways in the free band on the left, whatever
    // the number of digits.
    Microsoft::WRL::ComPtr<IDWriteTextLayout> dayLayout;
    if (SUCCEEDED(dwriteFactory->CreateTextLayout(
            dayText.c_str(), static_cast<UINT32>(dayText.size()), dayNumberFormat.Get(),
            dayBandWidth, std::max(dayTextHeight, 1.0F), dayLayout.ReleaseAndGetAddressOf())) &&
        dayLayout != nullptr) {
        const float dayTop = blockTop + std::max(0.0F, (rowTop - blockTop - dayTextHeight) * 0.5F);
        context->DrawTextLayout(D2D1::Point2F(left, dayTop), dayLayout.Get(),
                                (settings_.showHoliday && content.holiday) ? holidayBrush.Get()
                                                                           : dayNumberBrush.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_NONE);
    }

    links_.clear();
    if (!eventLayouts.empty()) {
        rowTop += static_cast<float>(separatorGap);
        const float separatorTop = rowTop;
        context->DrawLine(D2D1::Point2F(left, separatorTop), D2D1::Point2F(right, separatorTop),
                          separatorBrush.Get(), 1.0F);
        rowTop += 1.0F + static_cast<float>(padding);
        int linkIndex = 0;
        for (const EventLayout& event : eventLayouts) {
            const bool hovered = linkIndex == hoveredLink_;
            ID2D1Brush* const eventBrush =
                (event.holiday || hovered) ? holidayBrush.Get() : occasionBrush.Get();
            context->DrawTextLayout(D2D1::Point2F(left, rowTop), event.layout.Get(), eventBrush,
                                    D2D1_DRAW_TEXT_OPTIONS_NONE);
            const float bulletRadius = std::max(1.5F, 1.9F * s);
            const float bulletX = right - bulletRadius - (2.0F * s);
            context->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(bulletX, rowTop + event.firstLineCenter), bulletRadius,
                              bulletRadius),
                eventBrush);
            // Every occasion is clickable: one with its own page opens that page,
            // and one without a page is searched on Google instead.
            LinkHit hit;
            hit.rect.left = static_cast<LONG>(left);
            hit.rect.right = static_cast<LONG>(right);
            hit.rect.top = static_cast<LONG>(rowTop);
            hit.rect.bottom = static_cast<LONG>(rowTop + static_cast<float>(event.height));
            hit.url = event.url;
            hit.text = event.text;
            links_.push_back(std::move(hit));
            ++linkIndex;
            rowTop += static_cast<float>(event.height) + static_cast<float>(eventGap);
        }
    }

    if (hoveredLink_ >= static_cast<int>(links_.size())) {
        hoveredLink_ = -1;
    }

    const HRESULT drawResult = context->EndDraw();
    if (FAILED(drawResult)) {
        return false;
    }
    return surface_.Present();
}

void TooltipWindow::Refresh() {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return;
    }
    if (!Render(lastContent_, lastClock_, lastMonitor_, lastDpi_)) {
        return;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    motion_.ApplyFrame(motion_.alpha(), 0);
}

int TooltipWindow::HitTestLink(POINT screenPoint) const {
    if (window_ == nullptr || links_.empty()) {
        return -1;
    }
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == 0) {
        return -1;
    }
    for (size_t index = 0; index < links_.size(); ++index) {
        if (PtInRect(&links_[index].rect, point) != 0) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void TooltipWindow::HandleMouseMove(POINT screenPoint) {
    const int hit = HitTestLink(screenPoint);
    if (hit != hoveredLink_) {
        hoveredLink_ = hit;
        Refresh();
    }

    SetCursor(LoadCursorW(nullptr, hit >= 0 ? IDC_HAND : IDC_ARROW));
}

void TooltipWindow::HandleClick(POINT screenPoint) {
    const int hit = HitTestLink(screenPoint);
    if (hit < 0 || static_cast<size_t>(hit) >= links_.size()) {
        return;
    }
    const LinkHit& link = links_[static_cast<size_t>(hit)];
    const std::wstring url = link.url.empty() ? GoogleSearchUrl(link.text) : link.url;
    if (!url.empty()) {
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

bool TooltipWindow::ContainsPoint(POINT point, int tolerance) const {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return false;
    }
    RECT rect{};
    if (GetWindowRect(window_, &rect) == 0) {
        return false;
    }
    // A small tolerance keeps the card open while the pointer just grazes its
    // edge, so a slip of the mouse no longer makes the whole popover vanish.
    if (tolerance > 0) {
        InflateRect(&rect, tolerance, tolerance);
    }
    return PtInRect(&rect, point) != FALSE;
}

LRESULT CALLBACK TooltipWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                           LPARAM lParam) {
    return WindowProcDispatch<TooltipWindow>(window, message, wParam, lParam,
                                             &TooltipWindow::HandleMessage);
}

LRESULT TooltipWindow::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_NCHITTEST: {
            const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            RECT rect{};
            if (GetWindowRect(window_, &rect) == 0) {
                return HTTRANSPARENT;
            }
            const RECT body{
                rect.left + bodyLeft_,
                rect.top + bodyTop_,
                rect.left + bodyLeft_ + bodyWidth_,
                rect.top + bodyTop_ + bodyHeight_,
            };
            return (PtInRect(&body, point) != 0) ? HTCLIENT : HTTRANSPARENT;
        }
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = window;
            TrackMouseEvent(&track);
            POINT point{};
            GetCursorPos(&point);
            HandleMouseMove(point);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT point{};
            GetCursorPos(&point);
            HandleClick(point);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            return 0;
        case WM_MOUSELEAVE:
            if (hoveredLink_ >= 0) {
                hoveredLink_ = -1;
                Refresh();
            }
            return 0;
        case WM_SETCURSOR:
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        case WM_TIMER:
            if (wParam == kAnimationTimerId) {
                Animate();
                return 0;
            }
            break;
        case WM_DESTROY:
            KillTimer(window, kAnimationTimerId);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool TooltipWindow::Show(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                         UINT dpi) {
    if (window_ == nullptr || content.jalali.year == 0) {
        return false;
    }
    lastContent_ = content;
    lastClock_ = clock;
    lastMonitor_ = monitor;
    lastDpi_ = dpi;
    hoveredLink_ = -1;
    if (!Render(content, clock, monitor, dpi)) {
        return false;
    }

    motion_.BeginShow(slideDistance_, above_ ? 1 : -1);
    StartAnimationTimer();

    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    if (IsWindowVisible(window_) == 0) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
    return true;
}

bool TooltipWindow::Update(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                           UINT dpi) {
    if (window_ == nullptr || content.jalali.year == 0 || !motion_.IsVisible()) {
        return false;
    }
    lastContent_ = content;
    lastClock_ = clock;
    lastMonitor_ = monitor;
    lastDpi_ = dpi;
    if (!Render(content, clock, monitor, dpi)) {
        return false;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    motion_.ApplyFrame(motion_.alpha(), 0);
    if (IsWindowVisible(window_) == 0) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
    return true;
}

void TooltipWindow::Hide() {
    if (!motion_.IsVisible() || motion_.phase() == CardMotion::Phase::Hiding) {
        return;
    }
    hoveredLink_ = -1;
    motion_.BeginHide(motion_.alpha(), slideDistance_, above_ ? 1 : -1);
    StartAnimationTimer();
}

void TooltipWindow::HideNow() {
    StopAnimationTimer();
    hoveredLink_ = -1;
    motion_.HideNow();
    if (window_ != nullptr) {
        ShowWindow(window_, SW_HIDE);
    }
}

void TooltipWindow::EnsureTopMost() {
    if (window_ == nullptr || !motion_.IsVisible() || (IsWindowVisible(window_) == 0)) {
        return;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void TooltipWindow::Animate() {
    if (!motion_.IsAnimating()) {
        StopAnimationTimer();
        return;
    }
    if (motion_.Tick()) {
        if (motion_.phase() == CardMotion::Phase::Hidden) {
            ShowWindow(window_, SW_HIDE);
        }
        StopAnimationTimer();
    }
}

void TooltipWindow::StartAnimationTimer() {
    if (window_ == nullptr) {
        return;
    }
    KillTimer(window_, kAnimationTimerId);
    SetTimer(window_, kAnimationTimerId, 15, nullptr);
}

void TooltipWindow::StopAnimationTimer() {
    if (window_ != nullptr) {
        KillTimer(window_, kAnimationTimerId);
    }
}

}  // namespace segah