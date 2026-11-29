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
#include "local_occasions.hpp"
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

constexpr wchar_t kAboutRowText[] = L"درباره سه‌گاه";
constexpr wchar_t kCalendarBtnText[] = L"تقویم ماه";
constexpr wchar_t kBackBtnText[] = L"بازگشت";
constexpr wchar_t kTodayBtnText[] = L"امروز";
constexpr wchar_t kNoOccasionText[] = L"مناسبتی برای این روز ثبت نشده است.";

// Shown when today's page was never downloaded or parsed, so the dates and the
// events come from the local conversion rather than from time.ir.
// clang-format off: Persian literals make clang-format's byte-based
// column count non-idempotent, so this block keeps its manual wrapping.
constexpr wchar_t kOfflineNote[] =
    L"داده‌های time.ir دریافت نشده است؛ تاریخ‌ها تقریبی و با دقت کمتر محاسبه "
    L"شده‌اند.";
// clang-format on

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

// Computes the observed-vs-tabular Hijri day offset from today's live time.ir
// date (typically -1, 0, or +1) so nearby days stay aligned with time.ir.
int ComputeHijriOffset(const PopoverContent& content) {
    if (!content.fromApi || !content.hasHijri || content.hijri.year <= 0 ||
        content.gregorian.year <= 0) {
        return 0;
    }
    const Date tabular =
        GregorianToHijri(content.gregorian.year, content.gregorian.month, content.gregorian.day);
    if (tabular.year <= 0) {
        return 0;
    }
    if (tabular.year == content.hijri.year && tabular.month == content.hijri.month) {
        const int diff = content.hijri.day - tabular.day;
        if (diff >= -2 && diff <= 2) {
            return diff;
        }
    }
    return 0;
}

Date AdjustedHijriForGregorian(const Date& gregorian, int dayOffset) {
    if (dayOffset == 0) {
        return GregorianToHijri(gregorian.year, gregorian.month, gregorian.day);
    }
    // Shift via Jalali day arithmetic to stay safe across Gregorian month boundaries.
    const Date baseJ = GregorianToJalali(gregorian.year, gregorian.month, gregorian.day);
    if (baseJ.year <= 0) {
        return GregorianToHijri(gregorian.year, gregorian.month, gregorian.day);
    }
    int y = baseJ.year;
    int m = baseJ.month;
    int d = baseJ.day + dayOffset;
    while (d < 1) {
        --m;
        if (m < 1) {
            m = 12;
            --y;
        }
        d += JalaliDaysInMonth(y, m);
    }
    while (d > JalaliDaysInMonth(y, m)) {
        d -= JalaliDaysInMonth(y, m);
        ++m;
        if (m > 12) {
            m = 1;
            ++y;
        }
    }
    const Date shiftedGreg = JalaliToGregorian(y, m, d);
    return GregorianToHijri(shiftedGreg.year, shiftedGreg.month, shiftedGreg.day);
}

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

void DrawChevron(ID2D1DeviceContext* context, float centerX, float centerY, float halfSize,
                 bool pointRight, ID2D1Brush* brush, float strokeWidth) {
    const float dir = pointRight ? 1.0F : -1.0F;
    const D2D1_POINT_2F top = D2D1::Point2F(centerX - (dir * halfSize * 0.45F), centerY - halfSize);
    const D2D1_POINT_2F tip = D2D1::Point2F(centerX + (dir * halfSize * 0.55F), centerY);
    const D2D1_POINT_2F bottom =
        D2D1::Point2F(centerX - (dir * halfSize * 0.45F), centerY + halfSize);
    context->DrawLine(top, tip, brush, strokeWidth);
    context->DrawLine(tip, bottom, brush, strokeWidth);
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
    dayCells_.clear();
    calendarMode_ = false;
    ClearHoverStates();
}

void TooltipWindow::ClearHoverStates() {
    hoveredLink_ = -1;
    hoveredAbout_ = false;
    hoveredToggleMode_ = false;
    hoveredTodayBtn_ = false;
    hoveredPrevMonth_ = false;
    hoveredNextMonth_ = false;
    hoveredNavTitle_ = false;
    hoveredDay_ = -1;
}

void TooltipWindow::StepMonth(int delta) {
    if (viewYear_ <= 0 || viewMonth_ < 1 || viewMonth_ > 12) {
        viewYear_ = lastContent_.jalali.year;
        viewMonth_ = lastContent_.jalali.month;
    }
    int month = viewMonth_ + delta;
    int year = viewYear_;
    while (month < 1) {
        month += 12;
        --year;
    }
    while (month > 12) {
        month -= 12;
        ++year;
    }
    year = std::clamp(year, 1300, 1500);
    viewYear_ = year;
    viewMonth_ = month;

    if (viewYear_ == lastContent_.jalali.year && viewMonth_ == lastContent_.jalali.month) {
        selectedJalali_ = lastContent_.jalali;
    } else {
        selectedJalali_ = Date{viewYear_, viewMonth_, 1};
    }
    hoveredDay_ = -1;
    hoveredLink_ = -1;
    Refresh();
}

bool TooltipWindow::Render(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                           UINT dpi) {
    ID2D1DeviceContext* const context = surface_.Context();
    ID2D1Factory1* const d2dFactory = device_->D2DFactory();
    IDWriteFactory5* const dwriteFactory = device_->TextFactory();
    if (context == nullptr || d2dFactory == nullptr || dwriteFactory == nullptr) {
        return false;
    }

    if (viewYear_ <= 0 || viewMonth_ < 1 || viewMonth_ > 12) {
        viewYear_ = content.jalali.year;
        viewMonth_ = content.jalali.month;
    }
    if (selectedJalali_.year <= 0) {
        selectedJalali_ = content.jalali;
    }

    YearCalendarData yearData;
    if (yearDataProvider_) {
        const int targetYear = calendarMode_ ? viewYear_ : content.jalali.year;
        yearData = yearDataProvider_(targetYear);
    }
    const int hijriOffset = ComputeHijriOffset(content);

    // Helper: appends occasions while avoiding exact duplicates.
    const auto appendUniqueOccasions = [](std::vector<Occasion>& dest,
                                          const std::vector<Occasion>& src) {
        for (const Occasion& occ : src) {
            if (occ.text.empty()) {
                continue;
            }
            bool exists = false;
            for (const Occasion& existing : dest) {
                if (existing.text == occ.text) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                dest.push_back(occ);
            }
        }
    };

    // Helper: resolve holiday flag & occasions for any day, merging both
    // time.ir/event-year (official occasions) and time.ir/today (daily/historical)
    // for today without duplicates.
    const auto resolveDayInfo = [&](const Date& jalali, const Date& greg, const Date& hijri,
                                    bool& isHoliday) -> std::vector<Occasion> {
        isHoliday = (JalaliWeekdayIndex(greg) == 6);
        std::vector<Occasion> merged;
        bool hasSiteSource = false;

        if (yearData.valid && yearData.year == jalali.year) {
            hasSiteSource = true;
            const DaySiteData* siteDay = yearData.FindDay(jalali.month, jalali.day);
            if (siteDay != nullptr) {
                if (siteDay->holiday) {
                    isHoliday = true;
                }
                appendUniqueOccasions(merged, siteDay->occasions);
            }
        }

        if (SameDate(jalali, content.jalali) && content.fromApi) {
            hasSiteSource = true;
            if (content.holiday) {
                isHoliday = true;
            }
            appendUniqueOccasions(merged, content.occasions);
        }

        if (!hasSiteSource) {
            return LookupLocalOccasions(jalali, greg, hijri, isHoliday);
        }

        std::stable_partition(merged.begin(), merged.end(),
                              [](const Occasion& occ) { return occ.holiday; });
        return merged;
    };

    scale_ = static_cast<float>(dpi) / 96.0F;
    const float s = scale_;
    const int margin = std::max(8, static_cast<int>(std::lround(12.0F * s)));
    const int padding = std::max(11, static_cast<int>(std::lround(15.0F * s)));
    const int minimumBodyWidth = std::max(220, static_cast<int>(std::lround(248.0F * s)));
    const int rowHeight = std::max(21, static_cast<int>(std::lround(29.0F * s)));
    const int arrowWidth = std::max(10, static_cast<int>(std::lround(14.0F * s)));
    const int arrowHeight = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int radius = std::max(9, static_cast<int>(std::lround(15.0F * s)));
    const int gap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    const int separatorGap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    int headerHeight = std::max(19, static_cast<int>(std::lround(26.0F * s)));
    const int headerGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    const int holidayHeight = std::max(16, static_cast<int>(std::lround(21.0F * s)));
    const int holidayGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));

    const auto dateFormat = device_->CreateTextFormat(
        16.0F * s, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto monthFormat = device_->CreateTextFormat(
        16.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto weekdayFormat = device_->CreateTextFormat(
        18.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto occasionFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto holidayFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto aboutFormat = device_->CreateTextFormat(
        12.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto dayNumberFormat = device_->CreateTextFormat(
        42.0F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto noteFormat = device_->CreateTextFormat(
        11.5F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    const auto pillFormat = device_->CreateTextFormat(
        11.5F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto calTitleFormat = device_->CreateTextFormat(
        15.0F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto calHeaderFormat = device_->CreateTextFormat(
        11.5F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto calDayFormat = device_->CreateTextFormat(
        13.0F * s, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto summaryTitleFormat = device_->CreateTextFormat(
        13.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto summaryRowFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const auto summaryDateFormat = device_->CreateTextFormat(
        12.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT,
        DWRITE_WORD_WRAPPING_NO_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    if (dateFormat == nullptr || monthFormat == nullptr || weekdayFormat == nullptr ||
        occasionFormat == nullptr || holidayFormat == nullptr || aboutFormat == nullptr ||
        dayNumberFormat == nullptr || noteFormat == nullptr || pillFormat == nullptr ||
        calTitleFormat == nullptr || calHeaderFormat == nullptr || calDayFormat == nullptr ||
        summaryTitleFormat == nullptr || summaryRowFormat == nullptr ||
        summaryDateFormat == nullptr) {
        return false;
    }

    occasionFormat->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_PROPORTIONAL, 1.05F, 1.0F);
    occasionFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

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

    const int maximumBodyWidth = std::min(
        std::max(minimumBodyWidth, static_cast<int>(std::lround(340.0F * s))),
        std::max(minimumBodyWidth, static_cast<int>(monitor.right - monitor.left) - (margin * 4)));
    const int bodyWidth = maximumBodyWidth;
    const int bulletSpace = std::max(9, static_cast<int>(std::lround(13.0F * s)));
    const int eventGap = std::max(2, static_cast<int>(std::lround(3.0F * s)));

    // Resolve clicked/selected day's occasions (bottom list) and hovered/preview day's 3 calendars.
    std::vector<Occasion> events;
    Date previewJalali = selectedJalali_;
    Date previewGreg{};
    Date previewHijri{};
    bool previewHoliday = false;
    if (calendarMode_) {
        const Date selGreg =
            JalaliToGregorian(selectedJalali_.year, selectedJalali_.month, selectedJalali_.day);
        Date selHijri = AdjustedHijriForGregorian(selGreg, hijriOffset);
        if (SameDate(selectedJalali_, content.jalali) && content.fromApi && content.hasHijri &&
            content.hijri.year > 0) {
            selHijri = content.hijri;
        }
        bool selHoliday = false;
        const auto rawEvents = resolveDayInfo(selectedJalali_, selGreg, selHijri, selHoliday);
        for (const Occasion& occ : rawEvents) {
            if (!occ.text.empty()) {
                events.push_back(occ);
            }
        }

        // Mouseover previews Shamsi, Miladi, Qamari for the hovered day live!
        previewJalali =
            (hoveredDay_ > 0) ? Date{viewYear_, viewMonth_, hoveredDay_} : selectedJalali_;
        previewGreg =
            JalaliToGregorian(previewJalali.year, previewJalali.month, previewJalali.day);
        previewHijri = AdjustedHijriForGregorian(previewGreg, hijriOffset);
        if (SameDate(previewJalali, content.jalali) && content.fromApi && content.hasHijri &&
            content.hijri.year > 0) {
            previewHijri = content.hijri;
        }
        resolveDayInfo(previewJalali, previewGreg, previewHijri, previewHoliday);
    } else {
        bool todayHol = content.holiday;
        events = resolveDayInfo(content.jalali, content.gregorian, content.hijri, todayHol);
    }

    // Build event layouts (shared by both modes).
    std::vector<EventLayout> eventLayouts;
    int eventsHeight = 0;
    for (const Occasion& occasion : events) {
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

    const int aboutHeight = std::max(20, static_cast<int>(std::lround(26.0F * s)));
    const int aboutGap = std::max(8, static_cast<int>(std::lround(14.0F * s)));
    const int aboutTopGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    const int aboutBottomGap = std::max(6, static_cast<int>(std::lround(12.0F * s)));

    std::vector<DateRow> rows;
    const int noteGap = std::max(4, static_cast<int>(std::lround(7.0F * s)));
    int noteHeight = 0;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> noteLayout;

    // Calendar mode metrics.
    const int topBarHeight = std::max(22, static_cast<int>(std::lround(24.0F * s)));
    const int topBarGap = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int navHeight = std::max(24, static_cast<int>(std::lround(28.0F * s)));
    const int navGap = std::max(4, static_cast<int>(std::lround(6.0F * s)));
    const int calHeaderHeight = std::max(18, static_cast<int>(std::lround(22.0F * s)));
    const int calCellHeight = std::max(26, static_cast<int>(std::lround(30.0F * s)));
    const int previewBoxPad = std::max(6, static_cast<int>(std::lround(8.0F * s)));
    const int previewTitleH = std::max(18, static_cast<int>(std::lround(21.0F * s)));
    const int previewRowH = std::max(16, static_cast<int>(std::lround(19.0F * s)));
    const int previewBoxHeight = (previewBoxPad * 2) + previewTitleH + (3 * previewRowH);
    const int noEventHeight = std::max(18, static_cast<int>(std::lround(22.0F * s)));

    int daysInViewMonth = 30;
    int startCol = 0;
    int gridRows = 5;

    const int pickerTileHeight = std::max(34, static_cast<int>(std::lround(40.0F * s)));
    const int pickerTileGap = std::max(5, static_cast<int>(std::lround(7.0F * s)));

    int contentHeight = 0;
    if (calendarMode_) {
        if (calendarView_ == CalendarView::Days) {
            daysInViewMonth = JalaliDaysInMonth(viewYear_, viewMonth_);
            const Date firstGreg = JalaliToGregorian(viewYear_, viewMonth_, 1);
            startCol = std::max(0, JalaliWeekdayIndex(firstGreg));
            gridRows = (startCol + daysInViewMonth + 6) / 7;

            contentHeight = topBarHeight + topBarGap + navHeight + navGap + calHeaderHeight +
                            (gridRows * calCellHeight) + static_cast<int>(std::lround(8.0F * s)) +
                            previewBoxHeight + separatorGap + 1 +
                            static_cast<int>(std::lround(10.0F * s)) +
                            (eventLayouts.empty() ? noEventHeight : eventsHeight);
        } else {
            // 4 rows x 3 cols grid for Months or Years selection.
            contentHeight = topBarHeight + topBarGap + navHeight + navGap +
                            static_cast<int>(std::lround(4.0F * s)) +
                            (4 * pickerTileHeight) + (3 * pickerTileGap);
        }
    } else {
        rows.push_back({ToPersianDigits(FormatDate(content.jalali)), content.jalaliMonthName});
        rows.push_back(
            {ToPersianDigits(FormatDate(content.gregorian)), content.gregorianMonthName});
        if (content.hasHijri) {
            rows.push_back({ToPersianDigits(FormatDate(content.hijri)), content.hijriMonthName});
        }

        if (!content.weekday.empty()) {
            Microsoft::WRL::ComPtr<IDWriteTextLayout> weekdayLayout;
            if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                    content.weekday.c_str(), static_cast<UINT32>(content.weekday.size()),
                    weekdayFormat.Get(), 4096.0F, 4096.0F,
                    weekdayLayout.ReleaseAndGetAddressOf()))) {
                DWRITE_TEXT_METRICS weekdayMetrics{};
                if (SUCCEEDED(weekdayLayout->GetMetrics(&weekdayMetrics)) &&
                    weekdayMetrics.height > 0.0F) {
                    headerHeight = static_cast<int>(std::ceil(weekdayMetrics.height));
                }
            }
        }

        if (!content.fromApi) {
            const float noteWidth = static_cast<float>(bodyWidth - (padding * 2));
            if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                    kOfflineNote, static_cast<UINT32>(std::size(kOfflineNote) - 1),
                    noteFormat.Get(), noteWidth, 4096.0F, noteLayout.ReleaseAndGetAddressOf())) &&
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

        contentHeight = headerHeight + headerGap + (static_cast<int>(rows.size()) * rowHeight);
        if (content.holiday) {
            contentHeight += holidayGap + holidayHeight;
        }
        if (noteLayout != nullptr) {
            contentHeight += noteGap + noteHeight;
        }
        if (!eventLayouts.empty()) {
            contentHeight += separatorGap + 1 + padding + eventsHeight;
        }
    }

    contentHeight += aboutGap + 1 + aboutTopGap + aboutHeight + aboutBottomGap;
    int bodyHeight = padding + contentHeight;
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

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> const bodyBrush =
        CreateCardBrush(context, bodyRect);
    if (bodyBrush == nullptr) {
        context->EndDraw();
        return false;
    }
    context->FillRoundedRectangle(bodyShape, bodyBrush.Get());

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> occasionBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> holidayBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> holidayBgBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> holidayBorderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> holidayHoverBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> separatorBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> linkBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> dayNumberBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> whiteBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> pillFillBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> pillHoverBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> mutedBrush;
    if (FAILED(context->CreateSolidColorBrush(Color(221, 211, 196),
                                              borderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(37, 33, 28),
                                              textBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(63, 57, 49),
                                              occasionBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(190, 43, 43),
                                              holidayBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(
            D2D1::ColorF(190.0F / 255.0F, 43.0F / 255.0F, 43.0F / 255.0F, 0.13F),
            holidayBgBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(
            D2D1::ColorF(190.0F / 255.0F, 43.0F / 255.0F, 43.0F / 255.0F, 0.42F),
            holidayBorderBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(
            D2D1::ColorF(190.0F / 255.0F, 43.0F / 255.0F, 43.0F / 255.0F, 0.24F),
            holidayHoverBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(231, 223, 211),
                                              separatorBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(150, 94, 42),
                                              linkBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(168, 128, 80),
                                              dayNumberBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(255, 253, 249),
                                              whiteBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(
            D2D1::ColorF(168.0F / 255.0F, 128.0F / 255.0F, 80.0F / 255.0F, 0.08F),
            pillFillBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(
            D2D1::ColorF(168.0F / 255.0F, 128.0F / 255.0F, 80.0F / 255.0F, 0.20F),
            pillHoverBrush.ReleaseAndGetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(Color(124, 113, 98),
                                              mutedBrush.ReleaseAndGetAddressOf()))) {
        context->EndDraw();
        return false;
    }
    context->DrawRoundedRectangle(bodyShape, borderBrush.Get(), 1.0F);

    // Arrow pointing toward the taskbar clock.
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
    const D2D1_COLOR_F arrowColor = above_ ? Color(246, 240, 229) : Color(255, 253, 248);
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
    const float blockTop = static_cast<float>(bodyTop_ + padding);
    float rowTop = blockTop;

    toggleModeRect_ = {};
    todayBtnRect_ = {};
    prevMonthRect_ = {};
    nextMonthRect_ = {};
    navTitleRect_ = {};
    dayCells_.clear();
    links_.clear();

    const auto drawPillButton = [&](const D2D1_RECT_F& rect, const wchar_t* label, bool hovered,
                                    RECT& outHit) {
        const float pillRadius = (rect.bottom - rect.top) * 0.45F;
        const D2D1_ROUNDED_RECT pill = D2D1::RoundedRect(rect, pillRadius, pillRadius);
        context->FillRoundedRectangle(pill, hovered ? pillHoverBrush.Get() : pillFillBrush.Get());
        context->DrawRoundedRectangle(pill, hovered ? linkBrush.Get() : borderBrush.Get(), 1.0F);
        context->DrawText(label, static_cast<UINT32>(wcslen(label)), pillFormat.Get(), rect,
                          hovered ? holidayBrush.Get() : linkBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        outHit.left = static_cast<LONG>(std::floor(rect.left));
        outHit.top = static_cast<LONG>(std::floor(rect.top));
        outHit.right = static_cast<LONG>(std::ceil(rect.right));
        outHit.bottom = static_cast<LONG>(std::ceil(rect.bottom));
    };

    if (calendarMode_) {
        // Top row: Return button on the right, Today button on the left.
        const float backWidth =
            std::max(58.0F * s, measureWidth(kBackBtnText, pillFormat.Get()) + (18.0F * s));
        const float todayWidth =
            std::max(54.0F * s, measureWidth(kTodayBtnText, pillFormat.Get()) + (18.0F * s));
        const D2D1_RECT_F backRect =
            D2D1::RectF(right - backWidth, rowTop, right, rowTop + static_cast<float>(topBarHeight));
        const D2D1_RECT_F todayRect =
            D2D1::RectF(left, rowTop, left + todayWidth, rowTop + static_cast<float>(topBarHeight));
        drawPillButton(backRect, kBackBtnText, hoveredToggleMode_, toggleModeRect_);
        drawPillButton(todayRect, kTodayBtnText, hoveredTodayBtn_, todayBtnRect_);
        rowTop += static_cast<float>(topBarHeight + topBarGap);

        // Month navigation row: right chevron = prev month, left chevron = next month.
        const float navBtnSize = static_cast<float>(navHeight);
        const D2D1_RECT_F prevRect = D2D1::RectF(right - navBtnSize, rowTop, right, rowTop + navBtnSize);
        const D2D1_RECT_F nextRect = D2D1::RectF(left, rowTop, left + navBtnSize, rowTop + navBtnSize);
        const float navRadius = 7.0F * s;

        context->FillRoundedRectangle(D2D1::RoundedRect(prevRect, navRadius, navRadius),
                                      hoveredPrevMonth_ ? pillHoverBrush.Get() : pillFillBrush.Get());
        context->DrawRoundedRectangle(D2D1::RoundedRect(prevRect, navRadius, navRadius),
                                      hoveredPrevMonth_ ? linkBrush.Get() : borderBrush.Get(), 1.0F);
        DrawChevron(context, (prevRect.left + prevRect.right) * 0.5F,
                    (prevRect.top + prevRect.bottom) * 0.5F, 4.5F * s, true,
                    hoveredPrevMonth_ ? holidayBrush.Get() : linkBrush.Get(),
                    std::max(1.4F, 1.7F * s));
        prevMonthRect_ = {static_cast<LONG>(prevRect.left), static_cast<LONG>(prevRect.top),
                          static_cast<LONG>(prevRect.right), static_cast<LONG>(prevRect.bottom)};

        context->FillRoundedRectangle(D2D1::RoundedRect(nextRect, navRadius, navRadius),
                                      hoveredNextMonth_ ? pillHoverBrush.Get() : pillFillBrush.Get());
        context->DrawRoundedRectangle(D2D1::RoundedRect(nextRect, navRadius, navRadius),
                                      hoveredNextMonth_ ? linkBrush.Get() : borderBrush.Get(), 1.0F);
        DrawChevron(context, (nextRect.left + nextRect.right) * 0.5F,
                    (nextRect.top + nextRect.bottom) * 0.5F, 4.5F * s, false,
                    hoveredNextMonth_ ? holidayBrush.Get() : linkBrush.Get(),
                    std::max(1.4F, 1.7F * s));
        nextMonthRect_ = {static_cast<LONG>(nextRect.left), static_cast<LONG>(nextRect.top),
                          static_cast<LONG>(nextRect.right), static_cast<LONG>(nextRect.bottom)};

        wchar_t yearBuf[16]{};
        std::wstring navTitle;
        if (calendarView_ == CalendarView::Days) {
            swprintf_s(yearBuf, L"%d", viewYear_);
            navTitle = JalaliMonthName(viewMonth_) + L" " + ToPersianDigits(yearBuf);
        } else if (calendarView_ == CalendarView::Months) {
            swprintf_s(yearBuf, L"%d", viewYear_);
            navTitle = ToPersianDigits(yearBuf);
        } else {
            wchar_t endYearBuf[16]{};
            swprintf_s(yearBuf, L"%d", yearPageStart_);
            swprintf_s(endYearBuf, L"%d", yearPageStart_ + 11);
            navTitle = ToPersianDigits(yearBuf) + L" - " + ToPersianDigits(endYearBuf);
        }
        const D2D1_RECT_F titleRect =
            D2D1::RectF(nextRect.right + (8.0F * s), rowTop, prevRect.left - (8.0F * s),
                        rowTop + navBtnSize);
        const bool titleClickable = (calendarView_ != CalendarView::Years);
        if (titleClickable) {
            if (hoveredNavTitle_) {
                const D2D1_ROUNDED_RECT titlePill = D2D1::RoundedRect(titleRect, navRadius, navRadius);
                context->FillRoundedRectangle(titlePill, pillHoverBrush.Get());
                context->DrawRoundedRectangle(titlePill, linkBrush.Get(), 1.0F);
            }
            navTitleRect_ = {static_cast<LONG>(std::floor(titleRect.left)),
                             static_cast<LONG>(std::floor(titleRect.top)),
                             static_cast<LONG>(std::ceil(titleRect.right)),
                             static_cast<LONG>(std::ceil(titleRect.bottom))};
        }
        context->DrawText(navTitle.c_str(), static_cast<UINT32>(navTitle.size()),
                          calTitleFormat.Get(), titleRect,
                          (titleClickable && hoveredNavTitle_) ? holidayBrush.Get() : textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        rowTop += static_cast<float>(navHeight + navGap);

        if (calendarView_ == CalendarView::Years || calendarView_ == CalendarView::Months) {
            rowTop += 4.0F * s;
            const float tileGap = static_cast<float>(pickerTileGap);
            const float tileH = static_cast<float>(pickerTileHeight);
            const float tileW = ((right - left) - (2.0F * tileGap)) / 3.0F;
            const float tileRadius = 9.0F * s;

            for (int i = 0; i < 12; ++i) {
                const int r = i / 3;
                const int c = i % 3;
                // Right-to-left: col 0 is rightmost, col 2 is leftmost.
                const float tileRight = right - (static_cast<float>(c) * (tileW + tileGap));
                const float tileLeft = tileRight - tileW;
                const float tileTop = rowTop + (static_cast<float>(r) * (tileH + tileGap));
                const float tileBottom = tileTop + tileH;
                const D2D1_RECT_F tileRect = D2D1::RectF(tileLeft, tileTop, tileRight, tileBottom);
                const D2D1_ROUNDED_RECT tileShape = D2D1::RoundedRect(tileRect, tileRadius, tileRadius);

                int value = 0;
                std::wstring label;
                bool isSelectedTile = false;
                bool isCurrentTile = false;
                if (calendarView_ == CalendarView::Years) {
                    value = yearPageStart_ + i;
                    wchar_t yBuf[16]{};
                    swprintf_s(yBuf, L"%d", value);
                    label = ToPersianDigits(yBuf);
                    isSelectedTile = (value == viewYear_);
                    isCurrentTile = (value == content.jalali.year);
                } else {
                    value = i + 1;
                    label = JalaliMonthName(value);
                    isSelectedTile = (value == viewMonth_);
                    isCurrentTile = (viewYear_ == content.jalali.year && value == content.jalali.month);
                }
                const bool isHoveredTile = (hoveredDay_ == value);

                if (isSelectedTile) {
                    context->FillRoundedRectangle(tileShape, dayNumberBrush.Get());
                } else if (isHoveredTile) {
                    context->FillRoundedRectangle(tileShape, pillHoverBrush.Get());
                    context->DrawRoundedRectangle(tileShape, linkBrush.Get(), 1.0F);
                } else {
                    context->FillRoundedRectangle(tileShape, pillFillBrush.Get());
                    context->DrawRoundedRectangle(
                        tileShape, isCurrentTile ? dayNumberBrush.Get() : borderBrush.Get(),
                        isCurrentTile ? std::max(1.4F, 1.6F * s) : 1.0F);
                }

                context->DrawText(label.c_str(), static_cast<UINT32>(label.size()),
                                  calDayFormat.Get(), tileRect,
                                  isSelectedTile ? whiteBrush.Get() : textBrush.Get(),
                                  D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);

                DayCellHit hit;
                hit.rect = {static_cast<LONG>(std::floor(tileLeft)),
                            static_cast<LONG>(std::floor(tileTop)),
                            static_cast<LONG>(std::ceil(tileRight)),
                            static_cast<LONG>(std::ceil(tileBottom))};
                hit.day = value;
                dayCells_.push_back(hit);
            }
            rowTop += (4.0F * tileH) + (3.0F * tileGap);
        } else {
        // Weekday column headers (RTL: شنبه on right .. جمعه on left).
        static const wchar_t* const kShortWeekdays[7] = {
            L"ش", L"ی", L"د", L"س", L"چ", L"پ", L"ج",
        };
        const float cellWidth = (right - left) / 7.0F;
        for (int col = 0; col < 7; ++col) {
            const float cellRight = right - (static_cast<float>(col) * cellWidth);
            const float cellLeft = cellRight - cellWidth;
            const D2D1_RECT_F hdrRect =
                D2D1::RectF(cellLeft, rowTop, cellRight, rowTop + static_cast<float>(calHeaderHeight));
            context->DrawText(kShortWeekdays[col], 1, calHeaderFormat.Get(), hdrRect,
                              col == 6 ? holidayBrush.Get() : mutedBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        }
        rowTop += static_cast<float>(calHeaderHeight);

        // Month day cells with distinct holiday badges.
        const float cellH = static_cast<float>(calCellHeight);
        const float badgeRadius = std::min(cellWidth, cellH) * 0.43F;
        for (int day = 1; day <= daysInViewMonth; ++day) {
            const int cellIndex = startCol + (day - 1);
            const int gridRow = cellIndex / 7;
            const int gridCol = cellIndex % 7;

            const float cellRight = right - (static_cast<float>(gridCol) * cellWidth);
            const float cellLeft = cellRight - cellWidth;
            const float cellTop = rowTop + (static_cast<float>(gridRow) * cellH);
            const float cellBottom = cellTop + cellH;
            const float cx = (cellLeft + cellRight) * 0.5F;
            const float cy = (cellTop + cellBottom) * 0.5F;

            const Date cellJalali{viewYear_, viewMonth_, day};
            const Date cellGreg = JalaliToGregorian(viewYear_, viewMonth_, day);
            const Date cellHijri = AdjustedHijriForGregorian(cellGreg, hijriOffset);
            const bool isToday = SameDate(cellJalali, content.jalali);
            const bool isSelected = SameDate(cellJalali, selectedJalali_);
            const bool isHovered = (hoveredDay_ == day);

            bool cellHoliday = false;
            const auto cellEvs = resolveDayInfo(cellJalali, cellGreg, cellHijri, cellHoliday);
            const bool hasOccasion = !cellEvs.empty();

            const D2D1_ELLIPSE circle = D2D1::Ellipse(D2D1::Point2F(cx, cy), badgeRadius, badgeRadius);
            if (isSelected) {
                context->FillEllipse(circle, cellHoliday ? holidayBrush.Get() : dayNumberBrush.Get());
            } else if (cellHoliday) {
                // Distinct holiday styling: soft red badge + subtle red ring.
                context->FillEllipse(circle, isHovered ? holidayHoverBrush.Get() : holidayBgBrush.Get());
                context->DrawEllipse(circle, holidayBorderBrush.Get(), std::max(1.0F, 1.1F * s));
            } else if (isHovered) {
                context->FillEllipse(circle, pillHoverBrush.Get());
            }
            if (isToday && !isSelected) {
                context->DrawEllipse(circle, cellHoliday ? holidayBrush.Get() : dayNumberBrush.Get(),
                                     std::max(1.5F, 1.8F * s));
            }

            wchar_t dayBuf[8]{};
            swprintf_s(dayBuf, L"%d", day);
            const std::wstring dayStr = ToPersianDigits(dayBuf);
            const D2D1_RECT_F dayRect = D2D1::RectF(cellLeft, cellTop, cellRight, cellBottom);
            ID2D1Brush* dayTextBrush = textBrush.Get();
            if (isSelected) {
                dayTextBrush = whiteBrush.Get();
            } else if (cellHoliday) {
                dayTextBrush = holidayBrush.Get();
            }
            context->DrawText(dayStr.c_str(), static_cast<UINT32>(dayStr.size()),
                              calDayFormat.Get(), dayRect, dayTextBrush,
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);

            if (hasOccasion) {
                const float dotR = std::max(1.3F, 1.6F * s);
                const float dotY = cy + badgeRadius - (3.0F * s);
                context->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, dotY), dotR, dotR),
                                     isSelected ? whiteBrush.Get()
                                                : (cellHoliday ? holidayBrush.Get() : linkBrush.Get()));
            }

            DayCellHit hit;
            hit.rect = {static_cast<LONG>(std::floor(cellLeft)),
                        static_cast<LONG>(std::floor(cellTop)),
                        static_cast<LONG>(std::ceil(cellRight)),
                        static_cast<LONG>(std::ceil(cellBottom))};
            hit.day = day;
            dayCells_.push_back(hit);
        }
        rowTop += static_cast<float>(gridRows * calCellHeight);

        // Live mouseover 3-calendar preview box (Shamsi, Miladi, Qamari).
        rowTop += 8.0F * s;
        const D2D1_RECT_F boxRect =
            D2D1::RectF(left, rowTop, right, rowTop + static_cast<float>(previewBoxHeight));
        const D2D1_ROUNDED_RECT boxShape = D2D1::RoundedRect(boxRect, 10.0F * s, 10.0F * s);
        context->FillRoundedRectangle(boxShape,
                                      previewHoliday ? holidayBgBrush.Get() : pillFillBrush.Get());
        context->DrawRoundedRectangle(boxShape,
                                      previewHoliday ? holidayBorderBrush.Get() : borderBrush.Get(),
                                      1.0F);

        const float boxInnerLeft = left + static_cast<float>(previewBoxPad);
        const float boxInnerRight = right - static_cast<float>(previewBoxPad);
        float boxY = rowTop + static_cast<float>(previewBoxPad);

        wchar_t pvDayBuf[8]{};
        wchar_t pvYearBuf[16]{};
        swprintf_s(pvDayBuf, L"%d", previewJalali.day);
        swprintf_s(pvYearBuf, L"%d", previewJalali.year);
        std::wstring pvTitle = PersianWeekdayName(previewGreg) + L" " + ToPersianDigits(pvDayBuf) +
                               L" " + JalaliMonthName(previewJalali.month) + L" " +
                               ToPersianDigits(pvYearBuf);
        if (previewHoliday) {
            pvTitle += L"  •  تعطیل";
        }
        const D2D1_RECT_F pvTitleRect =
            D2D1::RectF(boxInnerLeft, boxY, boxInnerRight, boxY + static_cast<float>(previewTitleH));
        context->DrawText(pvTitle.c_str(), static_cast<UINT32>(pvTitle.size()),
                          summaryTitleFormat.Get(), pvTitleRect,
                          previewHoliday ? holidayBrush.Get() : textBrush.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        boxY += static_cast<float>(previewTitleH);

        const float dateBoxWidth = 92.0F * s;
        const auto drawPreviewRow = [&](const wchar_t* label, const std::wstring& dateStr,
                                        const std::wstring& monthName) {
            const std::wstring rightText = std::wstring(label) + L": " + monthName;
            const D2D1_RECT_F leftRect = D2D1::RectF(
                boxInnerLeft, boxY, boxInnerLeft + dateBoxWidth, boxY + static_cast<float>(previewRowH));
            const D2D1_RECT_F rightRect = D2D1::RectF(
                boxInnerLeft + dateBoxWidth + (6.0F * s), boxY, boxInnerRight,
                boxY + static_cast<float>(previewRowH));
            context->DrawText(rightText.c_str(), static_cast<UINT32>(rightText.size()),
                              summaryRowFormat.Get(), rightRect, mutedBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            context->DrawText(dateStr.c_str(), static_cast<UINT32>(dateStr.size()),
                              summaryDateFormat.Get(), leftRect, textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            boxY += static_cast<float>(previewRowH);
        };

        drawPreviewRow(L"شمسی", ToPersianDigits(FormatDate(previewJalali)),
                       JalaliMonthName(previewJalali.month));
        drawPreviewRow(L"میلادی", ToPersianDigits(FormatDate(previewGreg)),
                       GregorianMonthName(previewGreg.month));
        if (previewHijri.year > 0) {
            drawPreviewRow(L"قمری", ToPersianDigits(FormatDate(previewHijri)),
                           HijriMonthName(previewHijri.month));
        }

        rowTop += static_cast<float>(previewBoxHeight);

        // Selected day occasions below.
        rowTop += static_cast<float>(separatorGap);
        context->DrawLine(D2D1::Point2F(left, rowTop), D2D1::Point2F(right, rowTop),
                          separatorBrush.Get(), 1.0F);
        rowTop += 1.0F + (10.0F * s);
        if (eventLayouts.empty()) {
            const D2D1_RECT_F emptyRect =
                D2D1::RectF(left, rowTop, right, rowTop + static_cast<float>(noEventHeight));
            context->DrawText(kNoOccasionText, static_cast<UINT32>(std::size(kNoOccasionText) - 1),
                              summaryRowFormat.Get(), emptyRect, mutedBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            rowTop += static_cast<float>(noEventHeight);
        } else {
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
                    D2D1::Ellipse(D2D1::Point2F(bulletX, rowTop + event.firstLineCenter),
                                  bulletRadius, bulletRadius),
                    eventBrush);
                LinkHit hit;
                hit.rect = {static_cast<LONG>(left), static_cast<LONG>(rowTop),
                            static_cast<LONG>(right),
                            static_cast<LONG>(rowTop + static_cast<float>(event.height))};
                hit.url = event.url;
                hit.text = event.text;
                links_.push_back(std::move(hit));
                ++linkIndex;
                rowTop += static_cast<float>(event.height) + static_cast<float>(eventGap);
            }
        }
        }
    } else {
        // Default compact daily view with top-left "تقویم ماه" pill and circled day number.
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
                    dayTextWidth = std::ceil(
                        std::max(metrics.widthIncludingTrailingWhitespace, metrics.width));
                    dayTextHeight = std::ceil(metrics.height);
                }
            }
        }
        const float calBtnHeight = std::max(20.0F, 22.0F * s);
        const float calBtnWidth =
            std::max(68.0F * s, measureWidth(kCalendarBtnText, pillFormat.Get()) + (16.0F * s));
        const float dayColumnGap = std::max(6.0F, 10.0F * s);
        const float minCircleDiameter = std::max(dayTextWidth, dayTextHeight * 0.85F) + (18.0F * s);
        const float dayColumnWidth =
            std::max({minCircleDiameter, calBtnWidth, dayTextWidth > 0.0F ? dayTextWidth : 24.0F * s}) +
            dayColumnGap;
        const float contentLeft = left + dayColumnWidth;
        const float dateColumnWidth = 90.0F * s;
        const float columnGap = 8.0F * s;
        const float monthColumnWidth =
            std::max(1.0F, static_cast<float>(bodyWidth - (padding * 2)) - dayColumnWidth -
                               dateColumnWidth - columnGap);
        const float dateLeft = right - dateColumnWidth;
        const float monthRight = dateLeft - columnGap;
        const float monthLeft = monthRight - monthColumnWidth;

        // Draw small top-left calendar toggle button.
        const D2D1_RECT_F calBtnRect =
            D2D1::RectF(left, blockTop, left + calBtnWidth, blockTop + calBtnHeight);
        drawPillButton(calBtnRect, kCalendarBtnText, hoveredToggleMode_, toggleModeRect_);

        if (!content.weekday.empty()) {
            const D2D1_RECT_F weekdayRect =
                D2D1::RectF(contentLeft, rowTop, right, rowTop + static_cast<float>(headerHeight));
            context->DrawText(content.weekday.c_str(), static_cast<UINT32>(content.weekday.size()),
                              weekdayFormat.Get(), weekdayRect,
                              content.holiday ? holidayBrush.Get() : textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        }
        rowTop += static_cast<float>(headerHeight);
        if (content.holiday) {
            rowTop += static_cast<float>(holidayGap);
            const D2D1_RECT_F holidayRect = D2D1::RectF(
                contentLeft, rowTop, right, rowTop + static_cast<float>(holidayHeight));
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
            context->DrawText(row.date.c_str(), static_cast<UINT32>(row.date.size()),
                              dateFormat.Get(), dateRect, textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            context->DrawText(row.month.c_str(), static_cast<UINT32>(row.month.size()),
                              monthFormat.Get(), monthRect, textBrush.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
            rowTop += static_cast<float>(rowHeight);
        }

        if (noteLayout != nullptr) {
            rowTop += static_cast<float>(noteGap);
            context->DrawTextLayout(D2D1::Point2F(left, rowTop), noteLayout.Get(), linkBrush.Get(),
                                    D2D1_DRAW_TEXT_OPTIONS_NONE);
            rowTop += static_cast<float>(noteHeight);
        }

        float textLeftEdge = right;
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

        // Circled day number positioned cleanly below the top-left calendar button.
        Microsoft::WRL::ComPtr<IDWriteTextLayout> dayLayout;
        if (SUCCEEDED(dwriteFactory->CreateTextLayout(
                dayText.c_str(), static_cast<UINT32>(dayText.size()), dayNumberFormat.Get(),
                dayBandWidth, std::max(dayTextHeight, 1.0F),
                dayLayout.ReleaseAndGetAddressOf())) &&
            dayLayout != nullptr) {
            const float circleBandTop = blockTop + calBtnHeight + (6.0F * s);
            const float circleBandHeight = std::max(1.0F, rowTop - circleBandTop);
            const float circleCenterX = left + (dayBandWidth * 0.5F);
            const float circleCenterY = circleBandTop + (circleBandHeight * 0.5F);
            const float maxDiameter =
                std::max(28.0F * s, std::min(dayBandWidth, circleBandHeight) - (4.0F * s));
            const float desiredDiameter =
                std::max(dayTextWidth, dayTextHeight * 0.85F) + (18.0F * s);
            const float circleRadius = std::min(desiredDiameter, maxDiameter) * 0.5F;
            const D2D1_ELLIPSE dayCircle = D2D1::Ellipse(
                D2D1::Point2F(circleCenterX, circleCenterY), circleRadius, circleRadius);

            context->FillEllipse(dayCircle, content.holiday ? holidayBgBrush.Get() : pillFillBrush.Get());
            context->DrawEllipse(dayCircle,
                                 content.holiday ? holidayBrush.Get() : dayNumberBrush.Get(),
                                 std::max(1.5F, 1.8F * s));

            const float dayTop = circleCenterY - (dayTextHeight * 0.5F);
            context->DrawTextLayout(D2D1::Point2F(left, dayTop), dayLayout.Get(),
                                    content.holiday ? holidayBrush.Get() : dayNumberBrush.Get(),
                                    D2D1_DRAW_TEXT_OPTIONS_NONE);
        }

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
                    D2D1::Ellipse(D2D1::Point2F(bulletX, rowTop + event.firstLineCenter),
                                  bulletRadius, bulletRadius),
                    eventBrush);
                LinkHit hit;
                hit.rect = {static_cast<LONG>(left), static_cast<LONG>(rowTop),
                            static_cast<LONG>(right),
                            static_cast<LONG>(rowTop + static_cast<float>(event.height))};
                hit.url = event.url;
                hit.text = event.text;
                links_.push_back(std::move(hit));
                ++linkIndex;
                rowTop += static_cast<float>(event.height) + static_cast<float>(eventGap);
            }
        }
    }

    // Shared About footer row.
    rowTop += static_cast<float>(aboutGap);
    context->DrawLine(D2D1::Point2F(left, rowTop), D2D1::Point2F(right, rowTop),
                      separatorBrush.Get(), 1.0F);
    rowTop += 1.0F;
    rowTop += static_cast<float>(aboutTopGap);
    const float aboutTextWidth = measureWidth(kAboutRowText, aboutFormat.Get());
    aboutRect_.right = static_cast<LONG>(right);
    aboutRect_.left = static_cast<LONG>(right - std::max(1.0F, aboutTextWidth + 2.0F));
    aboutRect_.top = static_cast<LONG>(rowTop);
    aboutRect_.bottom = static_cast<LONG>(rowTop + static_cast<float>(aboutHeight));
    const D2D1_RECT_F aboutTextRect =
        D2D1::RectF(left, rowTop, right, rowTop + static_cast<float>(aboutHeight));
    context->DrawText(kAboutRowText, static_cast<UINT32>(std::size(kAboutRowText) - 1),
                      aboutFormat.Get(), aboutTextRect,
                      hoveredAbout_ ? holidayBrush.Get() : linkBrush.Get(),
                      D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);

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

int TooltipWindow::HitTestLink(POINT clientPoint) const {
    for (size_t index = 0; index < links_.size(); ++index) {
        if (PtInRect(&links_[index].rect, clientPoint) != 0) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

int TooltipWindow::HitTestDay(POINT clientPoint) const {
    for (const DayCellHit& cell : dayCells_) {
        if (PtInRect(&cell.rect, clientPoint) != 0) {
            return cell.day;
        }
    }
    return -1;
}

void TooltipWindow::HandleMouseMove(POINT screenPoint) {
    POINT point = screenPoint;
    const bool validClient = (window_ != nullptr && ScreenToClient(window_, &point) != FALSE);

    const int hitLink = validClient ? HitTestLink(point) : -1;
    const int hitDay = (validClient && calendarMode_) ? HitTestDay(point) : -1;
    const bool overAbout = validClient && PtInRect(&aboutRect_, point) != FALSE;
    const bool overToggle = validClient && PtInRect(&toggleModeRect_, point) != FALSE;
    const bool overToday = validClient && calendarMode_ && PtInRect(&todayBtnRect_, point) != FALSE;
    const bool overPrev = validClient && calendarMode_ && PtInRect(&prevMonthRect_, point) != FALSE;
    const bool overNext = validClient && calendarMode_ && PtInRect(&nextMonthRect_, point) != FALSE;
    const bool overNavTitle =
        validClient && calendarMode_ && PtInRect(&navTitleRect_, point) != FALSE;

    if (hitLink != hoveredLink_ || hitDay != hoveredDay_ || overAbout != hoveredAbout_ ||
        overToggle != hoveredToggleMode_ || overToday != hoveredTodayBtn_ ||
        overPrev != hoveredPrevMonth_ || overNext != hoveredNextMonth_ ||
        overNavTitle != hoveredNavTitle_) {
        hoveredLink_ = hitLink;
        hoveredDay_ = hitDay;
        hoveredAbout_ = overAbout;
        hoveredToggleMode_ = overToggle;
        hoveredTodayBtn_ = overToday;
        hoveredPrevMonth_ = overPrev;
        hoveredNextMonth_ = overNext;
        hoveredNavTitle_ = overNavTitle;
        Refresh();
    }

    const bool interactive = (hitLink >= 0 || hitDay > 0 || overAbout || overToggle || overToday ||
                              overPrev || overNext || overNavTitle);
    SetCursor(LoadCursorW(nullptr, interactive ? IDC_HAND : IDC_ARROW));
}

void TooltipWindow::HandleClick(POINT screenPoint) {
    if (window_ == nullptr) {
        return;
    }
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == FALSE) {
        return;
    }

    if (PtInRect(&toggleModeRect_, point) != FALSE) {
        calendarMode_ = !calendarMode_;
        calendarView_ = CalendarView::Days;
        if (calendarMode_) {
            viewYear_ = lastContent_.jalali.year;
            viewMonth_ = lastContent_.jalali.month;
            selectedJalali_ = lastContent_.jalali;
            yearPageStart_ = (viewYear_ / 12) * 12;
        }
        keepOpenUntilTick_ = GetTickCount64() + 2500;
        ClearHoverStates();
        Refresh();
        return;
    }

    if (calendarMode_) {
        if (PtInRect(&todayBtnRect_, point) != FALSE) {
            calendarView_ = CalendarView::Days;
            viewYear_ = lastContent_.jalali.year;
            viewMonth_ = lastContent_.jalali.month;
            selectedJalali_ = lastContent_.jalali;
            keepOpenUntilTick_ = GetTickCount64() + 2500;
            ClearHoverStates();
            Refresh();
            return;
        }
        if (PtInRect(&navTitleRect_, point) != FALSE && calendarView_ != CalendarView::Years) {
            // Clicking "آذر ۱۴۰۵" or "۱۴۰۵" opens the 12-year picker centered around viewYear_.
            yearPageStart_ = std::clamp(viewYear_ - (viewYear_ % 12), 1300, 1489);
            calendarView_ = CalendarView::Years;
            keepOpenUntilTick_ = GetTickCount64() + 2500;
            ClearHoverStates();
            Refresh();
            return;
        }
        if (PtInRect(&prevMonthRect_, point) != FALSE) {
            keepOpenUntilTick_ = GetTickCount64() + 2500;
            if (calendarView_ == CalendarView::Days) {
                StepMonth(-1);
            } else if (calendarView_ == CalendarView::Months) {
                viewYear_ = std::clamp(viewYear_ - 1, 1300, 1500);
                ClearHoverStates();
                Refresh();
            } else {
                yearPageStart_ = std::clamp(yearPageStart_ - 12, 1300, 1489);
                ClearHoverStates();
                Refresh();
            }
            return;
        }
        if (PtInRect(&nextMonthRect_, point) != FALSE) {
            keepOpenUntilTick_ = GetTickCount64() + 2500;
            if (calendarView_ == CalendarView::Days) {
                StepMonth(1);
            } else if (calendarView_ == CalendarView::Months) {
                viewYear_ = std::clamp(viewYear_ + 1, 1300, 1500);
                ClearHoverStates();
                Refresh();
            } else {
                yearPageStart_ = std::clamp(yearPageStart_ + 12, 1300, 1489);
                ClearHoverStates();
                Refresh();
            }
            return;
        }
        const int clickedValue = HitTestDay(point);
        if (clickedValue > 0) {
            keepOpenUntilTick_ = GetTickCount64() + 2500;
            if (calendarView_ == CalendarView::Years) {
                viewYear_ = clickedValue;
                calendarView_ = CalendarView::Months;
                ClearHoverStates();
                Refresh();
            } else if (calendarView_ == CalendarView::Months) {
                viewMonth_ = clickedValue;
                if (viewYear_ == lastContent_.jalali.year &&
                    viewMonth_ == lastContent_.jalali.month) {
                    selectedJalali_ = lastContent_.jalali;
                } else {
                    selectedJalali_ = Date{viewYear_, viewMonth_, 1};
                }
                calendarView_ = CalendarView::Days;
                ClearHoverStates();
                Refresh();
            } else {
                selectedJalali_ = Date{viewYear_, viewMonth_, clickedValue};
                hoveredLink_ = -1;
                Refresh();
            }
            return;
        }
    }

    if (PtInRect(&aboutRect_, point) != FALSE) {
        if (aboutHandler_) {
            aboutHandler_();
        }
        return;
    }

    const int hit = HitTestLink(point);
    if (hit < 0 || static_cast<size_t>(hit) >= links_.size()) {
        return;
    }
    const LinkHit& link = links_[static_cast<size_t>(hit)];
    const std::wstring url = link.url.empty() ? GoogleSearchUrl(link.text) : link.url;
    if (!url.empty()) {
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

bool TooltipWindow::ShouldKeepOpen() const {
    if (!motion_.IsVisible()) {
        return false;
    }
    if (calendarMode_) {
        return true;
    }
    return keepOpenUntilTick_ != 0 && GetTickCount64() < keepOpenUntilTick_;
}

bool TooltipWindow::ContainsPoint(POINT point, int tolerance) const {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return false;
    }
    RECT rect{};
    if (GetWindowRect(window_, &rect) == 0) {
        return false;
    }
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
            if (hoveredLink_ >= 0 || hoveredAbout_ || hoveredToggleMode_ || hoveredTodayBtn_ ||
                hoveredPrevMonth_ || hoveredNextMonth_ || hoveredNavTitle_ || hoveredDay_ > 0) {
                ClearHoverStates();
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
    calendarMode_ = false;
    calendarView_ = CalendarView::Days;
    viewYear_ = content.jalali.year;
    viewMonth_ = content.jalali.month;
    selectedJalali_ = content.jalali;
    ClearHoverStates();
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
    calendarMode_ = false;
    calendarView_ = CalendarView::Days;
    keepOpenUntilTick_ = 0;
    ClearHoverStates();
    motion_.BeginHide(motion_.alpha(), slideDistance_, above_ ? 1 : -1);
    StartAnimationTimer();
}

void TooltipWindow::HideNow() {
    StopAnimationTimer();
    calendarMode_ = false;
    calendarView_ = CalendarView::Days;
    keepOpenUntilTick_ = 0;
    ClearHoverStates();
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
