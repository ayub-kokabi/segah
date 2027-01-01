#pragma once

#include <windows.h>

#include <string>
#include <utility>
#include <vector>

#include "graphics_device.hpp"
#include "icon_cache.hpp"
#include "month_service.hpp"
#include "ui_theme.hpp"

namespace segah {

class MonthPanel {
public:
    void SetToday(const Date& today, bool holidaysOnly, bool showHijri = false);
    void SetEventsOpen(bool open) { eventsOpen_ = open; }
    void ShowCurrentMonth();
    void ClearHover();
    void Reset();

    int Measure(GraphicsDevice& device, float width, float sideWidth, float maxHeight,
                float scale);
    void Draw(GraphicsDevice& device, ID2D1DeviceContext* context, IconCache& icons,
              const UiPalette& palette, float left, float top, const D2D1_RECT_F& side);
    bool MouseMove(POINT point);
    bool Click(POINT point);
    bool Wheel(POINT point, int delta);
    bool BeginDrag(POINT point);
    void EndDrag() { dragging_ = false; }
    bool Dragging() const { return dragging_; }
    bool OverButton(POINT point) const;
    bool OverSearch(POINT point) const { return PtInRect(&search_, point) != FALSE; }
    int ClickTarget(POINT point) const;

    bool Focused() const { return focused_; }
    void Blur() {
        focused_ = false;
        caretOn_ = true;
    }
    void ToggleCaret() { caretOn_ = !caretOn_; }
    bool DayClicked() {
        const bool clicked = dayClicked_;
        dayClicked_ = false;
        return clicked;
    }
    void Char(wchar_t ch, HWND window);
    bool Animating() const {
        return focused_ || navFade_ > 0.001F ||
               (navZoneHover_ && navFade_ < 0.999F);
    }
    unsigned Version() const { return service_.Version(); }

private:
    struct Row {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        std::vector<DWRITE_TEXT_RANGE> holidays;
        std::wstring date;
        int month = 0;
        int day = 0;
        float top = 0;
        float height = 0;
    };

    void BuildRows(GraphicsDevice& device, float width);
    bool Ready() const { return today_.year > 0 && month_ >= 1 && month_ <= 12; }
    void QueryChanged();
    void Select(int month, int day);
    void Reveal(int day);
    void DragTo(float y);
    float MaxScroll() const;
    float ThumbHeight() const;

    MonthService service_;
    MonthData data_;
    std::vector<Row> rows_;
    std::vector<std::pair<RECT, int>> dayRects_;
    std::wstring query_;
    Date today_{};
    bool holidaysOnly_ = false;
    bool showHijri_ = false;
    bool eventsOpen_ = false;
    bool listHover_ = false;
    bool barHover_ = false;
    bool dragging_ = false;
    bool focused_ = false;
    bool caretOn_ = true;
    bool dayClicked_ = false;
    bool rowsValid_ = false;
    int rowsYear_ = 0;
    int rowsMonth_ = 0;
    std::wstring rowsQuery_;
    float rowsSideWidth_ = -1.0F;
    float rowsScale_ = 0.0F;
    bool rowsHolidaysOnly_ = false;
    bool rowsShowHijri_ = false;
    unsigned rowsVersion_ = 0;
    int month_ = 0;
    int selected_ = 0;
    int revealDay_ = 0;
    int hotDay_ = 0;
    int hotMonth_ = 0;
    int hotNav_ = 0;

    bool navZoneHover_ = false;
    float navFade_ = 0.0F;
    ULONGLONG navFadeTick_ = 0;
    RECT navZone_{};
    float scale_ = 1, width_ = 0, cell_ = 0, gridHeight_ = 0, listHeight_ = 0,
          contentHeight_ = 0, scroll_ = 0, listScreenTop_ = 0, grab_ = 0;
    RECT prev_{}, next_{}, todayRect_{}, eventsRect_{}, list_{}, bar_{}, search_{}, clear_{};
};

}
