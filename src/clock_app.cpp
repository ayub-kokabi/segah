#include "clock_app.hpp"

#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "app_info.hpp"
#include "app_messages.hpp"
#include "jalali.hpp"
#include "log.hpp"
#include "offline_db.hpp"
#include "resource_ids.hpp"
#include "ui_theme.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kMessageWindowClass[] = L"SegahMessageWindow";
constexpr ULONGLONG kIconSettleMs = 700;

bool SameOccasions(const std::vector<Occasion>& a, const std::vector<Occasion>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t index = 0; index < a.size(); ++index) {
        if (a[index].text != b[index].text || a[index].holiday != b[index].holiday) {
            return false;
        }
    }
    return true;
}

bool SameContent(const PopoverContent& a, const PopoverContent& b) {
    return a.hasHijri == b.hasHijri && a.showHijri == b.showHijri && a.holiday == b.holiday &&
           a.hasData == b.hasData && SameOccasions(a.occasions, b.occasions) &&
           a.jalali.year == b.jalali.year && a.jalali.month == b.jalali.month &&
           a.jalali.day == b.jalali.day && a.gregorian.year == b.gregorian.year &&
           a.gregorian.month == b.gregorian.month && a.gregorian.day == b.gregorian.day &&
           a.hijri.year == b.hijri.year && a.hijri.month == b.hijri.month &&
           a.hijri.day == b.hijri.day && a.jalaliMonthName == b.jalaliMonthName &&
           a.gregorianMonthName == b.gregorianMonthName && a.hijriMonthName == b.hijriMonthName &&
           a.weekday == b.weekday && a.prayer.visible == b.prayer.visible &&
           a.prayer.alert == b.prayer.alert && a.prayer.text == b.prayer.text &&
           a.prayerTimes.valid == b.prayerTimes.valid &&
           a.prayerTimes.fajr == b.prayerTimes.fajr &&
           a.prayerTimes.sunrise == b.prayerTimes.sunrise &&
           a.prayerTimes.dhuhr == b.prayerTimes.dhuhr &&
           a.prayerTimes.sunset == b.prayerTimes.sunset &&
           a.prayerTimes.maghrib == b.prayerTimes.maghrib &&
           a.prayerTimes.midnight == b.prayerTimes.midnight && a.prayerCity == b.prayerCity;
}

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

bool SameSnapshot(const CalendarSnapshot& a, const CalendarSnapshot& b) {
    return a.valid == b.valid && SameDate(a.jalali, b.jalali) &&
           SameDate(a.gregorian, b.gregorian) && SameDate(a.hijri, b.hijri) &&
           a.holiday == b.holiday && SameOccasions(a.occasions, b.occasions);
}

bool IsNativeTooltipClass(const wchar_t* className) {
    static const wchar_t* const kTooltipClasses[] = {
        L"tooltips_class32",
        L"ClockTooltipWindow",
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

bool GetTrayIconRect(HWND owner, RECT& rect) {
    if (owner == nullptr) {
        return false;
    }
    NOTIFYICONIDENTIFIER id{};
    id.cbSize = sizeof(id);
    id.hWnd = owner;
    id.uID = 1;
    return SUCCEEDED(Shell_NotifyIconGetRect(&id, &rect));
}

bool IsPointOnTrayIcon(HWND owner, POINT point) {
    RECT rect{};
    return GetTrayIconRect(owner, rect) && PtInRect(&rect, point) != FALSE;
}

bool IsFullscreenActive() {
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (FAILED(SHQueryUserNotificationState(&state))) {
        return false;
    }
    return state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN ||
           state == QUNS_PRESENTATION_MODE;
}

bool WindowIsCloaked(HWND window) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
           cloaked != 0;
}

bool WindowIsTransparent(HWND window) {
    const LONG_PTR exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TRANSPARENT) != 0) {
        return true;
    }
    if ((exStyle & WS_EX_LAYERED) != 0) {
        COLORREF key = 0;
        BYTE alpha = 255;
        DWORD flags = 0;
        if (GetLayeredWindowAttributes(window, &key, &alpha, &flags) != 0 &&
            (flags & LWA_ALPHA) != 0 && alpha == 0) {
            return true;
        }
    }
    return false;
}

bool WindowCoversPointOpaquely(HWND window, const POINT& point) {
    if (IsWindowVisible(window) == 0 || WindowIsCloaked(window) || WindowIsTransparent(window)) {
        return false;
    }
    RECT rect{};
    if (GetWindowRect(window, &rect) == 0) {
        return false;
    }
    return PtInRect(&rect, point) != FALSE;
}

void DeleteStagedInstallers() {
    wchar_t temp[MAX_PATH * 2]{};
    const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(temp)), temp);
    if (length == 0 || length >= std::size(temp)) {
        return;
    }
    const std::wstring dir(temp, length);
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((dir + L"segah-setup-*.exe").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        DeleteFileW((dir + data.cFileName).c_str());
    } while (FindNextFileW(find, &data) != FALSE);
    FindClose(find);
}

Date LocalToday() {
    SYSTEMTIME local{};
    GetLocalTime(&local);
    return {static_cast<int>(local.wYear), static_cast<int>(local.wMonth),
            static_cast<int>(local.wDay)};
}

constexpr const wchar_t* kPrayerNames[6] = {
    L"اذان صبح",    L"طلوع خورشید", L"اذان ظهر",
    L"غروب خورشید", L"اذان مغرب",   L"نیمه‌شب شرعی",
};

std::wstring FormatPrayerClock(int minutes) {
    wchar_t buffer[8]{};
    swprintf(buffer, std::size(buffer), L"%d:%02d", minutes / 60, minutes % 60);
    return buffer;
}

std::wstring FormatPrayerCountdown(int minutesLeft, int prayerIndex, int prayerTime) {
    const int hours = minutesLeft / 60;
    const int rest = minutesLeft % 60;
    std::wstring text;
    if (hours > 0) text = std::to_wstring(hours) + L" ساعت";
    if (hours > 0 && rest > 0) text += L" و ";
    if (rest > 0 || hours == 0) text += std::to_wstring(rest) + L" دقیقه";
    text += L" تا ";
    text += kPrayerNames[prayerIndex];
    text += L" (" + FormatPrayerClock(prayerTime) + L")";
    return ToPersianDigits(text);
}

}

ClockApp* ClockApp::mouseHookOwner_ = nullptr;

ClockApp::ClockApp(HINSTANCE instance) : instance_(instance) {}

ClockApp::~ClockApp() {
    Shutdown();
}

bool ClockApp::Initialize() {
    if (instance_ == nullptr) {
        return false;
    }

    sqlite3* const db = OpenOfflineDb();
    if (db == nullptr) {
        log::NotifyError(
            L"فایل دادهٔ db.sqlite در کنار برنامه یافت نشد.\n"
            L"برنامه بدون دادهٔ تقویم اجرا نمی‌شود.");
        return false;
    }
    sqlite3_close(db);
    DeleteStagedInstallers();

    const int iconCx = GetSystemMetrics(SM_CXSMICON);
    const int iconCy = GetSystemMetrics(SM_CYSMICON);
    iconLight_ = static_cast<HICON>(LoadImageW(
        instance_, MAKEINTRESOURCEW(IDI_APP_ICON_LIGHT), IMAGE_ICON, iconCx, iconCy, LR_SHARED));
    iconDark_ = static_cast<HICON>(LoadImageW(
        instance_, MAKEINTRESOURCEW(IDI_APP_ICON_DARK), IMAGE_ICON, iconCx, iconCy, LR_SHARED));
    if (iconLight_ == nullptr || iconDark_ == nullptr) {
        const HICON fallback = LoadIconW(nullptr, IDI_APPLICATION);
        if (iconLight_ == nullptr) {
            iconLight_ = fallback;
        }
        if (iconDark_ == nullptr) {
            iconDark_ = fallback;
        }
    }
    if (iconLight_ == nullptr || iconDark_ == nullptr) {
        log::Error(L"app: failed to load icon (error %lu)", GetLastError());
        return false;
    }

    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");

    if (!CreateMessageWindow()) {
        log::Error(L"app: failed to create message window (error %lu)", GetLastError());
        return false;
    }
    if (!graphics_.Initialize(instance_)) {
        log::Error(L"app: graphics initialization failed");
        return false;
    }
    settingsStore_.Load(settings_);
    if (settings_.cityName.empty()) {
        settings_.cityName = kDefaultCityName;
    }
    if (!CreateGraphicsWindows()) {
        return false;
    }

    ApplyStartupEntry(settings_.startAtLogon);

    controller_.RequestStartupAnnouncement();
    PrimePrayerTimes();
    ResolveAndApplyTheme();
    locator_.Start();
    calendar_.RequestToday();
    calendar_.RequestCities();
    RefreshPopoverContent(calendar_.Snapshot());
    UpdatePrayerState();
    AddTrayIcon();

    pollTimerId_ = SetTimer(window_, kPollTimerId, kPollIntervalIdleMs, nullptr);
    if (pollTimerId_ == 0) {
        log::Error(L"app: SetTimer failed (error %lu)", GetLastError());
    }
    UpdateHooks();
    return pollTimerId_ != 0;
}

bool ClockApp::CreateGraphicsWindows() {
    if (!tooltip_.Create(graphics_, instance_)) {
        log::Error(L"app: tooltip window creation failed");
        return false;
    }
    tooltip_.SetUpdateHandler([this] { updater_.Install(); });
    tooltip_.SetMenuHandler([this](int index) {
        PostMessageW(window_, WM_COMMAND,
                     index == 0 ? kTraySettingsCommand
                                : index == 1 ? kTrayAboutCommand : kTrayExitCommand,
                     0);
    });
    if (!about_.Create(graphics_, instance_)) {
        log::Error(L"app: about window creation failed");
        return false;
    }
    about_.SetBackHandler([this] {
        if (aboutReturnToPopover_) {
            aboutReturnToPopover_ = false;
            BeginReturnGrace();
        }
    });
    if (!settingsWindow_.Create(graphics_, instance_)) {
        log::Error(L"app: settings window creation failed");
        return false;
    }
    settingsWindow_.SetBackHandler([this] {
        if (aboutReturnToPopover_) {
            aboutReturnToPopover_ = false;
            BeginReturnGrace();
        }
    });
    settingsWindow_.SetChangedHandler([this](const AppSettings& changed) {
        settings_ = changed;
        settingsStore_.Save(settings_);
        ++settingsVersion_;
        ApplySettingsChange();
    });
    if (!trayMenu_.Create(graphics_, instance_)) {
        log::Error(L"app: tray menu creation failed");
        return false;
    }
    return true;
}

void ClockApp::ApplyThemeToWindows() {
    const UiPalette& palette = PaletteFor(themeId_);
    tooltip_.SetPalette(palette);
    about_.SetPalette(palette);
    about_.SetAppIcon(themeId_ == ThemeId::Dark ? IconId::AppDark : IconId::AppLight);
    settingsWindow_.SetPalette(palette);
    trayMenu_.SetPalette(palette);
}

void ClockApp::RecoverGraphics() {
    if (shuttingDown_) {
        return;
    }
    log::Error(L"app: graphics device lost; recreating windows");
    ResetHover();
    tooltip_.Destroy();
    about_.Destroy();
    settingsWindow_.Destroy();
    trayMenu_.Destroy();
    graphics_.Shutdown();
    if (!graphics_.Initialize(instance_)) {
        log::Error(L"app: graphics reinitialization failed");
        return;
    }
    if (!CreateGraphicsWindows()) {
        log::Error(L"app: window recreation failed");
        return;
    }
    ApplyThemeToWindows();
    settingsWindow_.SetSettings(settings_);
    settingsWindow_.SetCities(calendar_.Cities());
    citiesPushed_ = true;
    hasShownContent_ = false;
    shownContent_ = {};
    controller_.ResetHover();
}

void ClockApp::UpdateHooks() {
    if (shuttingDown_ || instance_ == nullptr) {
        return;
    }
    RECT cardRect{};
    const bool cardOpen = about_.ScreenRect(cardRect) || settingsWindow_.ScreenRect(cardRect);
    const bool needMouse = tooltip_.IsVisible() || cardOpen || trayMenu_.IsVisible();
    if (needMouse && mouseHook_ == nullptr) {
        mouseHookOwner_ = this;
        mouseHook_ = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, instance_, 0);
    } else if (!needMouse && mouseHook_ != nullptr) {
        UnhookWindowsHookEx(mouseHook_);
        mouseHook_ = nullptr;
    }
}

void ClockApp::UpdatePollTimer() {
    if (window_ == nullptr || pollTimerId_ == 0 || shuttingDown_) {
        return;
    }
    RECT cardRect{};
    const bool cardOpen = about_.ScreenRect(cardRect) || settingsWindow_.ScreenRect(cardRect);
    const bool active = tooltip_.IsVisible() || trayMenu_.IsVisible() || cardOpen ||
                        controller_.AnnouncementActive() || controller_.StartupPending() ||
                        controller_.GraceActive() || controller_.Hovering() ||
                        hoverSinceTick_ != 0;
    if (active == pollActive_) {
        return;
    }
    pollActive_ = active;
    SetTimer(window_, kPollTimerId, active ? kPollIntervalActiveMs : kPollIntervalIdleMs,
             nullptr);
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
    about_.Destroy();
    settingsWindow_.Destroy();
    trayMenu_.Destroy();
    graphics_.Shutdown();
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
                case kTrayAboutCommand:
                    ShowAbout();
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
        case WM_DWMCOLORIZATIONCOLORCHANGED:
        case WM_THEMECHANGED:
        case WM_SYSCOLORCHANGE:
            SyncTrayIcon();
            return 0;
        case WM_TIMECHANGE:
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_DPICHANGED:
            SyncTrayIcon();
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
    if (graphics_.DeviceLost()) {
        RecoverGraphics();
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (!tray_.IsAdded() && now - lastTrayRetryTick_ >= kTrayRetryIntervalMs) {
        AddTrayIcon();
    }
    if (now - lastIconCheckTick_ >= 2000) {
        lastIconCheckTick_ = now;
        SyncTrayIcon();
    }
    calendar_.RequestToday();

    if (now - lastTopMostTick_ >= kTopMostReassertIntervalMs) {
        lastTopMostTick_ = now;
        tooltip_.EnsureTopMost();
        about_.EnsureTopMost();
        settingsWindow_.EnsureTopMost();
    }

    placements_ = locator_.Placements();

    POINT cursor{};
    const bool haveCursor = GetCursorPos(&cursor) != FALSE;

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
    ResolveAndApplyTheme();
    UpdatePrayerState();

    updater_.Tick();
    const UpdateStatus update = updater_.Status();
    tooltip_.SetUpdate(update);
    if (update.state == UpdateState::Ready && updater_.Apply()) {
        Shutdown();
        return;
    }
    if (update.state != UpdateState::Available) {
        updateAnnounced_ = false;
    } else if (!updateAnnounced_ && !controller_.AnnouncementActive() && placement_.valid &&
               placement_.taskbarVisible) {
        updateAnnounced_ = true;
        controller_.Announce(GetTickCount64() + 5000);
        if (!tooltip_.IsVisible()) {
            if (tooltip_.Show(popoverContent_, placement_.clock, placement_.monitor,
                              placement_.dpi)) {
                shownContent_ = popoverContent_;
                hasShownContent_ = true;
            }
        } else {
            if (tooltip_.UpdateContent(popoverContent_)) {
                shownContent_ = popoverContent_;
            }
        }
        tooltip_.NotifyUpdateAlert();
    }

    if (!citiesPushed_) {
        std::vector<CityInfo> cities = calendar_.Cities();
        if (!cities.empty()) {
            citiesPushed_ = true;
            settingsWindow_.SetCities(std::move(cities));
        }
    }

    PopoverController::Input in;
    in.now = now;
    in.haveCursor = haveCursor;
    in.taskbarValid = placement_.valid;
    in.taskbarVisible = placement_.taskbarVisible;
    in.fullscreen = IsFullscreenActive();
    in.trayMenuVisible = trayMenu_.IsVisible();
    RECT cardRect{};
    in.cardWindowVisible = about_.ScreenRect(cardRect) || settingsWindow_.ScreenRect(cardRect);
    in.tooltipVisible = tooltip_.IsVisible();
    in.expanded = tooltip_.IsExpanded();
    in.menuOpen = tooltip_.MenuOpen();
    in.pinned = tooltip_.PinWanted();
    in.searchFocused = tooltip_.SearchFocused();

    const int dpi = placement_.dpi != 0 ? static_cast<int>(placement_.dpi) : 96;
    const int proximity = std::max(10, ((34 * dpi) + 48) / 96);
    const auto nearRect = [proximity](RECT rect, POINT point) {
        InflateRect(&rect, proximity, proximity);
        return PtInRect(&rect, point) != FALSE;
    };
    const bool overClock =
        haveCursor && placement_.valid && CursorOverClock(placement_, cursor);
    in.overClock = overClock;
    in.overPopover = haveCursor && tooltip_.IsVisible() &&
                     tooltip_.ContainsHoverPoint(cursor, proximity);
    RECT aboutRect{};
    in.nearAbout = haveCursor && about_.ScreenRect(aboutRect) && nearRect(aboutRect, cursor);
    in.taskbarUnderClock =
        overClock ? TaskbarIsUnderClock(placement_) : true;
    in.clockButtonDown = overClock && (GetAsyncKeyState(VK_LBUTTON) < 0 ||
                                       GetAsyncKeyState(VK_RBUTTON) < 0 ||
                                       GetAsyncKeyState(VK_MBUTTON) < 0);
    if (overClock) {
        SuppressNativeClockTooltip(placement_);
    }
    if (overClock && !in.tooltipVisible) {
        if (hoverSinceTick_ == 0) {
            hoverSinceTick_ = now;
        }
        in.hoverDelayElapsed = now - hoverSinceTick_ >= kPopoverHoverDelayMs;
    } else if (!overClock) {
        hoverSinceTick_ = 0;
    }

    const PopoverController::Output out = controller_.Tick(in);
    switch (out.command) {
        case PopoverController::Command::Show:
            if (!tooltip_.IsVisible()) {
                if (placement_.valid &&
                    tooltip_.Show(popoverContent_, placement_.clock, placement_.monitor,
                                  placement_.dpi)) {
                    shownContent_ = popoverContent_;
                    hasShownContent_ = true;
                } else {
                    controller_.NotifyShowFailed();
                }
            } else if (out.updateContent ||
                       (hasShownContent_ && !SameContent(shownContent_, popoverContent_))) {
                if (tooltip_.UpdateContent(popoverContent_)) {
                    shownContent_ = popoverContent_;
                }
            }
            break;
        case PopoverController::Command::Hide:
            tooltip_.Hide();
            break;
        case PopoverController::Command::HideNow:
            tooltip_.HideNow();
            hoverSinceTick_ = 0;
            hasShownContent_ = false;
            break;
        case PopoverController::Command::None:
            break;
    }

    UpdateHooks();
    UpdatePollTimer();
}

void ClockApp::RefreshPopoverContent(const CalendarSnapshot& snapshot) {
    const Date today = LocalToday();
    if (contentDayValid_ && SameDate(contentDay_, today) &&
        SameSnapshot(contentSnapshot_, snapshot) && contentSettingsVersion_ == settingsVersion_) {
        return;
    }
    const PrayerAnnouncement prayer = popoverContent_.prayer;
    const PrayerTimes prayerTimes = popoverContent_.prayerTimes;
    popoverContent_ = MakePopoverContent(snapshot);
    popoverContent_.holidaysOnly = settings_.holidaysOnly;
    popoverContent_.showHijri = settings_.showHijri;
    popoverContent_.prayerCity =
        settings_.cityName.empty() ? kDefaultCityName : settings_.cityName;
    popoverContent_.prayer = prayer;
    popoverContent_.prayerTimes = prayerTimes;
    if (settings_.holidaysOnly) {
        auto& occasions = popoverContent_.occasions;
        occasions.erase(std::remove_if(occasions.begin(), occasions.end(),
                                       [](const Occasion& occasion) { return !occasion.holiday; }),
                        occasions.end());
    }
    contentSnapshot_ = snapshot;
    contentDay_ = today;
    contentDayValid_ = true;
    contentSettingsVersion_ = settingsVersion_;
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

void ClockApp::BeginReturnGrace() {
    controller_.BeginReturnGrace(GetTickCount64());
}

void ClockApp::ResetHover() {
    hoverSinceTick_ = 0;
    controller_.ResetHover();
    if (tooltip_.MenuOpen()) {
        return;
    }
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

void ClockApp::DismissForOutsideClick(POINT screenPoint) {
    if (shuttingDown_) {
        return;
    }
    const bool popoverOpen = tooltip_.IsVisible();
    RECT aboutRect{};
    const bool aboutOpen = about_.ScreenRect(aboutRect);
    RECT settingsRect{};
    const bool settingsOpen = settingsWindow_.ScreenRect(settingsRect);
    const bool trayMenuOpen = trayMenu_.IsVisible();
    if (!popoverOpen && !aboutOpen && !settingsOpen && !trayMenuOpen) {
        return;
    }
    if (popoverOpen && !aboutOpen && !settingsOpen && !trayMenuOpen &&
        IsPointOnTrayIcon(window_, screenPoint)) {
        return;
    }

    if (popoverOpen && tooltip_.ContainsPoint(screenPoint)) {
        return;
    }
    if (aboutOpen && PtInRect(&aboutRect, screenPoint) != FALSE) {
        return;
    }
    if (settingsOpen && PtInRect(&settingsRect, screenPoint) != FALSE) {
        return;
    }
    if (trayMenuOpen && trayMenu_.ContainsPoint(screenPoint)) {
        return;
    }
    trayMenu_.Hide();
    tooltip_.HideMenu();
    if (!tooltip_.PinWanted() && !tooltip_.SearchFocused()) {
        tooltip_.HideNow();
    }
    about_.Hide();
    settingsWindow_.Hide();
    controller_.OnOutsideClick();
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
    const auto isShellClass = [](const wchar_t* className) {
        return IsNativeTooltipClass(className) || wcscmp(className, L"SegahTooltipWindow") == 0;
    };

    HWND hit = WindowFromPoint(center);
    if (hit == nullptr) {
        return false;
    }
    wchar_t hitClass[64]{};
    if ((GetClassNameW(hit, hitClass, static_cast<int>(std::size(hitClass))) > 0) &&
        isShellClass(hitClass)) {
        return true;
    }
    if (GetAncestor(hit, GA_ROOT) == placement.taskbarWindow) {
        return true;
    }

    DWORD taskbarProcess = 0;
    const DWORD taskbarThread = GetWindowThreadProcessId(placement.taskbarWindow, &taskbarProcess);
    if (taskbarThread == 0) {
        return false;
    }

    for (HWND window = GetTopWindow(nullptr); window != nullptr;
         window = GetWindow(window, GW_HWNDNEXT)) {
        if (!WindowCoversPointOpaquely(window, center)) {
            continue;
        }
        if (GetAncestor(window, GA_ROOT) == placement.taskbarWindow) {
            return true;
        }
        wchar_t className[64]{};
        if (GetClassNameW(window, className, static_cast<int>(std::size(className))) > 0 &&
            isShellClass(className)) {
            return true;
        }
        DWORD processId = 0;
        const DWORD threadId = GetWindowThreadProcessId(window, &processId);
        if (threadId == taskbarThread && wcscmp(className, L"Progman") != 0 &&
            wcscmp(className, L"WorkerW") != 0) {
            return true;
        }
        return false;
    }
    return false;
}

void ClockApp::OnTrayEvent(LPARAM lParam) {
    if (shuttingDown_) {
        return;
    }
    const UINT event = LOWORD(lParam);
    if (event == WM_CONTEXTMENU || event == NIN_KEYSELECT) {
        ShowTrayMenu();
    } else if (event == NIN_SELECT) {
        ShowPopoverFromTrayIcon();
    }
}

HICON ClockApp::TaskbarIcon() const {
    HICON lightBackgroundIcon = iconLight_ != nullptr ? iconLight_ : iconDark_;
    HICON darkBackgroundIcon = iconDark_ != nullptr ? iconDark_ : iconLight_;
    if (lightBackgroundIcon == nullptr) {
        return nullptr;
    }
    const bool useLightBackgroundIcon = SystemTaskbarIsLight();
    HICON preferred = useLightBackgroundIcon ? lightBackgroundIcon : darkBackgroundIcon;
    if (preferred == nullptr) {
        preferred = useLightBackgroundIcon ? darkBackgroundIcon : lightBackgroundIcon;
    }
    return preferred;
}

bool ClockApp::TrayIconSyncBlocked() const {
    if (trayMenu_.IsVisible() || tooltip_.IsVisible()) {
        return true;
    }
    RECT rect{};
    if (about_.ScreenRect(rect) || settingsWindow_.ScreenRect(rect)) {
        return true;
    }
    POINT cursor{};
    if (GetCursorPos(&cursor) == FALSE) {
        return false;
    }
    const UINT dpi = placement_.dpi != 0 ? placement_.dpi : GetDpiForWindow(window_);
    const int pad = std::max(6, MulDiv(10, static_cast<int>(dpi == 0 ? 96 : dpi), 96));
    if (GetTrayIconRect(window_, rect)) {
        InflateRect(&rect, pad, pad);
        if (PtInRect(&rect, cursor) != FALSE) {
            return true;
        }
    }
    if (placement_.valid) {
        rect = placement_.clock;
        InflateRect(&rect, pad, pad);
        if (PtInRect(&rect, cursor) != FALSE) {
            return true;
        }
    }
    return false;
}

void ClockApp::SyncTrayIcon() {
    if (TrayIconSyncBlocked()) {
        pendingIcon_ = nullptr;
        pendingIconSince_ = 0;
        return;
    }
    const HICON desired = TaskbarIcon();
    if (desired == nullptr) {
        return;
    }
    if (desired == trayIcon_) {
        pendingIcon_ = nullptr;
        pendingIconSince_ = 0;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (desired != pendingIcon_) {
        pendingIcon_ = desired;
        pendingIconSince_ = now;
        return;
    }
    if (now - pendingIconSince_ < kIconSettleMs) {
        return;
    }
    if (tray_.IsAdded() && tray_.SetIcon(desired)) {
        trayIcon_ = desired;
        pendingIcon_ = nullptr;
        pendingIconSince_ = 0;
    }
}

void ClockApp::AddTrayIcon() {
    lastTrayRetryTick_ = GetTickCount64();
    if (tray_.IsAdded() || window_ == nullptr) {
        return;
    }
    const HICON icon = TaskbarIcon();
    if (icon == nullptr) {
        return;
    }
    const std::wstring version = AppVersion();
    const std::wstring tooltip =
        version.empty() ? std::wstring(L"سه‌گاه")
                        : L"سه‌گاه - نسخهٔ " + ToPersianDigits(version);
    tray_.Add(window_, icon, tooltip);
    trayIcon_ = icon;
    pendingIcon_ = nullptr;
    pendingIconSince_ = 0;
}

void ClockApp::ShowPopoverFromTrayIcon() {
    if (shuttingDown_ || window_ == nullptr) {
        return;
    }
    if (tooltip_.IsVisible()) {
        trayMenu_.Hide();
        tooltip_.ClearPin();
        tooltip_.HideMenu();
        ResetHover();
        tooltip_.HideNow();
        controller_.Reset();
        hasShownContent_ = false;
        return;
    }
    RECT cardRect{};
    if (about_.ScreenRect(cardRect) || settingsWindow_.ScreenRect(cardRect)) {
        return;
    }
    trayMenu_.Hide();
    RECT anchor{};
    RECT monitor{};
    UINT dpi = 96;
    CardPlacement(anchor, monitor, dpi);
    controller_.Reset();
    if (tooltip_.Show(popoverContent_, anchor, monitor, dpi)) {
        shownContent_ = popoverContent_;
        hasShownContent_ = true;
        controller_.NotifyTrayShown();
    }
    UpdateHooks();
    UpdatePollTimer();
}

void ClockApp::ShowTrayMenu() {
    if (shuttingDown_ || window_ == nullptr) {
        return;
    }
    ResetHover();
    tooltip_.HideNow();
    about_.Hide();
    settingsWindow_.Hide();
    POINT cursor{};
    GetCursorPos(&cursor);
    trayMenu_.Show(window_, cursor);
}

void ClockApp::CardPlacement(RECT& anchor, RECT& monitor, UINT& dpi) {
    const ClockPlacement& placement = PreferredPlacement();
    anchor = placement.clock;
    monitor = placement.monitor;
    dpi = placement.dpi;
    if (placement.valid) {
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR handle = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (handle != nullptr && (GetMonitorInfoW(handle, &info) != 0)) {
        monitor = info.rcMonitor;
        anchor = RECT{
            info.rcWork.right - 200,
            info.rcWork.bottom - 40,
            info.rcWork.right,
            info.rcWork.bottom,
        };
    }
    dpi = GetDpiForSystem();
}

void ClockApp::ShowAbout() {
    if (shuttingDown_ || window_ == nullptr) {
        return;
    }
    aboutReturnToPopover_ = tooltip_.IsVisible();
    ResetHover();
    controller_.ResetHover();
    tooltip_.HideNow();

    RECT anchor{};
    RECT monitor{};
    UINT dpi = 96;
    CardPlacement(anchor, monitor, dpi);
    if (!about_.Show(window_, anchor, monitor, dpi)) {
        log::Error(L"app: about window failed to show");
    }
    UpdateHooks();
    UpdatePollTimer();
}

void ClockApp::ShowSettings() {
    if (shuttingDown_ || window_ == nullptr) {
        return;
    }
    aboutReturnToPopover_ = tooltip_.IsVisible();
    ResetHover();
    controller_.ResetHover();
    tooltip_.HideNow();

    RECT anchor{};
    RECT monitor{};
    UINT dpi = 96;
    CardPlacement(anchor, monitor, dpi);
    settingsWindow_.SetSettings(settings_);
    settingsWindow_.Show(window_, anchor, monitor, dpi);
    UpdateHooks();
    UpdatePollTimer();
}

void ClockApp::ApplySettingsChange() {
    lastThemeTick_ = 0;
    ResolveAndApplyTheme();
}

void ClockApp::ResolveAndApplyTheme() {
    const ULONGLONG now = GetTickCount64();
    if (now - lastThemeTick_ < 1000) {
        return;
    }
    lastThemeTick_ = now;

    ThemeId resolved = ThemeId::Light;
    switch (settings_.theme) {
        case ThemeMode::Light:
            resolved = ThemeId::Light;
            break;
        case ThemeMode::Dark:
            resolved = ThemeId::Dark;
            break;
        case ThemeMode::System:
            resolved = SystemThemeIsLight() ? ThemeId::Light : ThemeId::Dark;
            break;
        case ThemeMode::SunriseSunset: {
            const PrayerTimes times = calendar_.PrayerSnapshot();
            SYSTEMTIME local{};
            GetLocalTime(&local);
            const int nowMinutes = local.wHour * 60 + local.wMinute;
            if (times.valid && times.sunrise >= 0 && times.sunset >= 0 &&
                nowMinutes >= times.sunrise && nowMinutes < times.sunset) {
                resolved = ThemeId::Light;
            } else if (times.valid && times.sunrise >= 0 && times.sunset >= 0) {
                resolved = ThemeId::Dark;
            } else {
                resolved = SystemThemeIsLight() ? ThemeId::Light : ThemeId::Dark;
            }
            break;
        }
    }
    if (resolved == themeId_) {
        return;
    }
    themeId_ = resolved;
    ApplyThemeToWindows();
}

PrayerAnnouncement ClockApp::ComputePrayerRow() const {
    PrayerAnnouncement row{};
    if (!settings_.prayerTimes) {
        return row;
    }
    const PrayerTimes times = calendar_.PrayerSnapshot();
    if (!times.valid) {
        return row;
    }
    const int values[6] = {times.fajr,   times.sunrise, times.dhuhr,
                           times.sunset, times.maghrib, times.midnight};
    constexpr int kAnnounced[3] = {0, 2, 4};
    SYSTEMTIME local{};
    GetLocalTime(&local);
    const int nowMinutes = local.wHour * 60 + local.wMinute;
    int bestIndex = -1;
    for (int i : kAnnounced) {
        if (values[i] > nowMinutes && (bestIndex < 0 || values[i] < values[bestIndex])) {
            bestIndex = i;
        }
    }
    if (bestIndex < 0) {
        const PrayerTimes next = calendar_.PrayerNextSnapshot();
        if (!next.valid) {
            return row;
        }
        const int nextValues[6] = {next.fajr,   next.sunrise, next.dhuhr,
                                   next.sunset, next.maghrib, next.midnight};
        int nextIndex = -1;
        for (int i : kAnnounced) {
            if (nextValues[i] < 0) {
                continue;
            }
            if (nextIndex < 0 || nextValues[i] < nextValues[nextIndex]) {
                nextIndex = i;
            }
        }
        if (nextIndex < 0) {
            return row;
        }
        row.visible = true;
        row.icon = nextIndex;
        row.text = FormatPrayerCountdown((24 * 60 - nowMinutes) + nextValues[nextIndex],
                                         nextIndex, nextValues[nextIndex]);
        return row;
    }
    row.visible = true;
    row.icon = bestIndex;
    row.text = FormatPrayerCountdown(values[bestIndex] - nowMinutes, bestIndex, values[bestIndex]);
    return row;
}

void ClockApp::TriggerPrayerAnnouncement() {
    RECT cardRect{};
    if (about_.ScreenRect(cardRect) || settingsWindow_.ScreenRect(cardRect)) {
        return;
    }
    const PrayerTimes times = calendar_.PrayerSnapshot();
    if (!times.valid) {
        return;
    }
    const int values[6] = {times.fajr,   times.sunrise, times.dhuhr,
                           times.sunset, times.maghrib, times.midnight};
    SYSTEMTIME local{};
    GetLocalTime(&local);
    const long long nowSeconds =
        static_cast<long long>(local.wHour) * 3600 + local.wMinute * 60 + local.wSecond;
    const std::wstring city =
        settings_.cityName.empty() ? kDefaultCityName : settings_.cityName;

    const auto fire = [&](int index, bool advance) {
        std::wstring text;
        if (advance) {
            text = L"۲ دقیقه تا " + std::wstring(kPrayerNames[index]) + L" (" +
                   FormatPrayerClock(values[index]) + L")";
        } else {
            text = std::wstring(kPrayerNames[index]) + L" به وقت " + city;
        }
        popoverContent_.prayer = PrayerAnnouncement{true, true, ToPersianDigits(text), index};
        controller_.Announce(GetTickCount64() + 5000);
        if (tooltip_.IsVisible()) {
            tooltip_.UpdateContent(popoverContent_);
            shownContent_ = popoverContent_;
            tooltip_.NotifyPrayerAlert();
        } else if (placement_.valid && tooltip_.Show(popoverContent_, placement_.clock,
                                                     placement_.monitor, placement_.dpi)) {
            shownContent_ = popoverContent_;
            hasShownContent_ = true;
            tooltip_.NotifyPrayerAlert();
        }
    };

    if (!settings_.prayerTimes) {
        return;
    }
    constexpr int kAnnounced[3] = {0, 2, 4};
    for (int i : kAnnounced) {
        if (values[i] < 0) {
            continue;
        }
        const long long prayerSeconds = static_cast<long long>(values[i]) * 60;
        const bool advanceDue = nowSeconds >= prayerSeconds - 120 && nowSeconds < prayerSeconds;
        const bool atDue = nowSeconds >= prayerSeconds && nowSeconds < prayerSeconds + 120;
        std::uint8_t& fired = prayerFired_[i];
        if (advanceDue && (fired & 1) == 0) {
            fired |= 1;
            fire(i, true);
            return;
        }
        if (atDue && (fired & 2) == 0) {
            fired |= 2;
            fire(i, false);
            return;
        }
    }
}

void ClockApp::PrimePrayerTimes() {
    if (!settings_.prayerTimes && settings_.theme != ThemeMode::SunriseSunset) {
        return;
    }
    const Date today = LocalToday();
    const std::wstring city =
        settings_.cityName.empty() ? kDefaultCityName : settings_.cityName;
    calendar_.RequestPrayerTimes(city, today, AddDays(today, 1));
}

void ClockApp::UpdatePrayerState() {
    const Date gToday = LocalToday();
    const std::wstring slug =
        settings_.cityName.empty() ? kDefaultCityName : settings_.cityName;
    const std::wstring key = slug + L"|" + std::to_wstring(gToday.year) + L"/" +
                             std::to_wstring(gToday.month) + L"/" + std::to_wstring(gToday.day);
    if (prayerDayKey_ != key) {
        prayerDayKey_ = key;
        std::fill(std::begin(prayerFired_), std::end(prayerFired_), std::uint8_t{0});
    }

    PrimePrayerTimes();

    if (!settings_.prayerTimes) {
        if (popoverContent_.prayer.visible) {
            popoverContent_.prayer = PrayerAnnouncement{};
        }
        popoverContent_.prayerTimes = PrayerTimes{};
        return;
    }
    popoverContent_.prayerTimes = calendar_.PrayerSnapshot();
    TriggerPrayerAnnouncement();
    if (controller_.AnnouncementActive() && popoverContent_.prayer.alert) {
        return;
    }
    popoverContent_.prayer = ComputePrayerRow();
}

}
