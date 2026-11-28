#include "clock_app.hpp"

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string>

#include "app_messages.hpp"
#include "resource_ids.hpp"
#include "settings_window.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kMessageWindowClass[] = L"SegahMessageWindow";

bool SameOccasions(const std::vector<Occasion>& a, const std::vector<Occasion>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t index = 0; index < a.size(); ++index) {
        if (a[index].text != b[index].text || a[index].url != b[index].url ||
            a[index].holiday != b[index].holiday) {
            return false;
        }
    }
    return true;
}

bool SameContent(const PopoverContent& a, const PopoverContent& b) {
    return a.hasHijri == b.hasHijri && a.holiday == b.holiday && a.holidayKnown == b.holidayKnown &&
           a.fromApi == b.fromApi && SameOccasions(a.occasions, b.occasions) &&
           a.jalali.year == b.jalali.year && a.jalali.month == b.jalali.month &&
           a.jalali.day == b.jalali.day && a.gregorian.year == b.gregorian.year &&
           a.gregorian.month == b.gregorian.month && a.gregorian.day == b.gregorian.day &&
           a.hijri.year == b.hijri.year && a.hijri.month == b.hijri.month &&
           a.hijri.day == b.hijri.day && a.jalaliMonthName == b.jalaliMonthName &&
           a.gregorianMonthName == b.gregorianMonthName && a.hijriMonthName == b.hijriMonthName &&
           a.weekday == b.weekday;
}

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

bool SameSnapshot(const CalendarSnapshot& a, const CalendarSnapshot& b) {
    return a.valid == b.valid && SameDate(a.jalali, b.jalali) &&
           SameDate(a.gregorian, b.gregorian) && SameDate(a.hijri, b.hijri) &&
           a.jalaliMonthName == b.jalaliMonthName && a.hijriMonthName == b.hijriMonthName &&
           a.holiday == b.holiday && SameOccasions(a.occasions, b.occasions);
}

bool IsNativeTooltipClass(const wchar_t* className) {
    static const wchar_t* const kTooltipClasses[] = {
        L"tooltips_class32",
        L"XamlExplorerHostIslandWindow",
        L"Xaml_WindowedPopupClass",
        L"Windows.UI.Core.CoreWindow",
        L"Microsoft.UI.Content.DesktopChildSiteBridge",
        L"DirectUIHWND",
    };
    return std::any_of(std::begin(kTooltipClasses), std::end(kTooltipClasses),
                       [&](const wchar_t* candidate) { return wcscmp(className, candidate) == 0; });
}

struct TooltipEnumContext {
    RECT zone{};
    RECT clock{};
};

BOOL CALLBACK HideNativeTooltipProc(HWND window, LPARAM lParam) {
    auto const* context = reinterpret_cast<TooltipEnumContext*>(lParam);
    if (context == nullptr || (IsWindowVisible(window) == 0)) {
        return TRUE;
    }
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId == GetCurrentProcessId()) {
        return TRUE;
    }
    wchar_t className[64]{};
    if (GetClassNameW(window, className, static_cast<int>(std::size(className))) == 0) {
        return TRUE;
    }
    if (!IsNativeTooltipClass(className)) {
        return TRUE;
    }
    RECT rect{};
    if (GetWindowRect(window, &rect) == 0) {
        return TRUE;
    }
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0 || width > 480 || height > 200) {
        return TRUE;
    }
    // Never hide a window that substantially covers the clock button itself;
    // that window is the clock host, not its transient tooltip.
    RECT overlap{};
    if (IntersectRect(&overlap, &rect, &context->clock) != 0) {
        const long long overlapArea =
            static_cast<long long>(overlap.right - overlap.left) * (overlap.bottom - overlap.top);
        const long long clockArea =
            static_cast<long long>(context->clock.right - context->clock.left) *
            (context->clock.bottom - context->clock.top);
        if (clockArea > 0 && overlapArea * 4 >= clockArea) {
            return TRUE;
        }
    }
    RECT intersection{};
    if (IntersectRect(&intersection, &rect, &context->zone) != 0) {
        ShowWindow(window, SW_HIDE);
    }
    return TRUE;
}

}  // namespace

ClockApp* ClockApp::mouseHookOwner_ = nullptr;

ClockApp::ClockApp(HINSTANCE instance) : instance_(instance) {}

ClockApp::~ClockApp() {
    Shutdown();
}

bool ClockApp::Initialize() {
    if (instance_ == nullptr) {
        return false;
    }

    icon_ = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    if (icon_ == nullptr) {
        icon_ = LoadIconW(nullptr, IDI_APPLICATION);
    }
    if (icon_ == nullptr) {
        return false;
    }

    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");

    settings_ = LoadSettings();
    if (!CreateMessageWindow()) {
        return false;
    }
    if (!graphics_.Initialize(instance_)) {
        return false;
    }
    graphics_.SetFontFamily(settings_.fontFamily == L"Segoe UI" ? L"Segoe UI"
                                                               : graphics_.EmbeddedFamilyName());
    if (!tooltip_.Create(graphics_, instance_)) {
        return false;
    }
    tooltip_.SetSettings(settings_);

    // Respect the user's remembered preference. The setup program writes the
    // value only when it is missing, so an upgrade never turns it back on.
    SetStartupEntry(settings_.startAtLogon);

    locator_.Start();
    calendar_.Start();
    calendar_.RequestToday();
    AddTrayIcon();

    // Every click is checked at once against the cards, so a click on any other
    // window closes them immediately instead of waiting for the pointer to
    // wander away on its own. A failure here only loses that shortcut.
    mouseHookOwner_ = this;
    mouseHook_ = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, instance_, 0);

    pollTimerId_ = SetTimer(window_, kPollTimerId, kPollIntervalMs, nullptr);
    return pollTimerId_ != 0;
}

bool ClockApp::CreateMessageWindow() {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance_;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kMessageWindowClass;

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    // A 1x1 window gives the tray menu a real foreground owner. It is moved
    // completely off screen and is never shown to the user.
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, kMessageWindowClass, L"Segah",
                              WS_POPUP, -32000, -32000, 1, 1, nullptr, nullptr, instance_, this);
    if (window_ == nullptr) {
        return false;
    }
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    return true;
}

int ClockApp::Run() {
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    Shutdown();
    return static_cast<int>(message.wParam);
}

void ClockApp::Shutdown() {
    if (shuttingDown_) {
        return;
    }
    shuttingDown_ = true;

    if (mouseHook_ != nullptr) {
        UnhookWindowsHookEx(mouseHook_);
        mouseHook_ = nullptr;
    }
    if (mouseHookOwner_ == this) {
        mouseHookOwner_ = nullptr;
    }

    if (pollTimerId_ != 0 && window_ != nullptr) {
        KillTimer(window_, kPollTimerId);
        pollTimerId_ = 0;
    }

    tooltip_.Destroy();
    graphics_.Shutdown();
    calendar_.Stop();
    locator_.Stop();
    tray_.Remove();

    if (window_ != nullptr) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    UnregisterClassW(kMessageWindowClass, instance_);
}

LRESULT CALLBACK ClockApp::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    return WindowProcDispatch<ClockApp>(window, message, wParam, lParam, &ClockApp::HandleMessage);
}

LRESULT ClockApp::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kPollTimerId) {
                OnPoll();
                return 0;
            }
            break;
        case kTrayCallbackMessage:
            OnTrayEvent(lParam);
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case kTraySettingsCommand:
                    ShowSettings();
                    break;
                case kTrayExitCommand:
                    Shutdown();
                    break;
                default:
                    break;
            }
            return 0;
        case WM_CLOSE:
            Shutdown();
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam != 0) {
                Shutdown();
            }
            return 0;
        case WM_SETTINGCHANGE:
            if (lParam != 0 &&
                wcscmp(reinterpret_cast<const wchar_t*>(lParam), L"ImmersiveColorSet") == 0) {
                tooltip_.HideNow();
                hasShownContent_ = false;
            }
            ResetHover();
            return 0;
        case WM_TIMECHANGE:
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            ResetHover();
            return 0;
        case WM_POWERBROADCAST:
            if (wParam == PBT_APMSUSPEND) {
                ResetHover();
            }
            return TRUE;
        default:
            break;
    }

    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_) {
        AddTrayIcon();
        ResetHover();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

const ClockPlacement& ClockApp::PreferredPlacement() const {
    if (placement_.valid) {
        return placement_;
    }
    for (const ClockPlacement& candidate : placements_) {
        if (candidate.valid) {
            return candidate;
        }
    }
    return placement_;
}

void ClockApp::OnPoll() {
    if (shuttingDown_) {
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (!tray_.IsAdded() && now - lastTrayRetryTick_ >= kTrayRetryIntervalMs) {
        AddTrayIcon();
    }
    calendar_.RequestToday();

    // Keep the cards above every other window, including other topmost ones
    // that appear later (taskbar flyouts, notifications, full-screen apps).
    if (now - lastTopMostTick_ >= kTopMostReassertIntervalMs) {
        lastTopMostTick_ = now;
        tooltip_.EnsureTopMost();
    }

    placements_ = locator_.Placements();

    POINT cursor{};
    const bool haveCursor = GetCursorPos(&cursor) != FALSE;

    // The active placement is the taskbar whose clock sits under the cursor.
    // While the pointer is elsewhere (on the popover, say) the previous one is
    // kept as long as its taskbar still exists, so the card does not jump.
    bool foundUnderCursor = false;
    if (haveCursor) {
        for (const ClockPlacement& candidate : placements_) {
            if (!candidate.valid) {
                continue;
            }
            RECT hit = candidate.clock;
            InflateRect(&hit, 1, 1);
            if (PtInRect(&hit, cursor) != FALSE) {
                placement_ = candidate;
                foundUnderCursor = true;
                break;
            }
        }
    }
    if (!foundUnderCursor) {
        bool stillThere = false;
        for (const ClockPlacement& candidate : placements_) {
            if (candidate.taskbarWindow == placement_.taskbarWindow && candidate.valid) {
                placement_ = candidate;
                stillThere = true;
                break;
            }
        }
        if (!stillThere) {
            placement_ = {};
            for (const ClockPlacement& candidate : placements_) {
                if (candidate.valid) {
                    placement_ = candidate;
                    break;
                }
            }
        }
    }

    RefreshPopoverContent(calendar_.Snapshot());

    // First run after install: keep the popover on screen until the user
    // clicks outside or moves onto the clock, where normal hover takes over.
    if (revealOnStart_ && haveCursor && placement_.valid && CursorOverClock(placement_, cursor)) {
        revealOnStart_ = false;
    }
    if (revealOnStart_) {
        if (placement_.valid && placement_.taskbarVisible) {
            if (!tooltip_.IsVisible()) {
                if (tooltip_.Show(popoverContent_, placement_.clock, placement_.monitor,
                                  placement_.dpi)) {
                    shownContent_ = popoverContent_;
                    hasShownContent_ = true;
                    hovering_ = true;
                }
            } else if (hasShownContent_ && !SameContent(shownContent_, popoverContent_) &&
                       tooltip_.Update(popoverContent_, placement_.clock, placement_.monitor,
                                       placement_.dpi)) {
                shownContent_ = popoverContent_;
            }
            return;
        }
    }

    if (!haveCursor || !placement_.valid || !placement_.taskbarVisible) {
        ResetHover();
        return;
    }

    const PopoverContent& content = popoverContent_;
    const bool overClock = CursorOverClock(placement_, cursor);
    // The card only survives while the pointer is on the clock or on the card
    // itself. Moving away from the clock onto the empty part of the taskbar
    // must close it at once instead of keeping a wide, invisible hit zone.
    const bool overPopover = tooltip_.IsVisible() && tooltip_.ContainsPoint(cursor);
    if (!overClock && !overPopover) {
        clickSuppressed_ = false;
        ResetHover();
        return;
    }

    // A click on the clock belongs to Windows: it opens the calendar flyout.
    // Do not immediately cover that flyout with our own popover. Wait until
    // the pointer actually leaves the clock before offering the popover again.
    if (overClock) {
        if (GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0 ||
            GetAsyncKeyState(VK_MBUTTON) < 0) {
            clickSuppressed_ = true;
            ResetHover();
            return;
        }
        if (clickSuppressed_) {
            ResetHover();
            return;
        }
    }

    SuppressNativeClockTooltip(placement_);
    if (!TaskbarIsUnderClock(placement_)) {
        ResetHover();
        return;
    }

    if (hoverSinceTick_ == 0) {
        hoverSinceTick_ = now;
    }

    // A click on the date belongs to Windows, so a pointer that is only passing
    // over it should not open the card. Require a steady hover first; the user
    // chooses how long that is in the settings window.
    const ULONGLONG hoverDelay = static_cast<ULONGLONG>(settings_.hoverDelayMs);
    if (!tooltip_.IsVisible() && now - hoverSinceTick_ < hoverDelay) {
        return;
    }

    // Do not open the popover with the local fallback while the first API
    // answer of the day is still on its way: when it lands a moment later the
    // card would visibly grow by a row (the Hijri date). A short wait keeps
    // the card stable; if the request takes longer, show the fallback anyway.
    if (!tooltip_.IsVisible() && !content.fromApi && calendar_.IsPending() &&
        now - hoverSinceTick_ < kPopoverDataWaitMs) {
        return;
    }

    if (!hovering_) {
        hovering_ = true;
        if (!tooltip_.IsVisible() &&
            tooltip_.Show(content, placement_.clock, placement_.monitor, placement_.dpi)) {
            shownContent_ = content;
            hasShownContent_ = true;
        }
        return;
    }

    if (!tooltip_.IsVisible()) {
        if (tooltip_.Show(content, placement_.clock, placement_.monitor, placement_.dpi)) {
            shownContent_ = content;
            hasShownContent_ = true;
        }
        return;
    }

    if (hasShownContent_ && !SameContent(shownContent_, content) &&
        tooltip_.Update(content, placement_.clock, placement_.monitor, placement_.dpi)) {
        shownContent_ = content;
    }
}

void ClockApp::RefreshPopoverContent(const CalendarSnapshot& snapshot) {
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    const Date today{
        static_cast<int>(localTime.wYear),
        static_cast<int>(localTime.wMonth),
        static_cast<int>(localTime.wDay),
    };
    if (contentDayValid_ && SameDate(contentDay_, today) &&
        SameSnapshot(contentSnapshot_, snapshot)) {
        return;
    }
    popoverContent_ = MakePopoverContent(snapshot);
    contentSnapshot_ = snapshot;
    contentDay_ = today;
    contentDayValid_ = true;
}

void ClockApp::SuppressNativeClockTooltip(const ClockPlacement& placement) {
    TooltipEnumContext context;
    context.zone = placement.clock;
    context.clock = placement.clock;
    context.zone.left -= 24;
    context.zone.right += 24;
    context.zone.top -= 120;
    context.zone.bottom += 6;
    EnumWindows(HideNativeTooltipProc, reinterpret_cast<LPARAM>(&context));
}

void ClockApp::ResetHover() {
    hoverSinceTick_ = 0;
    hovering_ = false;
    hasShownContent_ = false;
    tooltip_.Hide();
}

LRESULT CALLBACK ClockApp::MouseHookProc(int code, WPARAM wParam, LPARAM lParam) {
    ClockApp* const self = mouseHookOwner_;
    if (code == HC_ACTION && self != nullptr &&
        (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN || wParam == WM_MBUTTONDOWN ||
         wParam == WM_XBUTTONDOWN)) {
        const auto* const info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (info != nullptr) {
            self->DismissForOutsideClick(info->pt);
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

// A click outside the card closes it at once: the popover leaves the screen
// without its closing animation, so the window that was just clicked is never
// left with a lingering topmost card in front of it. A click inside the card
// belongs to it, so its links keep working.
void ClockApp::DismissForOutsideClick(POINT screenPoint) {
    if (shuttingDown_) {
        return;
    }
    if (!tooltip_.IsVisible()) {
        return;
    }
    if (tooltip_.ContainsPoint(screenPoint)) {
        return;
    }
    tooltip_.HideNow();
    revealOnStart_ = false;
    ResetHover();
}

bool ClockApp::CursorOverClock(const ClockPlacement& placement, POINT cursor) {
    RECT hit = placement.clock;
    InflateRect(&hit, 1, 1);
    return PtInRect(&hit, cursor) != FALSE;
}

bool ClockApp::TaskbarIsUnderClock(const ClockPlacement& placement) {
    if (placement.taskbarWindow == nullptr) {
        return false;
    }
    const POINT center{
        (placement.clock.left + placement.clock.right) / 2,
        (placement.clock.top + placement.clock.bottom) / 2,
    };
    HWND hit = WindowFromPoint(center);
    if (hit == nullptr) {
        return false;
    }
    wchar_t className[64]{};
    if ((GetClassNameW(hit, className, static_cast<int>(std::size(className))) > 0) &&
        (IsNativeTooltipClass(className) || wcscmp(className, L"SegahTooltipWindow") == 0)) {
        return true;
    }

    return GetAncestor(hit, GA_ROOT) == placement.taskbarWindow;
}

void ClockApp::OnTrayEvent(LPARAM lParam) {
    if (shuttingDown_) {
        return;
    }
    const UINT event = LOWORD(lParam);
    if (event == WM_CONTEXTMENU || event == NIN_SELECT || event == NIN_KEYSELECT) {
        ShowTrayMenu();
    }
}

void ClockApp::AddTrayIcon() {
    lastTrayRetryTick_ = GetTickCount64();
    if (tray_.IsAdded() || window_ == nullptr || icon_ == nullptr) {
        return;
    }
    tray_.Add(window_, icon_, L"سه‌گاه");
}

void ClockApp::ShowTrayMenu() {
    if (menuOpen_ || shuttingDown_ || window_ == nullptr) {
        return;
    }
    menuOpen_ = true;
    ResetHover();

    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        menuOpen_ = false;
        return;
    }
    AppendMenuW(menu, MF_STRING, kTraySettingsCommand, L"تنظیمات…");
    AppendMenuW(menu, MF_STRING | (StartupEntryEnabled() ? MF_CHECKED : MF_UNCHECKED),
                kTrayStartupCommand, L"اجرای خودکار همراه با ویندوز");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayExitCommand, L"خروج");

    POINT cursor{};
    GetCursorPos(&cursor);
    HWND previous = GetForegroundWindow();
    SetForegroundWindow(window_);
    const UINT command =
        static_cast<UINT>(TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                         cursor.x, cursor.y, 0, window_, nullptr));
    DestroyMenu(menu);
    PostMessageW(window_, WM_NULL, 0, 0);
    if (previous != nullptr && previous != window_ && (IsWindow(previous) != 0)) {
        SetForegroundWindow(previous);
    }

    menuOpen_ = false;
    if (command == kTrayStartupCommand) {
        settings_.startAtLogon = !StartupEntryEnabled();
        SaveSettings(settings_);
    } else if (command == kTraySettingsCommand) {
        ShowSettings();
    } else if (command == kTrayExitCommand) {
        Shutdown();
    }
}

void ClockApp::ShowSettings() {
    if (shuttingDown_ || window_ == nullptr) {
        return;
    }
    ResetHover();
    tooltip_.HideNow();
    hasShownContent_ = false;

    AppSettings updated;
    if (!ShowSettingsDialog(window_, instance_, settings_, updated,
                            graphics_.EmbeddedFamilyName())) {
        return;
    }
    settings_ = updated;
    SaveSettings(settings_);
    graphics_.SetFontFamily(settings_.fontFamily == L"Segoe UI" ? L"Segoe UI"
                                                               : graphics_.EmbeddedFamilyName());
    tooltip_.SetSettings(settings_);
    ResetHover();
}

}  // namespace segah