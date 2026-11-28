#pragma once

#import <Cocoa/Cocoa.h>

#include <functional>

#include "calendar/native_calendar.hpp"
#include "card_panel.hpp"

@class SegahPopoverView;

namespace segah::mac {

// Milky-white RTL date popover anchored below the macOS menu bar item.
class MacPopoverWindow {
public:
    MacPopoverWindow();
    ~MacPopoverWindow();

    MacPopoverWindow(const MacPopoverWindow&) = delete;
    MacPopoverWindow& operator=(const MacPopoverWindow&) = delete;

    bool Show(const PopoverContent& content, NSRect anchorScreenRect, NSScreen* screen);
    bool Update(const PopoverContent& content, NSRect anchorScreenRect, NSScreen* screen);
    void RefreshAppearance();
    void Hide();
    void HideNow();

    bool IsVisible() const { return animator_.IsVisible(); }
    bool ContainsScreenPoint(NSPoint screenPoint, CGFloat tolerance = 0.0) const;

    void SetAboutHandler(std::function<void()> handler);
    void SetLinkOpenedHandler(std::function<void()> handler);

private:
    NSRect LayoutAndPrepare(const PopoverContent& content, NSRect anchorScreenRect,
                            NSScreen* screen);

    SegahPanel* panel_ = nil;
    NSVisualEffectView* effectView_ = nil;
    SegahPopoverView* view_ = nil;
    CardAnimator animator_;
    NSRect targetFrame_ = NSZeroRect;
    PopoverContent lastContent_;
    NSRect lastAnchor_ = NSZeroRect;
    std::function<void()> aboutHandler_;
    std::function<void()> linkOpenedHandler_;
};

}  // namespace segah::mac
