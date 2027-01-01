#include "tooltip_window.hpp"

#include <windowsx.h>
#include <shellapi.h>

#include <algorithm>

#include "window_proc.hpp"

namespace segah {

void TooltipWindow::HandleMouseMove(POINT screenPoint) {
    POINT point = screenPoint;
    const bool haveClient = window_ != nullptr && ScreenToClient(window_, &point) != FALSE;
    int overDate = -1;
    if (haveClient) {
        for (size_t index = 0; index < dateSegments_.size(); ++index) {
            if (PtInRect(&dateSegments_[index].rect, point) != FALSE) {
                overDate = static_cast<int>(index);
                break;
            }
        }
    }
    if (overDate != hoveredDate_) {
        hoveredDate_ = overDate;
        SetTimer(window_, kHoverTimerId, 15, nullptr);
    }

    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    if (!haveClient) return;
    const int footer = PtInRect(&notesRect_, point) ? 2
                       : PtInRect(&installRect_, point) ? 3
                       : PtInRect(&openRect_, point) ? 4
                       : PtInRect(&pinRect_, point) ? 5
                       : PtInRect(&menuRect_, point) ? 6
                       : PtInRect(&prayerToggleRect_, point) ? 7 : 0;
    if (menuOpen_) {
        int hot = -1;
        for (int i = 0; i < 3; ++i) {
            if (PtInRect(&menuRows_[i], point)) hot = i;
        }
        if (hot != menuHot_) {
            menuHot_ = hot;
            Refresh();
        }
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return;
    }
    const bool monthChanged = expanded_ && month_.MouseMove(point);
    if (footer != hotFooter_ || monthChanged) {
        hotFooter_ = footer;
        Refresh();
    }
    if (footer != 0 || PtInRect(&prayerTitleRect_, point) ||
        (expanded_ && month_.OverButton(point))) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
    }
    if (expanded_ && month_.OverSearch(point)) {
        SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
    }
}

int TooltipWindow::ClickTargetAt(POINT point) const {
    if (menuOpen_) {
        for (int i = 0; i < 3; ++i) {
            if (PtInRect(&menuRows_[i], point)) return 100 + i;
        }
        return 200;
    }
    if (PtInRect(&menuRect_, point)) return 1;
    if (PtInRect(&openRect_, point)) return 2;
    if (PtInRect(&pinRect_, point)) return 3;
    if (PtInRect(&notesRect_, point)) return 5;
    if (PtInRect(&installRect_, point)) return 6;
    if (PtInRect(&prayerTitleRect_, point)) return 7;
    if (PtInRect(&prayerToggleRect_, point)) return 8;
    if (expanded_) {
        const int monthTarget = month_.ClickTarget(point);
        if (monthTarget != 0) return 1000 + monthTarget;
    }
    return 0;
}

void TooltipWindow::HandleClick(POINT screenPoint) {
    if (window_ == nullptr) {
        return;
    }
    POINT point = screenPoint;
    if (ScreenToClient(window_, &point) == FALSE) {
        return;
    }
    if (menuOpen_) {

        for (int i = 0; i < 3; ++i) {
            if (PtInRect(&menuRows_[i], point)) {
                menuOpen_ = false;
                if (menuHandler_) menuHandler_(i);
                return;
            }
        }
        menuOpen_ = false;
        menuHot_ = -1;
        Refresh();
        return;
    }
    if (PtInRect(&menuRect_, point)) {
        menuOpen_ = true;
        menuHot_ = -1;
        Refresh();
        return;
    }
    if (PtInRect(&openRect_, point)) {
        ToggleCalendar();
        return;
    }
    if (PtInRect(&pinRect_, point)) {
        pinned_ = !pinned_;
        Refresh();
        return;
    }
    if (PtInRect(&notesRect_, point)) {
        ShellExecuteW(nullptr, L"open", update_.notesUrl.c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
        return;
    }
    if (PtInRect(&installRect_, point)) {
        if (updateHandler_) updateHandler_();
        return;
    }
    if (PtInRect(&prayerTitleRect_, point)) {
        if (prayerExpanded_) {
            prayerExpanded_ = false;
            prayerExpandTick_ = GetTickCount64();
            SetTimer(window_, kPrayerTimerId, 15, nullptr);
        }
        return;
    }
    if (PtInRect(&prayerToggleRect_, point)) {
        TogglePrayer();
        return;
    }
    if (expanded_ && month_.ClickTarget(point) == 7) {
        ToggleEvents();
        return;
    }
    if (expanded_ && month_.Click(point)) {
        if (month_.DayClicked() && !eventsExpanded_) {
            ToggleEvents();
        }
        if (month_.Focused()) {
            SetForegroundWindow(window_);
            SetFocus(window_);
            KillTimer(window_, kCaretTimerId);
            SetTimer(window_, kCaretTimerId, 530, nullptr);
        }
        SetTimer(window_, kMonthTimerId, 33, nullptr);
        Refresh();
        return;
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
    rect = {rect.left + bodyLeft_, rect.top + bodyTop_ - (above_ ? 0 : arrowHeight_),
            rect.left + bodyLeft_ + bodyWidth_,
            rect.top + bodyTop_ + bodyHeight_ + (above_ ? arrowHeight_ : 0)};

    if (tolerance > 0) {
        InflateRect(&rect, tolerance, tolerance);
    }
    return PtInRect(&rect, point) != FALSE;
}

bool TooltipWindow::ContainsHoverPoint(POINT point, int tolerance) const {
    if (window_ == nullptr || !motion_.IsVisible()) {
        return false;
    }
    RECT rect{};
    if (GetWindowRect(window_, &rect) == 0) {
        return false;
    }
    LONG bottom = rect.top + bodyTop_ + bodyHeight_;
    if (above_) {
        bottom += arrowHeight_;
        bottom = std::max(bottom, lastClock_.bottom);
    } else {
        bottom += arrowHeight_;
    }
    rect = {rect.left + bodyLeft_, rect.top + bodyTop_ - (above_ ? 0 : arrowHeight_),
            rect.left + bodyLeft_ + bodyWidth_, bottom};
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
        case WM_MOUSEWHEEL: {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(window, &point);
            if (expanded_ && month_.Wheel(point, GET_WHEEL_DELTA_WPARAM(wParam))) {
                month_.MouseMove(point);
                Refresh();
            }
            return 0;
        }
        case WM_CHAR:
            if (expanded_ && month_.Focused()) {
                month_.Char(static_cast<wchar_t>(wParam), window);
                Refresh();
            }
            return 0;
        case WM_KILLFOCUS:
            if (month_.Focused()) {
                KillTimer(window, kCaretTimerId);
                month_.Blur();
                Refresh();
            }
            return 0;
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
            POINT local = point;
            if (ScreenToClient(window, &local) != FALSE) {
                if (expanded_ && month_.BeginDrag(local)) {
                    SetCapture(window);
                    Refresh();
                    return 0;
                }
                pressTarget_ = ClickTargetAt(local);
                if (pressTarget_ != 0) {
                    SetCapture(window);
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (month_.Dragging()) {
                month_.EndDrag();
                ReleaseCapture();
                Refresh();
                return 0;
            }
            const int pressed = pressTarget_;
            pressTarget_ = 0;
            if (GetCapture() == window) {
                ReleaseCapture();
            }
            if (pressed == 0) {
                return 0;
            }
            POINT point{};
            GetCursorPos(&point);
            POINT local = point;
            if (ScreenToClient(window, &local) == FALSE) {
                return 0;
            }
            if (ClickTargetAt(local) == pressed) {
                HandleClick(point);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            month_.EndDrag();
            pressTarget_ = 0;
            return 0;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            return 0;
        case WM_MOUSELEAVE:
            hotFooter_ = 0;
            if (!month_.Dragging()) {
                month_.ClearHover();
            }
            Refresh();
            if (hoveredDate_ >= 0) {
                hoveredDate_ = -1;
                SetTimer(window, kHoverTimerId, 15, nullptr);
            }
            return 0;
        case WM_SETCURSOR:
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        case WM_TIMER:
            if (wParam == kExpandTimerId) {
                StepExpand();
                return 0;
            }
            if (wParam == kPrayerTimerId) {
                StepPrayerExpand();
                return 0;
            }
            if (wParam == kEventsTimerId) {
                StepEventsExpand();
                return 0;
            }
            if (wParam == kMonthTimerId) {
                if (month_.Version() != monthVersion_ || month_.Animating()) {
                    monthVersion_ = month_.Version();
                    Refresh();
                }
                return 0;
            }
            if (wParam == kCaretTimerId) {
                month_.ToggleCaret();
                Refresh();
                return 0;
            }
            if (wParam == kHoverTimerId) { StepHover(); return 0; }
            if (wParam == kAnimationTimerId) {
                Animate();
                return 0;
            }
            if (wParam == kEffectTimerId) {
                EffectTick();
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

}
