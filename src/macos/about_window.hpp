#pragma once

#import <Cocoa/Cocoa.h>

#include "card_panel.hpp"

@class SegahAboutView;

namespace segah::mac {

// Interactive About card matching Windows AboutWindow (Vazirmatn and time.ir
// credits, copyable support card number, heart footer, and author link).
class MacAboutWindow {
public:
    MacAboutWindow();
    ~MacAboutWindow();

    MacAboutWindow(const MacAboutWindow&) = delete;
    MacAboutWindow& operator=(const MacAboutWindow&) = delete;

    bool Show(NSRect anchorScreenRect, NSScreen* screen);
    void RefreshAppearance();
    void Hide();

    bool IsVisible() const { return animator_.IsVisible(); }
    bool ContainsScreenPoint(NSPoint screenPoint, CGFloat tolerance = 0.0) const;

private:
    SegahPanel* panel_ = nil;
    NSVisualEffectView* effectView_ = nil;
    SegahAboutView* view_ = nil;
    CardAnimator animator_;
    NSRect targetFrame_ = NSZeroRect;
};

}  // namespace segah::mac
