#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "calendar_service.hpp"
#include "card_motion.hpp"
#include "composition_surface.hpp"
#include "graphics_device.hpp"
#include "native_calendar.hpp"

namespace segah {

// A compact milky-white popover that opens with the weekday name (red on
// holidays, with a small "امروز تعطیل است" note below it), followed by the
// Jalali, Gregorian and Hijri dates and the day's events, and closes with an
// About row. A small top button switches into an interactive full-month Jalali
// date picker backed by live time.ir year data, with distinct holiday badges,
// live mouseover 3-calendar preview (Shamsi, Miladi, Qamari), clickable days
// showing occasions below, and a return button back to the default daily view.
class TooltipWindow {
public:
    TooltipWindow() = default;
    ~TooltipWindow();

    TooltipWindow(const TooltipWindow&) = delete;
    TooltipWindow& operator=(const TooltipWindow&) = delete;

    bool Create(GraphicsDevice& device, HINSTANCE instance);
    void Destroy();

    bool Show(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    bool Update(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    void Hide();
    // Takes the card off the screen at once, with no closing animation, for the
    // moments when another window has to take over immediately.
    void HideNow();
    bool IsVisible() const { return motion_.IsVisible(); }
    bool IsCalendarMode() const { return calendarMode_; }
    // True while calendar mode is active or briefly after an internal button click
    // that resized the card, so polling does not dismiss the card mid-interaction.
    bool ShouldKeepOpen() const;
    void RefreshCalendar() { Refresh(); }
    // Puts the open card back at the top of the topmost band if another window
    // has slipped above it.
    void EnsureTopMost();

    // True while the popover itself is under the point, so the caller can keep
    // it open while the pointer travels from the clock to one of the links. A
    // positive tolerance also accepts points up to that many pixels outside the
    // card, so a near miss does not close it.
    bool ContainsPoint(POINT point, int tolerance = 0) const;

    // Invoked when the popover's About row is clicked.
    void SetAboutHandler(std::function<void()> handler) { aboutHandler_ = std::move(handler); }

    // Supplies full-year time.ir data (and triggers background fetch if needed).
    void SetYearDataProvider(std::function<YearCalendarData(int)> provider) {
        yearDataProvider_ = std::move(provider);
    }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool Render(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    void Refresh();
    int HitTestLink(POINT clientPoint) const;
    int HitTestDay(POINT clientPoint) const;
    void ClearHoverStates();
    void StepMonth(int delta);
    void HandleMouseMove(POINT screenPoint);
    void HandleClick(POINT screenPoint);
    void Animate();
    void StartAnimationTimer();
    void StopAnimationTimer();

    HWND window_ = nullptr;
    GraphicsDevice* device_ = nullptr;
    HINSTANCE instance_ = nullptr;
    bool classRegistered_ = false;
    CompositionSurface surface_;
    CardMotion motion_;

    int targetX_ = 0;
    int targetY_ = 0;
    int slideDistance_ = 6;
    bool above_ = true;

    int bodyLeft_ = 0;
    int bodyTop_ = 0;
    int bodyWidth_ = 0;
    int bodyHeight_ = 0;
    int arrowWidth_ = 0;
    int arrowHeight_ = 0;
    int arrowCenter_ = 0;
    float radius_ = 14.0F;
    float scale_ = 1.0F;

    enum class CalendarView {
        Days,
        Months,
        Years,
    };

    // Full-month / month / year date picker state.
    bool calendarMode_ = false;
    CalendarView calendarView_ = CalendarView::Days;
    int viewYear_ = 0;
    int viewMonth_ = 0;
    int yearPageStart_ = 1400;
    Date selectedJalali_{};
    ULONGLONG keepOpenUntilTick_ = 0;

    // Interactive buttons in client coordinates.
    RECT toggleModeRect_{};
    RECT todayBtnRect_{};
    RECT prevMonthRect_{};
    RECT nextMonthRect_{};
    RECT navTitleRect_{};
    bool hoveredToggleMode_ = false;
    bool hoveredTodayBtn_ = false;
    bool hoveredPrevMonth_ = false;
    bool hoveredNextMonth_ = false;
    bool hoveredNavTitle_ = false;

    struct DayCellHit {
        RECT rect{};
        int day = 0;  // day (1..31), month (1..12), or year depending on calendarView_
    };
    std::vector<DayCellHit> dayCells_;
    int hoveredDay_ = -1;

    // One clickable event row of the rendered card, in client coordinates.
    // url is empty when the occasion has no page of its own, in which case a
    // click searches its text on Google.
    struct LinkHit {
        RECT rect{};
        std::wstring url;
        std::wstring text;
    };
    std::vector<LinkHit> links_;
    int hoveredLink_ = -1;

    // The clickable "درباره سه‌گاه" row at the bottom of the card.
    RECT aboutRect_{};
    bool hoveredAbout_ = false;
    std::function<void()> aboutHandler_;
    std::function<YearCalendarData(int)> yearDataProvider_;

    PopoverContent lastContent_;
    RECT lastClock_{};
    RECT lastMonitor_{};
    UINT lastDpi_ = 96;
};

}  // namespace segah
