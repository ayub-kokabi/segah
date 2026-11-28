#import "status_bar_controller.hpp"

#import <QuartzCore/QuartzCore.h>

#include <cwchar>
#include <iterator>

#include "calendar/jalali.hpp"
#include "login_item.hpp"
#include "mac_theme.hpp"

namespace {

NSString* const kPrefOpenOnHover = @"OpenOnHover";
NSString* const kPrefMenuBarStyle = @"MenuBarStyle";

constexpr double kHoverDelaySeconds = 0.35;
constexpr double kDataWaitSeconds = 1.2;
constexpr CGFloat kHoverProximityPoints = 34.0;

}  // namespace

@interface SegahStatusProxy : NSObject {
    segah::mac::StatusBarController* _owner;
}
- (instancetype)initWithOwner:(segah::mac::StatusBarController*)owner;
- (void)detach;
- (void)onStatusButtonClick:(id)sender;
- (void)mouseEntered:(NSEvent*)event;
- (void)mouseExited:(NSEvent*)event;
- (void)onDayOrClockChange:(NSNotification*)notification;
- (void)onAppearanceChange:(NSNotification*)notification;
- (void)onToggleStartAtLogin:(id)sender;
- (void)onToggleOpenOnHover:(id)sender;
- (void)onSelectStyleDate:(id)sender;
- (void)onSelectStyleIconDay:(id)sender;
- (void)onSelectStyleIconOnly:(id)sender;
- (void)onRefresh:(id)sender;
- (void)onAbout:(id)sender;
- (void)onQuit:(id)sender;
@end

@implementation SegahStatusProxy

- (instancetype)initWithOwner:(segah::mac::StatusBarController*)owner {
    self = [super init];
    if (self != nil) {
        _owner = owner;
    }
    return self;
}

- (void)detach {
    _owner = nullptr;
}

- (void)onStatusButtonClick:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->HandleStatusButtonClick();
    }
}

- (void)mouseEntered:(NSEvent*)event {
    (void)event;
    if (_owner != nullptr) {
        _owner->HandleStatusButtonMouseEntered();
    }
}

- (void)mouseExited:(NSEvent*)event {
    (void)event;
    if (_owner != nullptr) {
        _owner->HandleStatusButtonMouseExited();
    }
}

- (void)onDayOrClockChange:(NSNotification*)notification {
    (void)notification;
    if (_owner != nullptr) {
        _owner->HandleDayOrClockChange();
    }
}

- (void)onAppearanceChange:(NSNotification*)notification {
    (void)notification;
    if (_owner != nullptr) {
        _owner->HandleAppearanceChange();
    }
}

- (void)onToggleStartAtLogin:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->ToggleStartAtLogin();
    }
}

- (void)onToggleOpenOnHover:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->ToggleOpenOnHover();
    }
}

- (void)onSelectStyleDate:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->SetMenuBarStyle(segah::mac::MenuBarStyle::JalaliDate);
    }
}

- (void)onSelectStyleIconDay:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->SetMenuBarStyle(segah::mac::MenuBarStyle::IconAndDay);
    }
}

- (void)onSelectStyleIconOnly:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->SetMenuBarStyle(segah::mac::MenuBarStyle::IconOnly);
    }
}

- (void)onRefresh:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->RefreshNow();
    }
}

- (void)onAbout:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->ShowAbout();
    }
}

- (void)onQuit:(id)sender {
    (void)sender;
    if (_owner != nullptr) {
        _owner->Quit();
    }
}

@end

namespace segah::mac {

StatusBarController::StatusBarController() = default;

StatusBarController::~StatusBarController() {
    Stop();
}

void StatusBarController::LoadPreferences() {
    NSUserDefaults* defaults = [NSUserDefaults standardUserDefaults];
    if ([defaults objectForKey:kPrefOpenOnHover] != nil) {
        openOnHover_ = [defaults boolForKey:kPrefOpenOnHover] == YES;
    } else {
        openOnHover_ = true;
    }

    if ([defaults objectForKey:kPrefMenuBarStyle] != nil) {
        const NSInteger raw = [defaults integerForKey:kPrefMenuBarStyle];
        if (raw >= 0 && raw <= 2) {
            menuBarStyle_ = static_cast<MenuBarStyle>(raw);
        }
    } else {
        menuBarStyle_ = MenuBarStyle::JalaliDate;
    }
}

bool StatusBarController::Start() {
    if (started_) {
        return true;
    }
    started_ = true;

    RegisterBundledFont();
    LoadPreferences();

    proxy_ = [[SegahStatusProxy alloc] initWithOwner:this];
    menuBarIcon_ = CreateMenuBarCalendarIcon();

    statusItem_ = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
    if (statusItem_ == nil || statusItem_.button == nil) {
        Stop();
        return false;
    }

    NSStatusBarButton* button = statusItem_.button;
    button.target = proxy_;
    button.action = @selector(onStatusButtonClick:);
    [button sendActionOn:(NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp)];
    button.toolTip = @"سه‌گاه";

    buttonTrackingArea_ = [[NSTrackingArea alloc]
        initWithRect:button.bounds
             options:(NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways |
                      NSTrackingInVisibleRect)
               owner:proxy_
            userInfo:nil];
    [button addTrackingArea:buttonTrackingArea_];

    popover_.SetAboutHandler([this] { ShowAbout(); });
    popover_.SetLinkOpenedHandler([this] { HidePopover(false); });

    content_ = MakeLocalPopoverContent();
    UpdateStatusItemAppearance();

    StatusBarController* self = this;
    calendar_.SetOnUpdate([self] {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->started_) {
                self->RefreshContentAndViews();
            }
        });
    });
    calendar_.Start();
    calendar_.RequestToday();

    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    [center addObserver:proxy_
               selector:@selector(onDayOrClockChange:)
                   name:NSCalendarDayChangedNotification
                 object:nil];
    [center addObserver:proxy_
               selector:@selector(onDayOrClockChange:)
                   name:NSSystemClockDidChangeNotification
                 object:nil];
    [center addObserver:proxy_
               selector:@selector(onAppearanceChange:)
                   name:NSSystemColorsDidChangeNotification
                 object:nil];
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:proxy_
           selector:@selector(onAppearanceChange:)
               name:@"AppleInterfaceThemeChangedNotification"
             object:nil];
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:proxy_
           selector:@selector(onAppearanceChange:)
               name:@"AppleColorPreferencesChangedNotification"
             object:nil];
    [[[NSWorkspace sharedWorkspace] notificationCenter]
        addObserver:proxy_
           selector:@selector(onDayOrClockChange:)
               name:NSWorkspaceDidWakeNotification
             object:nil];

    // Periodic lightweight timer to retry time.ir if offline at launch and
    // serve as a safety net for date rollover.
    retryTimer_ = [NSTimer timerWithTimeInterval:60.0
                                         repeats:YES
                                           block:^(NSTimer*) {
                                               if (self->started_) {
                                                   self->HandleDayOrClockChange();
                                               }
                                           }];
    [[NSRunLoop mainRunLoop] addTimer:retryTimer_ forMode:NSRunLoopCommonModes];

    InstallEventMonitors();
    return true;
}

void StatusBarController::Stop() {
    if (!started_) {
        return;
    }
    started_ = false;

    StopHoverDelayTimer();
    StopProximityTimer();
    if (retryTimer_ != nil) {
        [retryTimer_ invalidate];
        retryTimer_ = nil;
    }
    RemoveEventMonitors();

    calendar_.SetOnUpdate({});
    calendar_.Stop();

    popover_.HideNow();
    about_.Hide();

    if (proxy_ != nil) {
        [[NSNotificationCenter defaultCenter] removeObserver:proxy_];
        [[NSDistributedNotificationCenter defaultCenter] removeObserver:proxy_];
        [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver:proxy_];
        if (statusItem_ != nil && statusItem_.button != nil && buttonTrackingArea_ != nil) {
            [statusItem_.button removeTrackingArea:buttonTrackingArea_];
            buttonTrackingArea_ = nil;
        }
        [proxy_ detach];
        proxy_ = nil;
    }

    if (statusItem_ != nil) {
        [[NSStatusBar systemStatusBar] removeStatusItem:statusItem_];
        statusItem_ = nil;
    }
    menuBarIcon_ = nil;
}

void StatusBarController::UpdateStatusItemAppearance() {
    if (statusItem_ == nil || statusItem_.button == nil) {
        return;
    }
    NSStatusBarButton* button = statusItem_.button;

    wchar_t dayBuf[16]{};
    std::swprintf(dayBuf, std::size(dayBuf), L"%d", content_.jalali.day);
    NSString* dayStr = NSStringFromWide(ToPersianDigits(dayBuf));
    NSString* monthStr = NSStringFromWide(content_.jalaliMonthName);

    NSDictionary* titleAttrs = @{
        NSFontAttributeName : VazirmatnFont(13.0),
        NSBaselineOffsetAttributeName : @(-0.5),
    };

    switch (menuBarStyle_) {
        case MenuBarStyle::JalaliDate: {
            button.image = nil;
            button.imagePosition = NSNoImage;
            NSString* label = [NSString stringWithFormat:@"%@ %@", dayStr, monthStr];
            button.attributedTitle =
                [[NSAttributedString alloc] initWithString:label attributes:titleAttrs];
            break;
        }
        case MenuBarStyle::IconAndDay: {
            button.image = menuBarIcon_;
            button.imagePosition = NSImageLeading;
            NSString* label = [NSString stringWithFormat:@" %@", dayStr];
            button.attributedTitle =
                [[NSAttributedString alloc] initWithString:label attributes:titleAttrs];
            break;
        }
        case MenuBarStyle::IconOnly: {
            button.image = menuBarIcon_;
            button.imagePosition = NSImageOnly;
            button.attributedTitle = [[NSAttributedString alloc] initWithString:@""];
            break;
        }
    }
}

void StatusBarController::RefreshContentAndViews() {
    content_ = MakePopoverContent(calendar_.Snapshot());
    UpdateStatusItemAppearance();
    if (popover_.IsVisible()) {
        popover_.Update(content_, StatusButtonScreenRect(), StatusButtonScreen());
    }
}

void StatusBarController::HandleDayOrClockChange() {
    calendar_.RequestToday();
    RefreshContentAndViews();
}

void StatusBarController::HandleAppearanceChange() {
    popover_.RefreshAppearance();
    about_.RefreshAppearance();
    UpdateStatusItemAppearance();
}

void StatusBarController::HandleStatusButtonClick() {
    NSEvent* event = [NSApp currentEvent];
    const bool isRightClick =
        event != nil && (event.type == NSEventTypeRightMouseUp ||
                         (event.modifierFlags & NSEventModifierFlagControl) != 0);
    if (isRightClick) {
        ShowContextMenu();
        return;
    }

    StopHoverDelayTimer();
    StopProximityTimer();

    if (about_.IsVisible()) {
        about_.Hide();
        return;
    }

    if (popover_.IsVisible()) {
        HidePopover(false);
    } else {
        ShowPopover(true);
    }
}

void StatusBarController::HandleStatusButtonMouseEntered() {
    if (!openOnHover_ || about_.IsVisible() || popover_.IsVisible()) {
        return;
    }
    calendar_.RequestToday();
    hoverStartedAt_ = CACurrentMediaTime();
    StartHoverDelayTimer();
}

void StatusBarController::HandleStatusButtonMouseExited() {
    if (!popover_.IsVisible()) {
        StopHoverDelayTimer();
    }
}

void StatusBarController::ShowPopover(bool pinnedByClick) {
    StopHoverDelayTimer();
    about_.Hide();
    calendar_.RequestToday();
    content_ = MakePopoverContent(calendar_.Snapshot());
    UpdateStatusItemAppearance();

    pinnedByClick_ = pinnedByClick;
    if (popover_.Show(content_, StatusButtonScreenRect(), StatusButtonScreen())) {
        if (!pinnedByClick_) {
            StartProximityTimer();
        }
    }
}

void StatusBarController::HidePopover(bool immediate) {
    StopHoverDelayTimer();
    StopProximityTimer();
    pinnedByClick_ = false;
    if (immediate) {
        popover_.HideNow();
    } else {
        popover_.Hide();
    }
}

void StatusBarController::ShowContextMenu() {
    HidePopover(true);

    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Segah"];

    NSMenuItem* loginItem = [[NSMenuItem alloc] initWithTitle:@"Start at Login"
                                                       action:@selector(onToggleStartAtLogin:)
                                                keyEquivalent:@""];
    loginItem.target = proxy_;
    loginItem.state =
        IsStartAtLoginEnabled() ? NSControlStateValueOn : NSControlStateValueOff;
    [menu addItem:loginItem];

    NSMenuItem* hoverItem = [[NSMenuItem alloc] initWithTitle:@"Open on Hover"
                                                       action:@selector(onToggleOpenOnHover:)
                                                keyEquivalent:@""];
    hoverItem.target = proxy_;
    hoverItem.state = openOnHover_ ? NSControlStateValueOn : NSControlStateValueOff;
    [menu addItem:hoverItem];

    NSMenuItem* displayMenuRoot = [[NSMenuItem alloc] initWithTitle:@"Menu Bar Display"
                                                             action:nil
                                                      keyEquivalent:@""];
    NSMenu* displaySubmenu = [[NSMenu alloc] initWithTitle:@"Menu Bar Display"];

    NSMenuItem* dateStyleItem = [[NSMenuItem alloc] initWithTitle:@"Jalali Date"
                                                           action:@selector(onSelectStyleDate:)
                                                    keyEquivalent:@""];
    dateStyleItem.target = proxy_;
    dateStyleItem.state = (menuBarStyle_ == MenuBarStyle::JalaliDate) ? NSControlStateValueOn
                                                                      : NSControlStateValueOff;
    [displaySubmenu addItem:dateStyleItem];

    NSMenuItem* iconDayItem = [[NSMenuItem alloc] initWithTitle:@"Icon + Day"
                                                         action:@selector(onSelectStyleIconDay:)
                                                  keyEquivalent:@""];
    iconDayItem.target = proxy_;
    iconDayItem.state = (menuBarStyle_ == MenuBarStyle::IconAndDay) ? NSControlStateValueOn
                                                                    : NSControlStateValueOff;
    [displaySubmenu addItem:iconDayItem];

    NSMenuItem* iconOnlyItem = [[NSMenuItem alloc] initWithTitle:@"Icon Only"
                                                          action:@selector(onSelectStyleIconOnly:)
                                                   keyEquivalent:@""];
    iconOnlyItem.target = proxy_;
    iconOnlyItem.state = (menuBarStyle_ == MenuBarStyle::IconOnly) ? NSControlStateValueOn
                                                                   : NSControlStateValueOff;
    [displaySubmenu addItem:iconOnlyItem];

    displayMenuRoot.submenu = displaySubmenu;
    [menu addItem:displayMenuRoot];

    NSMenuItem* refreshItem = [[NSMenuItem alloc] initWithTitle:@"Refresh Today"
                                                         action:@selector(onRefresh:)
                                                  keyEquivalent:@""];
    refreshItem.target = proxy_;
    [menu addItem:refreshItem];

    [menu addItem:[NSMenuItem separatorItem]];

    NSMenuItem* aboutItem = [[NSMenuItem alloc] initWithTitle:@"About Segah"
                                                       action:@selector(onAbout:)
                                                keyEquivalent:@""];
    aboutItem.target = proxy_;
    [menu addItem:aboutItem];

    [menu addItem:[NSMenuItem separatorItem]];

    NSMenuItem* quitItem = [[NSMenuItem alloc] initWithTitle:@"Quit Segah"
                                                      action:@selector(onQuit:)
                                               keyEquivalent:@"q"];
    quitItem.target = proxy_;
    [menu addItem:quitItem];

    // Attach briefly so AppKit displays the menu cleanly below the button
    // without breaking left-click toggling afterward.
    statusItem_.menu = menu;
    [statusItem_.button performClick:nil];
    statusItem_.menu = nil;
}

void StatusBarController::ToggleStartAtLogin() {
    SetStartAtLoginEnabled(!IsStartAtLoginEnabled());
}

void StatusBarController::ToggleOpenOnHover() {
    openOnHover_ = !openOnHover_;
    [[NSUserDefaults standardUserDefaults] setBool:(openOnHover_ ? YES : NO)
                                            forKey:kPrefOpenOnHover];
    if (!openOnHover_) {
        StopHoverDelayTimer();
        StopProximityTimer();
    }
}

void StatusBarController::SetMenuBarStyle(MenuBarStyle style) {
    menuBarStyle_ = style;
    [[NSUserDefaults standardUserDefaults] setInteger:static_cast<NSInteger>(style)
                                               forKey:kPrefMenuBarStyle];
    UpdateStatusItemAppearance();
}

void StatusBarController::RefreshNow() {
    calendar_.ForceRefresh();
    RefreshContentAndViews();
}

void StatusBarController::ShowAbout() {
    HidePopover(true);
    about_.Show(StatusButtonScreenRect(), StatusButtonScreen());
}

void StatusBarController::Quit() {
    Stop();
    [NSApp terminate:nil];
}

void StatusBarController::StartHoverDelayTimer() {
    StopHoverDelayTimer();
    StatusBarController* self = this;
    hoverDelayTimer_ = [NSTimer timerWithTimeInterval:0.05
                                              repeats:YES
                                                block:^(NSTimer*) { self->OnHoverDelayTick(); }];
    [[NSRunLoop mainRunLoop] addTimer:hoverDelayTimer_ forMode:NSRunLoopCommonModes];
}

void StatusBarController::StopHoverDelayTimer() {
    if (hoverDelayTimer_ != nil) {
        [hoverDelayTimer_ invalidate];
        hoverDelayTimer_ = nil;
    }
}

void StatusBarController::OnHoverDelayTick() {
    if (!started_ || !openOnHover_ || about_.IsVisible() || popover_.IsVisible()) {
        StopHoverDelayTimer();
        return;
    }
    if (!IsMouseOverStatusButton()) {
        StopHoverDelayTimer();
        return;
    }
    const double elapsed = CACurrentMediaTime() - hoverStartedAt_;
    if (elapsed < kHoverDelaySeconds) {
        return;
    }
    // Wait briefly if the initial time.ir fetch is still in flight so the card
    // does not resize immediately after appearing.
    content_ = MakePopoverContent(calendar_.Snapshot());
    if (!content_.fromApi && calendar_.IsPending() && elapsed < kDataWaitSeconds) {
        return;
    }
    ShowPopover(false);
}

void StatusBarController::StartProximityTimer() {
    StopProximityTimer();
    StatusBarController* self = this;
    proximityTimer_ = [NSTimer timerWithTimeInterval:0.06
                                             repeats:YES
                                               block:^(NSTimer*) { self->OnProximityTick(); }];
    [[NSRunLoop mainRunLoop] addTimer:proximityTimer_ forMode:NSRunLoopCommonModes];
}

void StatusBarController::StopProximityTimer() {
    if (proximityTimer_ != nil) {
        [proximityTimer_ invalidate];
        proximityTimer_ = nil;
    }
}

void StatusBarController::OnProximityTick() {
    if (!started_ || pinnedByClick_ || !popover_.IsVisible()) {
        StopProximityTimer();
        return;
    }
    const NSPoint mouse = [NSEvent mouseLocation];
    const NSRect buttonZone =
        NSInsetRect(StatusButtonScreenRect(), -kHoverProximityPoints, -kHoverProximityPoints);
    const bool nearButton = NSPointInRect(mouse, buttonZone) == YES;
    const bool nearPopover = popover_.ContainsScreenPoint(mouse, kHoverProximityPoints);
    if (!nearButton && !nearPopover) {
        HidePopover(false);
    }
}

void StatusBarController::InstallEventMonitors() {
    StatusBarController* self = this;
    const NSEventMask clickMask = NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown |
                                  NSEventMaskOtherMouseDown;

    globalMouseMonitor_ = [NSEvent
        addGlobalMonitorForEventsMatchingMask:clickMask
                                      handler:^(NSEvent*) {
                                          if (self->started_) {
                                              self->HandleOutsideClick([NSEvent mouseLocation]);
                                          }
                                      }];

    localMouseMonitor_ = [NSEvent
        addLocalMonitorForEventsMatchingMask:clickMask
                                     handler:^NSEvent*(NSEvent* event) {
                                         if (self->started_) {
                                             self->HandleOutsideClick([NSEvent mouseLocation]);
                                         }
                                         return event;
                                     }];

    localKeyMonitor_ = [NSEvent
        addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                     handler:^NSEvent*(NSEvent* event) {
                                         if (self->started_ && event.keyCode == 53) {
                                             if (self->about_.IsVisible()) {
                                                 self->about_.Hide();
                                                 return nil;
                                             }
                                             if (self->popover_.IsVisible()) {
                                                 self->HidePopover(true);
                                                 return nil;
                                             }
                                         }
                                         return event;
                                     }];
}

void StatusBarController::RemoveEventMonitors() {
    if (globalMouseMonitor_ != nil) {
        [NSEvent removeMonitor:globalMouseMonitor_];
        globalMouseMonitor_ = nil;
    }
    if (localMouseMonitor_ != nil) {
        [NSEvent removeMonitor:localMouseMonitor_];
        localMouseMonitor_ = nil;
    }
    if (localKeyMonitor_ != nil) {
        [NSEvent removeMonitor:localKeyMonitor_];
        localKeyMonitor_ = nil;
    }
}

void StatusBarController::HandleOutsideClick(NSPoint screenPoint) {
    const bool popoverOpen = popover_.IsVisible();
    const bool aboutOpen = about_.IsVisible();
    if (!popoverOpen && !aboutOpen) {
        return;
    }
    if (NSPointInRect(screenPoint, StatusButtonScreenRect())) {
        return;
    }
    if (popoverOpen && popover_.ContainsScreenPoint(screenPoint)) {
        return;
    }
    if (aboutOpen && about_.ContainsScreenPoint(screenPoint)) {
        return;
    }
    HidePopover(true);
    about_.Hide();
}

NSRect StatusBarController::StatusButtonScreenRect() const {
    if (statusItem_ == nil || statusItem_.button == nil || statusItem_.button.window == nil) {
        NSScreen* screen = [NSScreen mainScreen];
        const NSRect frame = screen != nil ? screen.frame : NSMakeRect(0, 0, 1440, 900);
        return NSMakeRect(NSMaxX(frame) - 180.0, NSMaxY(frame) - 24.0, 60.0, 24.0);
    }
    NSStatusBarButton* button = statusItem_.button;
    const NSRect inWindow = [button convertRect:button.bounds toView:nil];
    return [button.window convertRectToScreen:inWindow];
}

NSScreen* StatusBarController::StatusButtonScreen() const {
    if (statusItem_ != nil && statusItem_.button != nil && statusItem_.button.window != nil &&
        statusItem_.button.window.screen != nil) {
        return statusItem_.button.window.screen;
    }
    return [NSScreen mainScreen];
}

bool StatusBarController::IsMouseOverStatusButton() const {
    const NSPoint mouse = [NSEvent mouseLocation];
    const NSRect hit = NSInsetRect(StatusButtonScreenRect(), -2.0, -2.0);
    return NSPointInRect(mouse, hit) == YES;
}

}  // namespace segah::mac
