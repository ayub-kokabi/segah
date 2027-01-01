#include "tooltip_window.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "d2d_paint.hpp"

namespace segah {
namespace {

constexpr wchar_t kTooltipClass[] = L"SegahTooltipWindow";

}

TooltipWindow::~TooltipWindow() {
    Destroy();
}

bool TooltipWindow::Create(GraphicsDevice& device, HINSTANCE instance) {
    return CreateCardWindow(kTooltipClass, WindowProc, device, instance,
                           WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                               WS_EX_NOACTIVATE,
                           nullptr);
}

void TooltipWindow::Destroy() {
    StopAnimationTimer();
    if (window_ != nullptr) {
        KillTimer(window_, kCaretTimerId);
    }
    DestroyCardWindow(kTooltipClass);
    hoveredDate_ = -1;
    dateSegments_.clear();
}

void TooltipWindow::StepHover() {
    bool settled = true;
    const auto step = [&](float& value, bool on) {
        value = Approach(value, on ? 1.0F : 0.0F);
        settled = settled && value == (on ? 1.0F : 0.0F);
    };
    for (int i = 0; i < 3; ++i) step(dateAnim_[i], hoveredDate_ == i);
    Refresh();
    if (settled) KillTimer(window_, kHoverTimerId);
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

void TooltipWindow::ToggleCalendar() {
    expanded_ = !expanded_;
    if (!expanded_) {
        month_.Blur();
        eventsExpanded_ = false;
        eventsExpand_ = 0.0F;
        month_.SetEventsOpen(false);
        if (window_ != nullptr) KillTimer(window_, kEventsTimerId);
    }
    if (expanded_ && expand_ == 0.0F) {
        month_.SetToday(lastContent_.jalali, lastContent_.holidaysOnly, lastContent_.showHijri);
        month_.ShowCurrentMonth();
    }
    if (expanded_) {
        SetTimer(window_, kMonthTimerId, 33, nullptr);
    } else if (window_ != nullptr) {
        KillTimer(window_, kCaretTimerId);
    }
    expandTick_ = GetTickCount64();
    SetTimer(window_, kExpandTimerId, 15, nullptr);
}

void TooltipWindow::TogglePrayer() {
    prayerExpanded_ = !prayerExpanded_;
    prayerExpandTick_ = GetTickCount64();
    SetTimer(window_, kPrayerTimerId, 15, nullptr);
}

void TooltipWindow::StepPrayerExpand() {
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    const ULONGLONG now = GetTickCount64();
    const float step = animate ? static_cast<float>(now - prayerExpandTick_) / 160.0F : 1.0F;
    prayerExpandTick_ = now;
    prayerExpand_ =
        std::clamp(prayerExpand_ + (prayerExpanded_ ? step : -step), 0.0F, 1.0F);
    if (prayerExpand_ == (prayerExpanded_ ? 1.0F : 0.0F)) {
        KillTimer(window_, kPrayerTimerId);
    }
    Refresh();
}

void TooltipWindow::ToggleEvents() {
    eventsExpanded_ = !eventsExpanded_;
    month_.SetEventsOpen(eventsExpanded_);
    eventsExpandTick_ = GetTickCount64();
    SetTimer(window_, kEventsTimerId, 15, nullptr);
}

void TooltipWindow::StepEventsExpand() {
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    const ULONGLONG now = GetTickCount64();
    const float step = animate ? static_cast<float>(now - eventsExpandTick_) / 180.0F : 1.0F;
    eventsExpandTick_ = now;
    eventsExpand_ = std::clamp(eventsExpand_ + (eventsExpanded_ ? step : -step), 0.0F, 1.0F);
    if (eventsExpand_ == (eventsExpanded_ ? 1.0F : 0.0F)) {
        KillTimer(window_, kEventsTimerId);
    }
    Refresh();
}

void TooltipWindow::StepExpand() {
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    const ULONGLONG now = GetTickCount64();
    const float step = animate ? static_cast<float>(now - expandTick_) / 240.0F : 1.0F;
    expandTick_ = now;
    expand_ = std::clamp(expand_ + (expanded_ ? step : -step), 0.0F, 1.0F);
    if (expand_ == (expanded_ ? 1.0F : 0.0F)) {
        KillTimer(window_, kExpandTimerId);
        if (!expanded_) KillTimer(window_, kMonthTimerId);
    }
    Refresh();
}

void TooltipWindow::ResetCalendar() {
    expand_ = expanded_ ? 1.0F : 0.0F;
    prayerExpand_ = prayerExpanded_ ? 1.0F : 0.0F;
    eventsExpanded_ = false;
    eventsExpand_ = 0.0F;
    month_.SetEventsOpen(false);
    prayerToggleRect_ = {};
    prayerTitleRect_ = {};
    pressTarget_ = 0;
    hotFooter_ = 0;
    menuOpen_ = false;
    menuHot_ = -1;
    month_.Reset();
    if (expanded_) {
        month_.SetToday(lastContent_.jalali, lastContent_.holidaysOnly, lastContent_.showHijri);
        month_.ShowCurrentMonth();
    }
    if (window_ != nullptr && GetCapture() == window_) {
        ReleaseCapture();
    }
    if (window_ != nullptr) {
        KillTimer(window_, kExpandTimerId);
        KillTimer(window_, kMonthTimerId);
        KillTimer(window_, kPrayerTimerId);
        KillTimer(window_, kEventsTimerId);
        KillTimer(window_, kCaretTimerId);
        if (expanded_) {
            SetTimer(window_, kMonthTimerId, 33, nullptr);
        }
    }
}

bool TooltipWindow::Show(const PopoverContent& content, const RECT& clock, const RECT& monitor,
                         UINT dpi) {
    if (window_ == nullptr) {
        return false;
    }
    lastContent_ = content;
    lastClock_ = clock;
    lastMonitor_ = monitor;
    lastDpi_ = dpi;
    hoveredDate_ = -1;
    for (float& value : dateAnim_) value = 0.0F;
    ResetCalendar();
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
    if (window_ == nullptr || !motion_.IsVisible()) {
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
    if ((pinned_ || SearchFocused()) && motion_.IsVisible()) {
        return;
    }
    if (!motion_.IsVisible() || motion_.phase() == CardMotion::Phase::Hiding) {
        return;
    }
    hoveredDate_ = -1;
    motion_.BeginHide(motion_.alpha(), slideDistance_, above_ ? 1 : -1);
    ResetCalendar();
    StartAnimationTimer();
}

void TooltipWindow::HideNow() {
    ResetCalendar();
    StopAnimationTimer();
    StopEffectTimer();
    hoveredDate_ = -1;
    blinkStart_ = 0;
    blinkOn_ = false;
    motion_.HideNow();
    if (window_ != nullptr) {
        ShowWindow(window_, SW_HIDE);
    }
}

void TooltipWindow::EffectTick() {
    const ULONGLONG now = GetTickCount64();
    bool active = false;
    if (blinkStart_ != 0) {
        if (now - blinkStart_ < kBlinkDurationMs) {
            active = true;
            const bool on = ((now - blinkStart_) / 350) % 2 == 0;
            if (on != blinkOn_) {
                blinkOn_ = on;
                Refresh();
            }
        } else {
            blinkStart_ = 0;
            blinkOn_ = false;
            Refresh();
        }
    }
    if (!active) {
        StopEffectTimer();
    }
}

void TooltipWindow::StartEffectTimer() {
    if (window_ == nullptr) {
        return;
    }
    KillTimer(window_, kEffectTimerId);
    SetTimer(window_, kEffectTimerId, 100, nullptr);
}

void TooltipWindow::StopEffectTimer() {
    if (window_ != nullptr) {
        KillTimer(window_, kEffectTimerId);
    }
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

}
