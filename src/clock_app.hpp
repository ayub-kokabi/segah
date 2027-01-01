#pragma once

#include <windows.h>

#include <vector>

#include "about_window.hpp"
#include "app_settings.hpp"
#include "calendar_service.hpp"
#include "graphics_device.hpp"
#include "native_calendar.hpp"
#include "popover_controller.hpp"
#include "settings_window.hpp"
#include "taskbar_clock_locator.hpp"
#include "tray_icon.hpp"
#include "tray_menu.hpp"
#include "tooltip_window.hpp"
#include "ui_theme.hpp"
#include "updater.hpp"

namespace segah {

class ClockApp {
public:
    explicit ClockApp(HINSTANCE instance);
    ~ClockApp();

    ClockApp(const ClockApp&) = delete;
    ClockApp& operator=(const ClockApp&) = delete;

    bool Initialize();
    int Run();

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK MouseHookProc(int code, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool CreateMessageWindow();
    bool CreateGraphicsWindows();
    void ApplyThemeToWindows();
    void RecoverGraphics();
    void UpdateHooks();
    void UpdatePollTimer();
    void Shutdown();
    void OnPoll();
    void OnTrayEvent(LPARAM lParam);
    void ShowPopoverFromTrayIcon();
    void ShowTrayMenu();
    void ShowAbout();
    void ShowSettings();
    void CardPlacement(RECT& anchor, RECT& monitor, UINT& dpi);
    void AddTrayIcon();
    HICON TaskbarIcon() const;
    bool TrayIconSyncBlocked() const;
    void SyncTrayIcon();
    void ResetHover();
    void BeginReturnGrace();
    void ApplySettingsChange();
    void ResolveAndApplyTheme();
    void PrimePrayerTimes();
    void UpdatePrayerState();
    PrayerAnnouncement ComputePrayerRow() const;
    void TriggerPrayerAnnouncement();
    void DismissForOutsideClick(POINT screenPoint);
    static void SuppressNativeClockTooltip(const ClockPlacement& placement);
    void RefreshPopoverContent(const CalendarSnapshot& snapshot);
    const ClockPlacement& PreferredPlacement() const;

    static bool CursorOverClock(const ClockPlacement& placement, POINT cursor);
    static bool TaskbarIsUnderClock(const ClockPlacement& placement);

    static ClockApp* mouseHookOwner_;
    HHOOK mouseHook_ = nullptr;

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    HICON iconLight_ = nullptr;
    HICON iconDark_ = nullptr;
    HICON trayIcon_ = nullptr;
    HICON pendingIcon_ = nullptr;
    ULONGLONG pendingIconSince_ = 0;
    UINT taskbarCreatedMessage_ = 0;
    UINT_PTR pollTimerId_ = 0;
    bool pollActive_ = false;

    GraphicsDevice graphics_;
    TrayIcon tray_;
    TaskbarClockLocator locator_;
    CalendarService calendar_;
    TooltipWindow tooltip_;
    AboutWindow about_;
    SettingsWindow settingsWindow_;
    TrayMenu trayMenu_;
    Updater updater_;
    PopoverController controller_;

    SettingsStore settingsStore_;
    AppSettings settings_{};

    std::vector<ClockPlacement> placements_;
    ClockPlacement placement_;

    PopoverContent popoverContent_;
    PopoverContent shownContent_;
    CalendarSnapshot contentSnapshot_{};
    Date contentDay_{};
    bool contentDayValid_ = false;

    bool shuttingDown_ = false;
    bool hasShownContent_ = false;
    bool aboutReturnToPopover_ = false;

    ThemeId themeId_ = ThemeId::Light;
    ULONGLONG lastThemeTick_ = 0;
    bool citiesPushed_ = false;
    unsigned int settingsVersion_ = 0;
    unsigned int contentSettingsVersion_ = 0;

    std::uint8_t prayerFired_[6]{};
    std::wstring prayerDayKey_;
    bool updateAnnounced_ = false;
    ULONGLONG lastTrayRetryTick_ = 0;
    ULONGLONG lastIconCheckTick_ = 0;
    ULONGLONG lastTopMostTick_ = 0;
    ULONGLONG hoverSinceTick_ = 0;
};

}
