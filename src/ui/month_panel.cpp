#include "month_panel.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "text_search.hpp"

namespace segah {
namespace {

constexpr const wchar_t* kMonths[] = {
    L"فروردین", L"اردیبهشت", L"خرداد", L"تیر", L"مرداد", L"شهریور",
    L"مهر",     L"آبان",     L"آذر",   L"دی",  L"بهمن",  L"اسفند",
};
constexpr const wchar_t* kWeekdays[] = {L"ش", L"ی", L"د", L"س", L"چ", L"پ", L"ج"};
constexpr const wchar_t* kMonthOrdinals[] = {
    L"یکم", L"دوم", L"سوم", L"چهارم", L"پنجم", L"ششم",
    L"هفتم", L"هشتم", L"نهم", L"دهم", L"یازدهم", L"دوازدهم"};
constexpr float kNavDip = 60, kWeekDip = 26, kWeekGapDip = 8, kCellDip = 48, kGapDip = 20,
                kTodayDip = 30, kEventsDip = 30, kBottomDip = 10, kSearchDip = 34,
                kHeadDip = 30, kFadeDip = 22;

std::wstring Fa(int value) {
    return ToPersianDigits(std::to_wstring(value));
}

RECT ToRect(const D2D1_RECT_F& r) {
    return {static_cast<LONG>(r.left), static_cast<LONG>(r.top), static_cast<LONG>(r.right),
            static_cast<LONG>(r.bottom)};
}

}

void MonthPanel::SetToday(const Date& today, bool holidaysOnly, bool showHijri) {
    today_ = today;
    holidaysOnly_ = holidaysOnly;
    showHijri_ = showHijri;
    if (month_ == 0 && today.year > 0 && today.month >= 1 && today.month <= 12) {
        month_ = today.month;
    }
}

void MonthPanel::ShowCurrentMonth() {
    month_ = today_.month;
    selected_ = 0;
    if (query_.empty()) scroll_ = 0;
    ClearHover();
}

void MonthPanel::ClearHover() {
    hotDay_ = hotMonth_ = hotNav_ = 0;
    listHover_ = barHover_ = dragging_ = false;
    navZoneHover_ = false;
    navFade_ = 0.0F;
    navFadeTick_ = 0;
}

void MonthPanel::Reset() {
    query_.clear();
    focused_ = false;
    caretOn_ = true;
    dayClicked_ = false;
    selected_ = revealDay_ = 0;
    scroll_ = 0;
    ClearHover();
}

float MonthPanel::MaxScroll() const {
    return std::max(0.0F, contentHeight_ - listHeight_);
}

float MonthPanel::ThumbHeight() const {
    return std::max(18 * scale_, listHeight_ * listHeight_ / std::max(1.0F, contentHeight_));
}

void MonthPanel::BuildRows(GraphicsDevice& device, float width) {
    const float s = scale_;
    const bool searching = !query_.empty();
    const auto format = device.CreateTextFormat(
        13.0F * s, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
        DWRITE_WORD_WRAPPING_WRAP, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, DWRITE_FONT_WEIGHT_LIGHT);
    rows_.clear();
    contentHeight_ = 0;
    if (format == nullptr) return;
    const float textWidth = width - (searching ? 82 : 42) * s;
    const auto add = [&](Row row, const std::wstring& text) {
        if (FAILED(device.TextFactory()->CreateTextLayout(
                text.c_str(), static_cast<UINT32>(text.size()), format.Get(), textWidth, 4096.0F,
                row.layout.ReleaseAndGetAddressOf()))) {
            return;
        }
        DWRITE_TEXT_METRICS metrics{};
        row.layout->GetMetrics(&metrics);
        row.top = contentHeight_;
        row.height = std::ceil(metrics.height + 9.0F * s);
        contentHeight_ += row.height;
        rows_.push_back(std::move(row));
    };
    if (searching) {
        if (!service_.YearReady(today_.year)) return;
        const std::wstring needle = NormalizeSearchText(query_);
        for (const YearEvent& event : service_.YearEvents(today_.year)) {
            if ((holidaysOnly_ && !event.holiday) || event.month < 1 || event.month > 12 ||
                NormalizeSearchText(event.text).find(needle) == std::wstring::npos) {
                continue;
            }
            Row row;
            row.month = event.month;
            row.day = event.day;
            row.date = Fa(event.day) + L" " + kMonths[event.month - 1];
            if (event.holiday) {
                row.holidays.push_back({0, static_cast<UINT32>(event.text.size())});
            }
            add(std::move(row), event.text);
            if (rows_.size() >= 60) break;
        }
        return;
    }
    for (const DayCell& cell : data_.cells) {
        if (!cell.inMonth) continue;

        std::wstring joined;
        Row row;
        row.month = month_;
        row.day = cell.sh.day;
        row.date = Fa(cell.sh.day);
        for (const Occasion& occasion : cell.occasions) {
            if (holidaysOnly_ && !occasion.holiday) continue;
            if (!joined.empty()) joined += L"، ";
            if (occasion.holiday) {
                row.holidays.push_back({static_cast<UINT32>(joined.size()),
                                        static_cast<UINT32>(occasion.text.size())});
            }
            joined += occasion.text;
        }
        if (!joined.empty()) add(std::move(row), joined);
    }
}

int MonthPanel::Measure(GraphicsDevice& device, float width, float sideWidth, float maxHeight,
                        float scale) {
    scale_ = scale;
    width_ = width;
    if (!Ready()) {
        data_ = MonthData{};
        rows_.clear();
        contentHeight_ = 0;
        gridHeight_ = std::round(49 * scale);
        return static_cast<int>(gridHeight_);
    }
    data_ = service_.Get(today_.year, month_);
    const unsigned version = service_.Version();
    const float s = scale;

    const bool hasTodayButton = month_ != today_.month;
    const float fixed = std::round(
        (kNavDip + kWeekDip + kWeekGapDip + kGapDip + kEventsDip + 4.0F +
         (hasTodayButton ? kTodayDip + 4.0F : 0.0F) + kBottomDip) *
        s);
    cell_ = std::round(std::clamp((maxHeight - fixed) / 6, 36 * s, kCellDip * s));
    gridHeight_ = fixed + cell_ * 6;
    const bool rowsMatch = rowsValid_ && rowsYear_ == today_.year && rowsMonth_ == month_ &&
                           rowsQuery_ == query_ && rowsSideWidth_ == sideWidth &&
                           rowsScale_ == scale && rowsHolidaysOnly_ == holidaysOnly_ &&
                           rowsShowHijri_ == showHijri_ && rowsVersion_ == version;
    if (!rowsMatch) {
        BuildRows(device, sideWidth);
        rowsValid_ = true;
        rowsYear_ = today_.year;
        rowsMonth_ = month_;
        rowsQuery_ = query_;
        rowsSideWidth_ = sideWidth;
        rowsScale_ = scale;
        rowsHolidaysOnly_ = holidaysOnly_;
        rowsShowHijri_ = showHijri_;
        rowsVersion_ = version;
    }
    return static_cast<int>(gridHeight_);
}

void MonthPanel::Draw(GraphicsDevice& device, ID2D1DeviceContext* context, IconCache& icons,
                      const UiPalette& palette, float left, float top, const D2D1_RECT_F& side) {
    const float s = scale_;
    const float right = left + width_;
    const auto make = [&](float size, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_CENTER,
                          DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_REGULAR) {
        return device.CreateTextFormat(size * s, align, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT,
                                       DWRITE_WORD_WRAPPING_NO_WRAP,
                                       DWRITE_PARAGRAPH_ALIGNMENT_CENTER, weight);
    };
    const auto title = make(15.0F, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_MEDIUM);
    const auto dayStrong = make(14.5F, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_MEDIUM);
    const auto dayLight = make(14.5F, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_LIGHT);
    const auto corner = make(10.0F, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_LIGHT);
    const auto label = make(12.0F);
    const auto caption = make(9.5F, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_LIGHT);
    const auto field = make(13.0F, DWRITE_TEXT_ALIGNMENT_LEADING);
    const auto dateLabel = make(13.0F, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_FONT_WEIGHT_LIGHT);

    Microsoft::WRL::ComPtr<IDWriteTextFormat> gregorian;
    if (SUCCEEDED(device.TextFactory()->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 9.5F * s, L"en-US", gregorian.GetAddressOf()))) {
        gregorian->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        gregorian->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush, holidayInk;
    if (!title || !dayStrong || !dayLight || !corner || !label || !caption ||
        !field || !dateLabel || !gregorian ||
        FAILED(context->CreateSolidColorBrush(palette.text, brush.GetAddressOf())) ||
        FAILED(context->CreateSolidColorBrush(palette.holiday, holidayInk.GetAddressOf()))) {
        return;
    }
    const auto color = [&](D2D1_COLOR_F c, float alpha = 1.0F) {
        c.a = alpha;
        brush->SetColor(c);
        return brush.Get();
    };
    const auto text = [&](const std::wstring& value, IDWriteTextFormat* format,
                          const D2D1_RECT_F& rect, ID2D1Brush* fill) {
        context->DrawText(value.c_str(), static_cast<UINT32>(value.size()), format, rect, fill);
    };

    if (!Ready()) {
        eventsRect_ = {};
        todayRect_ = {};
        text(L"دادهٔ تقویم در دسترس نیست", label.Get(),
             D2D1::RectF(left, top, right, top + 40.0F * s), color(palette.muted));
        return;
    }

    const ULONGLONG now = GetTickCount64();
    const float fadeDt = navFadeTick_ == 0 ? 0.0F : static_cast<float>(now - navFadeTick_);
    navFadeTick_ = now;
    const float navTarget = navZoneHover_ ? 1.0F : 0.0F;
    navFade_ = std::clamp(navFade_ + (navTarget - navFade_) * std::min(1.0F, fadeDt / 140.0F),
                          0.0F, 1.0F);
    if (std::abs(navTarget - navFade_) < 0.01F) {
        navFade_ = navTarget;
    }

    float y = top + std::round(kGapDip * s);
    const float nav = kNavDip * s;

    const float proximity = gridHeight_ * 0.1F;
    navZone_ = ToRect(D2D1::RectF(left, top - proximity, right, y + nav + proximity));
    const auto arrowSide = [&](bool previous, RECT& hit) {
        const int month = month_ + (previous ? -1 : 1);
        hit = {};
        if (month < 1 || month > 12) return;
        const float w = 96 * s;
        const float x = previous ? right - w : left;
        const D2D1_RECT_F area = D2D1::RectF(x, y - 2 * s, x + w, y + nav - 8 * s);
        hit = ToRect(area);
        const bool hot = hotNav_ == (previous ? -1 : 1);
        if (navFade_ > 0.001F) {
            if (hot) {
                context->FillRoundedRectangle(
                    D2D1::RoundedRect(area, 8 * s, 8 * s),
                    color(palette.separator, 0.7F * navFade_));
            }
            const D2D1_POINT_2F center{previous ? right - 11 * s : left + 11 * s,
                                       (area.top + area.bottom) / 2};
            D2D1_COLOR_F iconColor = palette.icon;
            iconColor.a *= navFade_;
            context->SetTransform(D2D1::Matrix3x2F::Rotation(previous ? -90.0F : 90.0F, center));
            icons.Draw(context, IconId::ChevronDown, center.x, center.y, 15 * s, iconColor);
            context->SetTransform(D2D1::Matrix3x2F::Identity());
            const float a = previous ? x : x + 20 * s;
            const float b = previous ? x + w - 20 * s : x + w;
            text(previous ? L"ماه قبل" : L"ماه بعد", caption.Get(),
                 D2D1::RectF(a, area.top, b, area.top + 15 * s),
                 color(palette.muted, 0.75F * navFade_));
            text(kMonths[month - 1], label.Get(),
                 D2D1::RectF(a, area.top + 14 * s, b, area.bottom),
                 color(hot ? palette.link : palette.muted, navFade_));
        }
    };
    arrowSide(true, prev_);
    arrowSide(false, next_);
    text(std::wstring(kMonths[month_ - 1]) + L" " + Fa(today_.year), title.Get(),
         D2D1::RectF(left + 100 * s, y - 4 * s, right - 100 * s, y + 21 * s),
         color(palette.text));
    {
        const auto ordinal =
            make(10.0F, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_LIGHT);
        text(L"(ماه " + std::wstring(kMonthOrdinals[month_ - 1]) + L")", ordinal.Get(),
             D2D1::RectF(left + 100 * s, y + 20 * s, right - 100 * s, y + 38 * s),
             color(palette.muted));
    }
    y += nav;

    const float cw = width_ / 7;
    for (int i = 0; i < 7; ++i) {
        const float x = right - cw * (i + 1);
        text(kWeekdays[i], label.Get(), D2D1::RectF(x, y, x + cw, y + kWeekDip * s),
             color(i == 6 ? palette.holiday : palette.muted));
    }
    y += (kWeekDip + kWeekGapDip) * s;

    const float frameW = cw - 8.0F * s;
    const float frameH = cell_ - 6.0F * s;
    const auto frameColor = [&](float alpha) {
        const D2D1_COLOR_F c = palette.border;
        return D2D1_COLOR_F{c.r, c.g, c.b, alpha};
    };
    const D2D1_GRADIENT_STOP frameStops[] = {
        {0.0F, frameColor(0.0F)}, {0.25F, frameColor(0.4F)},
        {0.75F, frameColor(0.4F)}, {1.0F, frameColor(0.0F)}};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> hStops, vStops;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> hFrame, vFrame;
    const bool frames =
        SUCCEEDED(context->CreateGradientStopCollection(frameStops, 4, D2D1_GAMMA_2_2,
                                                        D2D1_EXTEND_MODE_CLAMP,
                                                        hStops.GetAddressOf())) &&
        SUCCEEDED(context->CreateGradientStopCollection(frameStops, 4, D2D1_GAMMA_2_2,
                                                        D2D1_EXTEND_MODE_CLAMP,
                                                        vStops.GetAddressOf())) &&
        SUCCEEDED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({0.0F, 0.0F}, {frameW, 0.0F}), hStops.Get(),
            hFrame.GetAddressOf())) &&
        SUCCEEDED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({0.0F, 0.0F}, {0.0F, frameH}), vStops.Get(),
            vFrame.GetAddressOf()));

    dayRects_.clear();
    for (size_t i = 0; i < data_.cells.size(); ++i) {
        const DayCell& cell = data_.cells[i];
        const float x = right - cw * (i % 7 + 1);
        const float cy = y + cell_ * (i / 7);
        const D2D1_RECT_F box =
            D2D1::RectF(x + 4 * s, cy + 3 * s, x + cw - 4 * s, cy + cell_ - 3 * s);
        const bool inMonth = cell.inMonth;
        const bool today = inMonth && cell.sh.day == today_.day && month_ == today_.month;
        const bool picked = inMonth && cell.sh.day == selected_;
        const bool hot = inMonth && cell.sh.day == hotDay_ && hotMonth_ == month_;
        const float fade = inMonth ? 1.0F : 0.32F;
        if (hot || picked) {
            context->FillRectangle(box, color(palette.link, 0.36F));
        } else if (today) {
            context->FillRectangle(box, color(palette.link, 0.20F));
        }
        if (frames) {
            const auto shift = D2D1::Matrix3x2F::Translation(box.left, box.top);
            hFrame->SetTransform(shift);
            vFrame->SetTransform(shift);
            const float w = 0.75F * s;
            context->DrawLine({box.left, box.top}, {box.right, box.top}, hFrame.Get(), w);
            context->DrawLine({box.left, box.bottom}, {box.right, box.bottom}, hFrame.Get(), w);
            context->DrawLine({box.left, box.top}, {box.left, box.bottom}, vFrame.Get(), w);
            context->DrawLine({box.right, box.top}, {box.right, box.bottom}, vFrame.Get(), w);
        }
        if (picked) context->DrawRectangle(box, color(palette.link), 1.5F * s);
        if (cell.sh.year > 0) {
            IDWriteTextFormat* const dayFormat = today ? dayStrong.Get() : dayLight.Get();
            text(Fa(cell.sh.day), dayFormat,
                 D2D1::RectF(x, cy + 4 * s, x + cw, cy + cell_ * 0.60F),
                 color(cell.holiday ? palette.holiday : palette.text, fade));
            const float foot = cy + cell_ - 19 * s;
            if (showHijri_ && cell.hijri.day > 0) {
                text(Fa(cell.hijri.day), corner.Get(),
                     D2D1::RectF(x + cw / 2, foot, x + cw - 7 * s, foot + 13 * s),
                     color(palette.muted, fade));
            }
            const D2D1_RECT_F gregRect = showHijri_
                ? D2D1::RectF(x + 7 * s, foot, x + cw / 2, foot + 13 * s)
                : D2D1::RectF(x, foot, x + cw, foot + 13 * s);
            text(std::to_wstring(cell.gregorian.day), gregorian.Get(), gregRect,
                 color(palette.muted, fade));
            if (inMonth) dayRects_.emplace_back(ToRect(box), cell.sh.day);
        }
    }

    float ty = y + cell_ * 6 + 2 * s;
    {
        const D2D1_RECT_F button = D2D1::RectF(left, ty, right, ty + kEventsDip * s);
        eventsRect_ = ToRect(button);
        const bool hot = hotNav_ == 3;
        context->FillRoundedRectangle(D2D1::RoundedRect(button, 8 * s, 8 * s),
                                      color(palette.separator, hot ? 1.0F : 0.5F));
        text(eventsOpen_ ? L"بستن مناسبت‌های این ماه" : L"نمایش مناسبت‌های این ماه",
             label.Get(), button, color(hot ? palette.link : palette.muted));
        ty += kEventsDip * s + 4 * s;
    }
    todayRect_ = {};
    if (month_ != today_.month) {
        const D2D1_RECT_F button = D2D1::RectF(left, ty, right, ty + kTodayDip * s);
        todayRect_ = ToRect(button);
        const bool hot = hotNav_ == 2;
        context->FillRoundedRectangle(D2D1::RoundedRect(button, 8 * s, 8 * s),
                                      color(palette.separator, hot ? 1.0F : 0.5F));
        text(L"برو به امروز", label.Get(), button, color(hot ? palette.link : palette.muted));
    }

    const D2D1_RECT_F box =
        D2D1::RectF(side.left, side.top, side.right, side.top + kSearchDip * s);
    search_ = ToRect(box);
    const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(box, 9 * s, 9 * s);
    context->FillRoundedRectangle(shape, color(palette.chip));
    context->DrawRoundedRectangle(shape, color(focused_ ? palette.link : palette.chipBorder),
                                  1.0F * s);
    const D2D1_RECT_F input =
        D2D1::RectF(box.left + 30 * s, box.top, box.right - 12 * s, box.bottom);
    if (query_.empty()) {
        text(L"جستجو در مناسبت‌های امسال…", field.Get(), input, color(palette.muted, 0.8F));
    } else {
        text(query_, field.Get(), input, color(palette.text));
    }
    if (focused_ && caretOn_) {
        float textWidth = 0;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> probe;
        if (!query_.empty() && SUCCEEDED(device.TextFactory()->CreateTextLayout(
                query_.c_str(), static_cast<UINT32>(query_.size()), field.Get(),
                input.right - input.left, kSearchDip * s, probe.GetAddressOf()))) {
            DWRITE_TEXT_METRICS metrics{};
            probe->GetMetrics(&metrics);
            textWidth = metrics.widthIncludingTrailingWhitespace;
        }
        const float cx = std::max(input.left, input.right - textWidth - 1 * s);
        context->DrawLine({cx, box.top + 9 * s}, {cx, box.bottom - 9 * s}, color(palette.link),
                          1.5F * s);
    }
    clear_ = {};
    if (!query_.empty()) {
        const D2D1_RECT_F cross =
            D2D1::RectF(box.left + 4 * s, box.top, box.left + 30 * s, box.bottom);
        clear_ = ToRect(cross);
        text(L"✕", label.Get(), cross, color(palette.muted));
    }

    float ly = box.bottom + 6 * s;
    const std::wstring heading =
        query_.empty() ? L"مناسبت‌های " + std::wstring(kMonths[month_ - 1]) : L"نتایج جستجو";
    text(heading, field.Get(),
         D2D1::RectF(side.left, ly, side.right - 4 * s, ly + kHeadDip * s),
         color(palette.muted));
    ly += kHeadDip * s;
    listScreenTop_ = ly;
    listHeight_ = std::max(0.0F, side.bottom - ly);
    scroll_ = std::clamp(scroll_, 0.0F, MaxScroll());
    if (revealDay_ != 0 && query_.empty()) {
        Reveal(revealDay_);
        revealDay_ = 0;
    }
    const D2D1_RECT_F listRect = D2D1::RectF(side.left, ly, side.right, ly + listHeight_);
    list_ = ToRect(listRect);
    bar_ = ToRect(D2D1::RectF(side.left - 9 * s, ly, side.left + 13 * s, ly + listHeight_));

    const bool above = scroll_ > 0.5F;
    const bool below = scroll_ < MaxScroll() - 0.5F;
    const float edge = std::min(0.4F, kFadeDip * s / std::max(1.0F, listHeight_));
    const D2D1_GRADIENT_STOP stops[] = {
        {0.0F, D2D1::ColorF(0, 0, 0, above ? 0.0F : 1.0F)},
        {edge, D2D1::ColorF(0, 0, 0, 1.0F)},
        {1.0F - edge, D2D1::ColorF(0, 0, 0, 1.0F)},
        {1.0F, D2D1::ColorF(0, 0, 0, below ? 0.0F : 1.0F)},
    };
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> mask;
    if (SUCCEEDED(context->CreateGradientStopCollection(stops, 4, collection.GetAddressOf()))) {
        context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({side.left, ly}, {side.left, ly + listHeight_}),
            collection.Get(), mask.GetAddressOf());
    }
    context->PushLayer(D2D1::LayerParameters1(listRect, nullptr,
                                              D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                              D2D1::IdentityMatrix(), 1.0F, mask.Get()),
                       nullptr);

    if (!query_.empty() && !service_.YearReady(today_.year)) {
        text(L"دادهٔ تقویم در دسترس نیست", label.Get(),
             D2D1::RectF(side.left, ly, side.right, ly + 50 * s), color(palette.muted));
    } else if (rows_.empty()) {
        text(!query_.empty() ? L"مناسبتی پیدا نشد"
             : data_.hasData ? L"مناسبتی در این ماه نیست"
                            : L"دادهٔ تقویم در دسترس نیست",
             label.Get(), D2D1::RectF(side.left, ly, side.right, ly + 50 * s),
             color(palette.muted));
    }
    const float dateWidth = (query_.empty() ? 28 : 68) * s;
    for (const Row& row : rows_) {
        const float ry = ly + row.top - scroll_;
        if (ry + row.height < ly || ry > ly + listHeight_) continue;
        const bool hot = row.day == hotDay_ && row.month == hotMonth_;
        if (hot || (row.day == selected_ && row.month == month_)) {
            context->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(side.left + 9 * s, ry, side.right, ry + row.height),
                                  6 * s, 6 * s),
                color(palette.link, hot ? 0.13F : 0.20F));
        }
        for (const DWRITE_TEXT_RANGE& range : row.holidays) {
            row.layout->SetDrawingEffect(holidayInk.Get(), range);
        }
        text(row.date, dateLabel.Get(),
             D2D1::RectF(side.right - dateWidth, ry + 1 * s, side.right - 2 * s, ry + 21 * s),
             color(row.holidays.empty() ? palette.occasion : palette.holiday));
        context->DrawTextLayout({side.left + 10 * s, ry + 2 * s}, row.layout.Get(),
                                color(palette.occasion));
    }
    context->PopLayer();

    if (MaxScroll() > 0 && (listHover_ || barHover_ || dragging_)) {
        const bool wide = barHover_ || dragging_;
        const float w = (wide ? 7.0F : 3.0F) * s;
        const float thumb = ThumbHeight();
        const float thumbY = ly + (listHeight_ - thumb) * scroll_ / MaxScroll();
        context->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(side.left, thumbY, side.left + w, thumbY + thumb), w / 2,
                              w / 2),
            color(palette.muted, wide ? 0.75F : 0.45F));
    }
}

void MonthPanel::QueryChanged() {
    scroll_ = 0;
    hotDay_ = 0;
    if (!query_.empty()) service_.RequestYear(today_.year);
}

void MonthPanel::Char(wchar_t ch, HWND window) {
    if (!focused_) return;
    if (ch == 27) {
        if (query_.empty()) focused_ = false;
        query_.clear();
    } else if (ch == 8) {
        if (!query_.empty()) query_.pop_back();
    } else if (ch == 127) {
        query_.clear();
    } else if (ch == 22 && OpenClipboard(window)) {
        const HANDLE data = GetClipboardData(CF_UNICODETEXT);
        const auto* clip = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
        if (clip != nullptr) {
            std::wstring paste = clip;
            GlobalUnlock(data);
            query_ += paste.substr(0, paste.find_first_of(L"\r\n\t"));
            query_ = query_.substr(0, 30);
        }
        CloseClipboard();
    } else if (ch >= 32 && query_.size() < 30) {
        query_.push_back(ch);
    } else {
        return;
    }
    caretOn_ = true;
    QueryChanged();
}

void MonthPanel::Select(int month, int day) {
    month_ = month;
    selected_ = day;
    revealDay_ = day;
}

void MonthPanel::Reveal(int day) {
    const float fade = kFadeDip * scale_;
    for (const Row& row : rows_) {
        if (row.day != day || row.month != month_) continue;
        if (row.top - fade < scroll_) {
            scroll_ = row.top - fade;
        } else if (row.top + row.height + fade > scroll_ + listHeight_) {
            scroll_ = row.top + row.height + fade - listHeight_;
        }
        scroll_ = std::clamp(scroll_, 0.0F, MaxScroll());
    }
}

void MonthPanel::DragTo(float y) {
    const float travel = listHeight_ - ThumbHeight();
    if (travel <= 0) return;
    scroll_ = std::clamp((y - grab_ - listScreenTop_) / travel, 0.0F, 1.0F) * MaxScroll();
}

bool MonthPanel::BeginDrag(POINT point) {
    if (MaxScroll() <= 0 || !PtInRect(&bar_, point)) return false;
    const float thumb = ThumbHeight();
    const float thumbTop = listScreenTop_ + (listHeight_ - thumb) * scroll_ / MaxScroll();
    const float y = static_cast<float>(point.y);
    grab_ = (y >= thumbTop && y <= thumbTop + thumb) ? y - thumbTop : thumb / 2;
    dragging_ = true;
    DragTo(y);
    return true;
}

bool MonthPanel::MouseMove(POINT point) {
    if (dragging_) {
        DragTo(static_cast<float>(point.y));
        return true;
    }
    int day = 0;
    int month = 0;
    bool fromGrid = false;
    const bool bar = PtInRect(&bar_, point);
    const bool list = PtInRect(&list_, point);
    const int nav = PtInRect(&prev_, point) ? -1 : PtInRect(&next_, point) ? 1
                    : PtInRect(&todayRect_, point) ? 2
                    : PtInRect(&eventsRect_, point) ? 3 : 0;
    const bool zone = PtInRect(&navZone_, point) != FALSE;
    for (const auto& entry : dayRects_) {
        if (PtInRect(&entry.first, point)) {
            day = entry.second;
            month = month_;
            fromGrid = true;
        }
    }
    if (list && !bar) {
        const float y = point.y - listScreenTop_ + scroll_;
        for (const Row& row : rows_) {
            if (y >= row.top && y < row.top + row.height) {
                day = row.day;
                month = row.month;
            }
        }
    }
    if (day == hotDay_ && month == hotMonth_ && nav == hotNav_ && bar == barHover_ &&
        list == listHover_ && zone == navZoneHover_) {
        return false;
    }
    if (fromGrid && day != hotDay_ && query_.empty()) Reveal(day);
    hotDay_ = day;
    hotMonth_ = month;
    hotNav_ = nav;
    barHover_ = bar;
    listHover_ = list;
    navZoneHover_ = zone;
    return true;
}

bool MonthPanel::OverButton(POINT point) const {
    if (PtInRect(&list_, point)) return hotDay_ != 0;
    return (navZoneHover_ && (PtInRect(&prev_, point) || PtInRect(&next_, point))) ||
           PtInRect(&todayRect_, point) || PtInRect(&eventsRect_, point) ||
           PtInRect(&clear_, point);
}

int MonthPanel::ClickTarget(POINT point) const {
    if (!Ready()) return 0;
    if (PtInRect(&clear_, point)) return 4;
    if (PtInRect(&search_, point)) return 5;
    if (PtInRect(&todayRect_, point)) return 6;
    if (PtInRect(&eventsRect_, point)) return 7;
    if (month_ > 1 && PtInRect(&prev_, point)) return 2;
    if (month_ < 12 && PtInRect(&next_, point)) return 3;
    if (PtInRect(&list_, point)) {
        for (size_t i = 0; i < rows_.size(); ++i) {
            const float ry = listScreenTop_ + rows_[i].top - scroll_;
            if (point.y >= ry && point.y < ry + rows_[i].height) {
                return 100 + static_cast<int>(i);
            }
        }
    }
    for (const auto& entry : dayRects_) {
        if (PtInRect(&entry.first, point)) return 8;
    }
    return 0;
}

bool MonthPanel::Click(POINT point) {
    const bool wasFocused = focused_;
    focused_ = PtInRect(&search_, point) != FALSE;
    if (PtInRect(&clear_, point)) {
        query_.clear();
        scroll_ = 0;
        revealDay_ = selected_;
        return true;
    }
    if (focused_) {
        service_.RequestYear(today_.year);
        return true;
    }
    if (PtInRect(&todayRect_, point)) {
        ShowCurrentMonth();
        return true;
    }
    if (PtInRect(&list_, point)) {
        const float y = point.y - listScreenTop_ + scroll_;
        for (const Row& row : rows_) {
            if (y >= row.top && y < row.top + row.height) {
                if (row.day == selected_ && row.month == month_) {
                    selected_ = revealDay_ = 0;
                } else {
                    Select(row.month, row.day);
                }
                return true;
            }
        }
    }
    for (const auto& entry : dayRects_) {
        if (PtInRect(&entry.first, point)) {
            if (entry.second == selected_) {
                selected_ = revealDay_ = 0;
            } else {
                Select(month_, entry.second);
                dayClicked_ = true;
            }
            return true;
        }
    }

    const int step = PtInRect(&prev_, point) ? -1 : PtInRect(&next_, point) ? 1 : 0;
    const int month = std::clamp(month_ + step, 1, 12);
    if (month == month_) return wasFocused;
    month_ = month;
    selected_ = 0;
    if (query_.empty()) scroll_ = 0;
    hotDay_ = 0;
    return true;
}

bool MonthPanel::Wheel(POINT point, int delta) {
    if (!PtInRect(&list_, point) && !PtInRect(&bar_, point)) return false;
    scroll_ = std::clamp(scroll_ - delta / 120.0F * 40 * scale_, 0.0F, MaxScroll());
    return true;
}

}
