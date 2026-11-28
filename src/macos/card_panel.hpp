#pragma once

#import <Cocoa/Cocoa.h>

#include <cstdint>
#include <functional>

@interface SegahPanel : NSPanel
@property(nonatomic, assign) BOOL allowsKeyWindow;
@property(nonatomic, copy) void (^onEscapePressed)(void);
- (instancetype)initWithContentRect:(NSRect)contentRect;
@end

namespace segah::mac {

// Smooth cubic ease-out opacity + vertical slide controller matching Windows
// CardMotion (125 ms show / 85 ms hide for popover, 170 ms show for About).
class CardAnimator {
public:
    enum class Phase : std::uint8_t {
        Hidden,
        Showing,
        Shown,
        Hiding,
    };

    CardAnimator() = default;
    ~CardAnimator();

    CardAnimator(const CardAnimator&) = delete;
    CardAnimator& operator=(const CardAnimator&) = delete;

    void BeginShow(NSPanel* panel, NSRect targetFrame, CGFloat slideDistance,
                   double durationMs = 125.0);
    void BeginHide(NSPanel* panel, NSRect targetFrame, CGFloat slideDistance,
                   double durationMs = 85.0, std::function<void()> onFinished = {});
    void HideNow(NSPanel* panel);
    void UpdateTargetFrame(NSRect targetFrame);

    bool IsVisible() const { return phase_ != Phase::Hidden; }
    Phase phase() const { return phase_; }

private:
    void StopTimer();
    void Tick();

    __weak NSPanel* panel_ = nil;
    NSTimer* timer_ = nil;
    NSRect targetFrame_ = NSZeroRect;
    Phase phase_ = Phase::Hidden;
    double startSeconds_ = 0.0;
    double durationMs_ = 125.0;
    CGFloat slideDistance_ = 6.0;
    CGFloat hideStartAlpha_ = 1.0;
    std::function<void()> onHideFinished_;
};

}  // namespace segah::mac
