#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "card_window.hpp"
#include "month_panel.hpp"
#include "native_calendar.hpp"
#include "updater.hpp"

namespace segah {

class TooltipWindow : public CardWindow {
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

    void HideNow();
    bool IsVisible() const { return motion_.IsVisible(); }

    bool ContainsPoint(POINT point, int tolerance = 0) const;
    bool ContainsHoverPoint(POINT point, int tolerance = 0) const;
    bool SearchFocused() const { return expanded_ && month_.Focused(); }

    void SetPalette(const UiPalette& palette) {
        palette_ = palette;
        if (motion_.IsVisible()) {
            Refresh();
        }
    }

    void NotifyPrayerAlert() {
        blinkStart_ = GetTickCount64();
        blinkOn_ = true;
        StartEffectTimer();
    }

    void NotifyUpdateAlert() {
        updateAlert_ = true;
        blinkStart_ = GetTickCount64();
        blinkOn_ = true;
        StartEffectTimer();
        if (motion_.IsVisible()) {
            Refresh();
        }
    }

    void SetMenuHandler(std::function<void(int)> handler) { menuHandler_ = std::move(handler); }

    bool MenuOpen() const { return menuOpen_; }

    void HideMenu() {
        if (menuOpen_) {
            menuOpen_ = false;
            Refresh();
        }
    }

    bool PinWanted() const { return pinned_; }
    void ClearPin() { pinned_ = false; }

    bool UpdateContent(const PopoverContent& content) {
        return Update(content, lastClock_, lastMonitor_, lastDpi_);
    }

    bool IsExpanded() const {
        return (expanded_ || prayerExpanded_) && motion_.IsVisible();
    }
    void SetUpdateHandler(std::function<void()> handler) { updateHandler_ = std::move(handler); }
    void SetUpdate(const UpdateStatus& update) {
        if (update.state == update_.state && update.version == update_.version &&
            update.progress == update_.progress) {
            return;
        }
        update_ = update;
        Refresh();
    }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool Render(const PopoverContent& content, const RECT& clock, const RECT& monitor, UINT dpi);
    void Refresh();
    void StepHover();
    void HandleMouseMove(POINT screenPoint);
    void HandleClick(POINT screenPoint);
    int ClickTargetAt(POINT point) const;
    void Animate();
    void EffectTick();
    void StartAnimationTimer();
    void StopAnimationTimer();
    void StartEffectTimer();
    void StopEffectTimer();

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

    struct DateSegmentHit {
        RECT rect{};
        std::wstring tip;
    };
    std::vector<DateSegmentHit> dateSegments_;
    int hoveredDate_ = -1;

    float dateAnim_[3]{};
    static constexpr UINT_PTR kAnimationTimerId = 1;
    static constexpr UINT_PTR kHoverTimerId = 3;

    ULONGLONG blinkStart_ = 0;
    bool blinkOn_ = false;
    static constexpr ULONGLONG kBlinkDurationMs = 5000;
    static constexpr UINT_PTR kEffectTimerId = 2;

    PopoverContent lastContent_;
    RECT lastClock_{};
    RECT lastMonitor_{};
    UINT lastDpi_ = 96;

    void ToggleCalendar();
    void TogglePrayer();
    void ToggleEvents();
    void StepExpand();
    void StepPrayerExpand();
    void StepEventsExpand();
    void ResetCalendar();

    MonthPanel month_;
    bool expanded_ = false;
    float expand_ = 0.0F;
    ULONGLONG expandTick_ = 0;
    unsigned monthVersion_ = 0;
    static constexpr UINT_PTR kExpandTimerId = 4;
    static constexpr UINT_PTR kMonthTimerId = 5;
    static constexpr UINT_PTR kPrayerTimerId = 6;
    static constexpr UINT_PTR kEventsTimerId = 7;
    static constexpr UINT_PTR kCaretTimerId = 8;

    bool eventsExpanded_ = false;
    float eventsExpand_ = 0.0F;
    ULONGLONG eventsExpandTick_ = 0;

    bool prayerExpanded_ = false;
    float prayerExpand_ = 0.0F;
    ULONGLONG prayerExpandTick_ = 0;
    RECT prayerToggleRect_{};
    RECT prayerTitleRect_{};

    UpdateStatus update_;
    bool updateAlert_ = false;
    std::function<void()> updateHandler_;
    RECT notesRect_{};
    RECT installRect_{};
    int hotFooter_ = 0;
    int pressTarget_ = 0;
    bool pinned_ = false;
    RECT openRect_{};
    RECT pinRect_{};
    RECT menuRect_{};
    std::function<void(int)> menuHandler_;

    bool menuOpen_ = false;
    int menuHot_ = -1;
    RECT menuRows_[3]{};
};

}
