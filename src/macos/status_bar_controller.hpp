#pragma once

#import <Cocoa/Cocoa.h>

#include <cstdint>

#include "about_window.hpp"
#include "calendar/calendar_service.hpp"
#include "calendar/native_calendar.hpp"
#include "popover_window.hpp"

@class SegahStatusProxy;

namespace segah::mac {

enum class MenuBarStyle : std::int32_t {
    JalaliDate = 0,
    IconAndDay = 1,
    IconOnly = 2,
};

// Coordinates the macOS menu bar item, hover/click interactions, right-click
// settings menu, calendar service refreshes, popover, and About card.
class StatusBarController {
public:
    StatusBarController();
    ~StatusBarController();

    StatusBarController(const StatusBarController&) = delete;
    StatusBarController& operator=(const StatusBarController&) = delete;

    bool Start();
    void Stop();

    // Invoked by the Objective-C action / notification proxy.
    void HandleStatusButtonClick();
    void HandleStatusButtonMouseEntered();
    void HandleStatusButtonMouseExited();
    void HandleDayOrClockChange();
    void HandleAppearanceChange();
    void ToggleStartAtLogin();
    void ToggleOpenOnHover();
    void SetMenuBarStyle(MenuBarStyle style);
    void RefreshNow();
    void ShowAbout();
    void Quit();

private:
    void LoadPreferences();
    void UpdateStatusItemAppearance();
    void RefreshContentAndViews();
    void ShowContextMenu();
    void ShowPopover(bool pinnedByClick);
    void HidePopover(bool immediate);
    void StartHoverDelayTimer();
    void StopHoverDelayTimer();
    void StartProximityTimer();
    void StopProximityTimer();
    void OnHoverDelayTick();
    void OnProximityTick();
    void InstallEventMonitors();
    void RemoveEventMonitors();
    void HandleOutsideClick(NSPoint screenPoint);
    NSRect StatusButtonScreenRect() const;
    NSScreen* StatusButtonScreen() const;
    bool IsMouseOverStatusButton() const;

    NSStatusItem* statusItem_ = nil;
    NSImage* menuBarIcon_ = nil;
    SegahStatusProxy* proxy_ = nil;
    NSTrackingArea* buttonTrackingArea_ = nil;

    NSTimer* hoverDelayTimer_ = nil;
    NSTimer* proximityTimer_ = nil;
    NSTimer* retryTimer_ = nil;
    id globalMouseMonitor_ = nil;
    id localMouseMonitor_ = nil;
    id localKeyMonitor_ = nil;

    CalendarService calendar_;
    PopoverContent content_;
    MacPopoverWindow popover_;
    MacAboutWindow about_;

    MenuBarStyle menuBarStyle_ = MenuBarStyle::JalaliDate;
    bool openOnHover_ = true;
    bool pinnedByClick_ = false;
    bool started_ = false;
    double hoverStartedAt_ = 0.0;
};

}  // namespace segah::mac
