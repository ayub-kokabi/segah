#import "card_panel.hpp"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cmath>
#include <utility>

@implementation SegahPanel

- (instancetype)initWithContentRect:(NSRect)contentRect {
    self = [super initWithContentRect:contentRect
                            styleMask:(NSWindowStyleMaskBorderless |
                                       NSWindowStyleMaskNonactivatingPanel)
                              backing:NSBackingStoreBuffered
                                defer:NO];
    if (self != nil) {
        self.opaque = NO;
        self.backgroundColor = [NSColor clearColor];
        self.hasShadow = YES;
        self.level = NSPopUpMenuWindowLevel;
        self.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                                  NSWindowCollectionBehaviorFullScreenAuxiliary |
                                  NSWindowCollectionBehaviorTransient;
        self.hidesOnDeactivate = NO;
        self.movableByWindowBackground = NO;
        self.releasedWhenClosed = NO;
        self.allowsKeyWindow = NO;
    }
    return self;
}

- (BOOL)canBecomeKeyWindow {
    return self.allowsKeyWindow;
}

- (BOOL)canBecomeMainWindow {
    return NO;
}

- (void)cancelOperation:(id)sender {
    (void)sender;
    if (self.onEscapePressed != nil) {
        self.onEscapePressed();
    }
}

- (void)keyDown:(NSEvent*)event {
    if (event.keyCode == 53 && self.onEscapePressed != nil) {
        self.onEscapePressed();
        return;
    }
    [super keyDown:event];
}

@end

namespace segah::mac {

CardAnimator::~CardAnimator() {
    StopTimer();
}

void CardAnimator::BeginShow(NSPanel* panel, NSRect targetFrame, CGFloat slideDistance,
                             double durationMs) {
    if (panel == nil) {
        return;
    }
    StopTimer();
    panel_ = panel;
    targetFrame_ = targetFrame;
    slideDistance_ = slideDistance;
    durationMs_ = durationMs;
    startSeconds_ = CACurrentMediaTime();
    phase_ = Phase::Showing;
    onHideFinished_ = {};

    // In AppKit screen coordinates (+Y is up), start shifted upward toward the
    // menu bar and ease downward into targetFrame.
    NSRect startFrame = targetFrame_;
    startFrame.origin.y += slideDistance_;
    [panel setFrame:startFrame display:YES];
    panel.alphaValue = 0.0;
    [panel orderFrontRegardless];
    [panel invalidateShadow];

    CardAnimator* self = this;
    timer_ = [NSTimer timerWithTimeInterval:0.015
                                    repeats:YES
                                      block:^(NSTimer*) { self->Tick(); }];
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
}

void CardAnimator::BeginHide(NSPanel* panel, NSRect targetFrame, CGFloat slideDistance,
                             double durationMs, std::function<void()> onFinished) {
    if (panel == nil || phase_ == Phase::Hidden || phase_ == Phase::Hiding) {
        return;
    }
    StopTimer();
    panel_ = panel;
    targetFrame_ = targetFrame;
    slideDistance_ = slideDistance;
    durationMs_ = durationMs;
    hideStartAlpha_ = panel.alphaValue;
    startSeconds_ = CACurrentMediaTime();
    phase_ = Phase::Hiding;
    onHideFinished_ = std::move(onFinished);

    CardAnimator* self = this;
    timer_ = [NSTimer timerWithTimeInterval:0.015
                                    repeats:YES
                                      block:^(NSTimer*) { self->Tick(); }];
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
}

void CardAnimator::HideNow(NSPanel* panel) {
    StopTimer();
    phase_ = Phase::Hidden;
    onHideFinished_ = {};
    NSPanel* target = panel != nil ? panel : panel_;
    if (target != nil) {
        target.alphaValue = 0.0;
        [target orderOut:nil];
    }
}

void CardAnimator::UpdateTargetFrame(NSRect targetFrame) {
    targetFrame_ = targetFrame;
    NSPanel* panel = panel_;
    if (panel != nil && phase_ == Phase::Shown) {
        [panel setFrame:targetFrame_ display:YES];
        [panel invalidateShadow];
    }
}

void CardAnimator::StopTimer() {
    if (timer_ != nil) {
        [timer_ invalidate];
        timer_ = nil;
    }
}

void CardAnimator::Tick() {
    NSPanel* panel = panel_;
    if (panel == nil || (phase_ != Phase::Showing && phase_ != Phase::Hiding)) {
        StopTimer();
        return;
    }

    const double elapsedMs = (CACurrentMediaTime() - startSeconds_) * 1000.0;
    const double t = std::clamp(elapsedMs / durationMs_, 0.0, 1.0);
    const double eased = 1.0 - std::pow(1.0 - t, 3.0);

    if (phase_ == Phase::Showing) {
        const CGFloat offset = static_cast<CGFloat>((1.0 - eased) * slideDistance_);
        NSRect frame = targetFrame_;
        frame.origin.y += offset;
        [panel setFrame:frame display:NO];
        panel.alphaValue = static_cast<CGFloat>(eased);
        if (t >= 1.0) {
            phase_ = Phase::Shown;
            panel.alphaValue = 1.0;
            [panel setFrame:targetFrame_ display:NO];
            [panel invalidateShadow];
            StopTimer();
        }
        return;
    }

    const CGFloat offset = static_cast<CGFloat>(eased * slideDistance_ * 0.6);
    NSRect frame = targetFrame_;
    frame.origin.y += offset;
    [panel setFrame:frame display:NO];
    panel.alphaValue = hideStartAlpha_ * static_cast<CGFloat>(1.0 - eased);
    if (t >= 1.0) {
        phase_ = Phase::Hidden;
        panel.alphaValue = 0.0;
        [panel orderOut:nil];
        StopTimer();
        auto callback = std::move(onHideFinished_);
        if (callback) {
            callback();
        }
    }
}

}  // namespace segah::mac
