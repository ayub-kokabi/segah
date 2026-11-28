#import "about_window.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "mac_theme.hpp"

namespace {

using namespace segah::mac;

enum class AboutTarget : std::uint8_t {
    None,
    Copy,
    TimeIr,
    Author,
};

constexpr CGFloat kMargin = 10.0;
constexpr CGFloat kPadding = 22.0;
constexpr CGFloat kVerticalPadding = 32.0;
constexpr CGFloat kBodyWidth = 376.0;
constexpr CGFloat kCornerRadius = 16.0;
constexpr CGFloat kCardPad = 13.0;
constexpr CGFloat kChipHeight = 42.0;
constexpr CGFloat kCopySize = 30.0;
constexpr NSTimeInterval kCopyFeedbackSeconds = 1.6;

NSString* const kCardNumber = @"6219861914432272";
NSString* const kCardDisplay = @"۶۲۱۹ ۸۶۱۹ ۱۴۴۳ ۲۲۷۲";
NSString* const kTimeIrLabel = @"time.ir";
NSString* const kTimeIrUrl = @"https://www.time.ir";
NSString* const kAuthorName = @"سیدایوب کوکبی";
NSString* const kAuthorUrl = @"https://x.com/ayub_kokabi";

NSString* const kTitle = @"درباره سه‌گاه";
NSString* const kSubtitle = @"تاریخ خورشیدی، قمری، میلادی به همراه مناسبت‌ها و تعطیلات";
NSString* const kThanksHeading = @"با سپاس از:";
NSString* const kThanksFont = @"زنده یاد صابر راستی کردار برای فونت زیبای وزیرمتن";
NSString* const kThanksCalendar = @"سایت time.ir برای ارائه خدمات تقویم و زمان";
NSString* const kSupportTitle = @"حمایت از سه‌گاه";
NSString* const kSupportBody =
    @"اگر مایل بودید می‌توانید از این پروژه با شماره کارت زیر حمایت کنید:";
NSString* const kHeartLine = @"ساخته شده با عشق";

CGSize MeasureAttributed(NSAttributedString* attr, CGFloat maxWidth) {
    const NSRect bounds = [attr boundingRectWithSize:NSMakeSize(maxWidth, 4096.0)
                                             options:NSStringDrawingUsesLineFragmentOrigin |
                                                     NSStringDrawingUsesFontLeading];
    return CGSizeMake(std::ceil(bounds.size.width), std::ceil(bounds.size.height + 0.5));
}

// Measures the exact visual bounding box of `substring` inside an attributed
// string laid out in `width`, handling mixed RTL/LTR runs accurately.
CGRect SubstringRect(NSAttributedString* attr, NSString* substring, CGFloat width) {
    const NSRange charRange = [attr.string rangeOfString:substring];
    if (charRange.location == NSNotFound) {
        return CGRectZero;
    }
    NSTextStorage* storage = [[NSTextStorage alloc] initWithAttributedString:attr];
    NSLayoutManager* layoutManager = [[NSLayoutManager alloc] init];
    NSTextContainer* container = [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(width, 4096.0)];
    container.lineFragmentPadding = 0.0;
    [layoutManager addTextContainer:container];
    [storage addLayoutManager:layoutManager];
    [layoutManager ensureLayoutForTextContainer:container];
    const NSRange glyphRange = [layoutManager glyphRangeForCharacterRange:charRange
                                                     actualCharacterRange:nullptr];
    return [layoutManager boundingRectForGlyphRange:glyphRange inTextContainer:container];
}

void DrawHeart(NSPoint center, CGFloat size, NSColor* color) {
    const CGFloat half = size * 0.5;
    [color setFill];

    NSBezierPath* triangle = [NSBezierPath bezierPath];
    [triangle moveToPoint:NSMakePoint(center.x, center.y + (half * 0.95))];
    [triangle lineToPoint:NSMakePoint(center.x - half, center.y - (half * 0.12))];
    [triangle lineToPoint:NSMakePoint(center.x + half, center.y - (half * 0.12))];
    [triangle closePath];
    [triangle fill];

    const CGFloat lobeRadius = half * 0.53;
    const NSRect leftLobe =
        NSMakeRect(center.x - (half * 0.47) - lobeRadius, center.y - (half * 0.38) - lobeRadius,
                   lobeRadius * 2.0, lobeRadius * 2.0);
    const NSRect rightLobe =
        NSMakeRect(center.x + (half * 0.47) - lobeRadius, center.y - (half * 0.38) - lobeRadius,
                   lobeRadius * 2.0, lobeRadius * 2.0);
    [[NSBezierPath bezierPathWithOvalInRect:leftLobe] fill];
    [[NSBezierPath bezierPathWithOvalInRect:rightLobe] fill];
}

}  // namespace

@interface SegahAboutView : NSView {
    CGFloat _bodyHeight;
    CGRect _copyRect;
    CGRect _timeIrRect;
    CGRect _authorRect;
    AboutTarget _hovered;
    BOOL _copied;
    NSTimer* _copyTimer;
    NSTrackingArea* _trackingArea;
}

- (NSSize)preferredSize;
- (NSImage*)makeMaskImageForSize:(NSSize)size;
- (void)resetState;

@end

@implementation SegahAboutView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        _hovered = AboutTarget::None;
        _copied = NO;
    }
    return self;
}

- (void)dealloc {
    [_copyTimer invalidate];
    _copyTimer = nil;
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
    (void)event;
    return YES;
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self setNeedsDisplay:YES];
}

- (NSImage*)makeMaskImageForSize:(NSSize)size {
    if (_bodyHeight <= 0.0) {
        [self preferredSize];
    }
    const CGRect bodyRect = CGRectMake(kMargin, kMargin, kBodyWidth, _bodyHeight);
    return CreateCardMaskImage(size, bodyRect, kCornerRadius);
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_trackingArea != nil) {
        [self removeTrackingArea:_trackingArea];
    }
    _trackingArea = [[NSTrackingArea alloc]
        initWithRect:self.bounds
             options:(NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                      NSTrackingActiveAlways | NSTrackingInVisibleRect)
               owner:self
            userInfo:nil];
    [self addTrackingArea:_trackingArea];
}

- (void)resetState {
    [_copyTimer invalidate];
    _copyTimer = nil;
    _hovered = AboutTarget::None;
    _copied = NO;
    [self setNeedsDisplay:YES];
}

- (NSDictionary*)rtlAttrsWithFontSize:(CGFloat)size color:(NSColor*)color wrap:(BOOL)wrap {
    return @{
        NSFontAttributeName : VazirmatnFont(size),
        NSForegroundColorAttributeName : color,
        NSParagraphStyleAttributeName : MakeParagraphStyle(
            NSTextAlignmentRight, NSWritingDirectionRightToLeft,
            wrap ? NSLineBreakByWordWrapping : NSLineBreakByClipping, wrap ? 1.15 : 0.0),
    };
}

- (NSDictionary*)footerAttrsWithColor:(NSColor*)color {
    return @{
        NSFontAttributeName : VazirmatnFont(11.5),
        NSForegroundColorAttributeName : color,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentCenter, NSWritingDirectionRightToLeft,
                               NSLineBreakByClipping),
    };
}

- (NSSize)preferredSize {
    const ThemePalette palette = ResolveThemePalette(self.effectiveAppearance);
    const CGFloat contentWidth = kBodyWidth - (kPadding * 2.0);
    const CGFloat innerWidth = contentWidth - (kCardPad * 2.0);

    NSAttributedString* titleAttr = [[NSAttributedString alloc]
        initWithString:kTitle
            attributes:[self rtlAttrsWithFontSize:19.0 color:palette.text wrap:NO]];
    NSAttributedString* subtitleAttr = [[NSAttributedString alloc]
        initWithString:kSubtitle
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    NSAttributedString* thanksHeadAttr = [[NSAttributedString alloc]
        initWithString:kThanksHeading
            attributes:[self rtlAttrsWithFontSize:13.5 color:palette.text wrap:NO]];
    NSAttributedString* thanksFontAttr = [[NSAttributedString alloc]
        initWithString:kThanksFont
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    NSAttributedString* thanksCalAttr = [[NSAttributedString alloc]
        initWithString:kThanksCalendar
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    NSAttributedString* supportTitleAttr = [[NSAttributedString alloc]
        initWithString:kSupportTitle
            attributes:[self rtlAttrsWithFontSize:13.5 color:palette.text wrap:NO]];
    NSAttributedString* supportBodyAttr = [[NSAttributedString alloc]
        initWithString:kSupportBody
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    NSAttributedString* heartAttr = [[NSAttributedString alloc]
        initWithString:kHeartLine
            attributes:[self footerAttrsWithColor:palette.muted]];
    NSAttributedString* authorAttr = [[NSAttributedString alloc]
        initWithString:kAuthorName
            attributes:[self footerAttrsWithColor:palette.link]];

    const CGFloat titleH = MeasureAttributed(titleAttr, contentWidth).height;
    const CGFloat subtitleH = MeasureAttributed(subtitleAttr, contentWidth).height;
    const CGFloat thanksHeadH = MeasureAttributed(thanksHeadAttr, contentWidth).height;
    const CGFloat thanksFontH = MeasureAttributed(thanksFontAttr, contentWidth).height;
    const CGFloat thanksCalH = MeasureAttributed(thanksCalAttr, contentWidth).height;
    const CGFloat supportTitleH = MeasureAttributed(supportTitleAttr, innerWidth).height;
    const CGFloat supportBodyH = MeasureAttributed(supportBodyAttr, innerWidth).height;
    const CGFloat heartH = MeasureAttributed(heartAttr, contentWidth).height;
    const CGFloat authorH = MeasureAttributed(authorAttr, contentWidth).height;

    const CGFloat cardHeight =
        (kCardPad * 2.0) + supportTitleH + 3.0 + supportBodyH + 9.0 + kChipHeight;

    CGFloat contentHeight = titleH + 4.0 + subtitleH;
    contentHeight += 16.0 + 1.0 + 16.0;
    contentHeight += thanksHeadH + 4.0 + thanksFontH + 4.0 + thanksCalH;
    contentHeight += 16.0 + 1.0 + 16.0;
    contentHeight += cardHeight + 16.0;
    contentHeight += heartH + 2.0 + authorH;

    _bodyHeight = std::round(contentHeight + (kVerticalPadding * 2.0));
    return NSMakeSize(kBodyWidth + (kMargin * 2.0), _bodyHeight + (kMargin * 2.0));
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    if (ctx == nullptr) {
        return;
    }

    if (_bodyHeight <= 0.0) {
        [self preferredSize];
    }

    const ThemePalette palette = ResolveThemePalette(self.effectiveAppearance);

    const CGRect bodyRect = CGRectMake(kMargin, kMargin, kBodyWidth, _bodyHeight);
    CGPathRef bodyPath = CreateCardBubblePath(bodyRect, kCornerRadius);
    FillCardGradientPath(ctx, bodyPath, bodyRect, palette);
    CGPathRelease(bodyPath);

    const CGRect strokeBody = CGRectInset(bodyRect, 0.5, 0.5);
    NSBezierPath* borderPath = [NSBezierPath bezierPathWithRoundedRect:strokeBody
                                                               xRadius:kCornerRadius - 0.5
                                                               yRadius:kCornerRadius - 0.5];
    borderPath.lineWidth = 1.0;
    [palette.border setStroke];
    [borderPath stroke];

    const CGFloat left = kMargin + kPadding;
    const CGFloat right = kMargin + kBodyWidth - kPadding;
    const CGFloat contentWidth = right - left;
    const CGFloat innerWidth = contentWidth - (kCardPad * 2.0);
    CGFloat y = kMargin + kVerticalPadding;

    const auto drawBlock = [&](NSAttributedString* attr, CGFloat x, CGFloat w) -> CGFloat {
        const CGFloat h = MeasureAttributed(attr, w).height;
        [attr drawWithRect:NSMakeRect(x, y, w, h)
                   options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading];
        return h;
    };

    const auto drawSeparator = [&] {
        [palette.separator setStroke];
        NSBezierPath* sep = [NSBezierPath bezierPath];
        sep.lineWidth = 1.0;
        [sep moveToPoint:NSMakePoint(left, y + 0.5)];
        [sep lineToPoint:NSMakePoint(right, y + 0.5)];
        [sep stroke];
    };

    NSAttributedString* titleAttr = [[NSAttributedString alloc]
        initWithString:kTitle
            attributes:[self rtlAttrsWithFontSize:19.0 color:palette.text wrap:NO]];
    y += drawBlock(titleAttr, left, contentWidth) + 4.0;

    NSAttributedString* subtitleAttr = [[NSAttributedString alloc]
        initWithString:kSubtitle
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    y += drawBlock(subtitleAttr, left, contentWidth) + 16.0;

    drawSeparator();
    y += 1.0 + 16.0;

    NSAttributedString* thanksHeadAttr = [[NSAttributedString alloc]
        initWithString:kThanksHeading
            attributes:[self rtlAttrsWithFontSize:13.5 color:palette.text wrap:NO]];
    y += drawBlock(thanksHeadAttr, left, contentWidth) + 4.0;

    NSAttributedString* thanksFontAttr = [[NSAttributedString alloc]
        initWithString:kThanksFont
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    y += drawBlock(thanksFontAttr, left, contentWidth) + 4.0;

    NSMutableAttributedString* thanksCalAttr = [[NSMutableAttributedString alloc]
        initWithString:kThanksCalendar
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    const NSRange timeIrRange = [kThanksCalendar rangeOfString:kTimeIrLabel];
    if (timeIrRange.location != NSNotFound) {
        NSColor* linkColor = _hovered == AboutTarget::TimeIr ? palette.holiday : palette.link;
        [thanksCalAttr addAttribute:NSForegroundColorAttributeName
                              value:linkColor
                              range:timeIrRange];
    }
    const CGRect localTimeIr = SubstringRect(thanksCalAttr, kTimeIrLabel, contentWidth);
    _timeIrRect = CGRectIsEmpty(localTimeIr)
                      ? CGRectZero
                      : CGRectOffset(localTimeIr, left, y);
    y += drawBlock(thanksCalAttr, left, contentWidth) + 16.0;

    drawSeparator();
    y += 1.0 + 16.0;

    // Support inner card.
    NSAttributedString* supportTitleAttr = [[NSAttributedString alloc]
        initWithString:kSupportTitle
            attributes:[self rtlAttrsWithFontSize:13.5 color:palette.text wrap:NO]];
    NSAttributedString* supportBodyAttr = [[NSAttributedString alloc]
        initWithString:kSupportBody
            attributes:[self rtlAttrsWithFontSize:12.0 color:palette.muted wrap:YES]];
    const CGFloat supportTitleH = MeasureAttributed(supportTitleAttr, innerWidth).height;
    const CGFloat supportBodyH = MeasureAttributed(supportBodyAttr, innerWidth).height;
    const CGFloat cardHeight =
        (kCardPad * 2.0) + supportTitleH + 3.0 + supportBodyH + 9.0 + kChipHeight;

    const CGRect cardRect = CGRectMake(left, y, contentWidth, cardHeight);
    NSBezierPath* cardPath = [NSBezierPath bezierPathWithRoundedRect:cardRect
                                                             xRadius:12.0
                                                             yRadius:12.0];
    [palette.chipFill setFill];
    [cardPath fill];
    cardPath.lineWidth = 1.0;
    [palette.chipBorder setStroke];
    [cardPath stroke];

    CGFloat cardY = y + kCardPad;
    [supportTitleAttr drawWithRect:NSMakeRect(left + kCardPad, cardY, innerWidth, supportTitleH)
                           options:NSStringDrawingUsesLineFragmentOrigin |
                                   NSStringDrawingUsesFontLeading];
    cardY += supportTitleH + 3.0;
    [supportBodyAttr drawWithRect:NSMakeRect(left + kCardPad, cardY, innerWidth, supportBodyH)
                          options:NSStringDrawingUsesLineFragmentOrigin |
                                  NSStringDrawingUsesFontLeading];
    cardY += supportBodyH + 9.0;

    const CGFloat chipLeft = left + kCardPad;
    const CGFloat chipRight = right - kCardPad;
    const CGRect chipRect = CGRectMake(chipLeft, cardY, chipRight - chipLeft, kChipHeight);
    NSBezierPath* chipPath = [NSBezierPath bezierPathWithRoundedRect:chipRect
                                                             xRadius:9.0
                                                             yRadius:9.0];
    if (palette.dark) {
        [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.26] setFill];
        [chipPath fill];
    } else {
        CGPathRef chipFillPath = CreateCardBubblePath(chipRect, 9.0);
        FillCardGradientPath(ctx, chipFillPath, chipRect, palette);
        CGPathRelease(chipFillPath);
    }
    chipPath.lineWidth = 1.0;
    [palette.chipBorder setStroke];
    [chipPath stroke];

    _copyRect = CGRectMake(chipRight - 8.0 - kCopySize, cardY + ((kChipHeight - kCopySize) * 0.5),
                           kCopySize, kCopySize);

    const CGFloat numberLeft = chipLeft + 12.0;
    const CGFloat numberWidth = std::max<CGFloat>(1.0, CGRectGetMinX(_copyRect) - 10.0 - numberLeft);
    NSDictionary* cardAttrs = @{
        NSFontAttributeName : VazirmatnFont(17.0),
        NSForegroundColorAttributeName : palette.text,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentLeft, NSWritingDirectionLeftToRight,
                               NSLineBreakByClipping),
    };
    NSAttributedString* cardNumAttr =
        [[NSAttributedString alloc] initWithString:kCardDisplay attributes:cardAttrs];
    const CGFloat cardNumH = MeasureAttributed(cardNumAttr, numberWidth).height;
    [cardNumAttr
        drawWithRect:NSMakeRect(numberLeft, cardY + ((kChipHeight - cardNumH) * 0.5), numberWidth,
                                cardNumH)
             options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading];

    // Copy icon / checkmark feedback.
    const NSPoint copyCenter = NSMakePoint(CGRectGetMidX(_copyRect), CGRectGetMidY(_copyRect));
    if (_copied) {
        const CGFloat check = 4.5;
        NSBezierPath* checkPath = [NSBezierPath bezierPath];
        checkPath.lineWidth = 2.0;
        checkPath.lineCapStyle = NSLineCapStyleRound;
        checkPath.lineJoinStyle = NSLineJoinStyleRound;
        [checkPath moveToPoint:NSMakePoint(copyCenter.x - check, copyCenter.y)];
        [checkPath lineToPoint:NSMakePoint(copyCenter.x - (check * 0.2),
                                           copyCenter.y + (check * 0.8))];
        [checkPath lineToPoint:NSMakePoint(copyCenter.x + check, copyCenter.y - (check * 0.7))];
        [palette.check setStroke];
        [checkPath stroke];
    } else {
        NSColor* iconColor = _hovered == AboutTarget::Copy ? palette.holiday : palette.muted;
        const CGFloat icon = 5.0;
        const CGRect backRect =
            CGRectMake(copyCenter.x - icon, copyCenter.y - icon, icon * 1.55, icon * 1.55);
        const CGRect frontRect =
            CGRectMake(copyCenter.x - (icon * 0.55), copyCenter.y - (icon * 0.55), icon * 1.55,
                       icon * 1.55);
        NSBezierPath* backPath = [NSBezierPath bezierPathWithRoundedRect:backRect
                                                                 xRadius:2.0
                                                                 yRadius:2.0];
        backPath.lineWidth = 1.4;
        [iconColor setStroke];
        [backPath stroke];

        NSBezierPath* frontPath = [NSBezierPath bezierPathWithRoundedRect:frontRect
                                                                  xRadius:2.0
                                                                  yRadius:2.0];
        frontPath.lineWidth = 1.4;
        [[palette.cardTop colorWithAlphaComponent:0.95] setFill];
        [frontPath fill];
        [iconColor setStroke];
        [frontPath stroke];
    }

    y += cardHeight + 16.0;

    // Footer: "ساخته شده با عشق" + vector heart + author link.
    NSAttributedString* heartAttr = [[NSAttributedString alloc]
        initWithString:kHeartLine
            attributes:[self footerAttrsWithColor:palette.muted]];
    const CGSize heartSize = MeasureAttributed(heartAttr, contentWidth);
    [heartAttr drawWithRect:NSMakeRect(left, y, contentWidth, heartSize.height)
                    options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading];
    if (heartSize.width > 0.0) {
        const CGFloat glyphSize = 11.0;
        const CGFloat heartX =
            ((left + right) * 0.5) - (heartSize.width * 0.5) - 5.0 - (glyphSize * 0.5);
        DrawHeart(NSMakePoint(heartX, y + (heartSize.height * 0.5)), glyphSize, palette.holiday);
    }
    y += heartSize.height + 2.0;

    NSColor* authorColor = _hovered == AboutTarget::Author ? palette.holiday : palette.link;
    NSAttributedString* authorAttr = [[NSAttributedString alloc]
        initWithString:kAuthorName
            attributes:[self footerAttrsWithColor:authorColor]];
    const CGRect localAuthor = SubstringRect(authorAttr, kAuthorName, contentWidth);
    _authorRect = CGRectIsEmpty(localAuthor)
                      ? CGRectZero
                      : CGRectOffset(localAuthor, left, y);
    drawBlock(authorAttr, left, contentWidth);
}

- (AboutTarget)hitTestPoint:(NSPoint)point {
    if (CGRectContainsPoint(_copyRect, point)) {
        return AboutTarget::Copy;
    }
    if (CGRectContainsPoint(_timeIrRect, point)) {
        return AboutTarget::TimeIr;
    }
    if (CGRectContainsPoint(_authorRect, point)) {
        return AboutTarget::Author;
    }
    return AboutTarget::None;
}

- (void)updateHoverAtPoint:(NSPoint)point {
    const AboutTarget target = [self hitTestPoint:point];
    if (target != _hovered) {
        _hovered = target;
        [self setNeedsDisplay:YES];
    }
    if (target != AboutTarget::None) {
        [[NSCursor pointingHandCursor] set];
    } else {
        [[NSCursor arrowCursor] set];
    }
}

- (void)mouseMoved:(NSEvent*)event {
    [self updateHoverAtPoint:[self convertPoint:event.locationInWindow fromView:nil]];
}

- (void)mouseEntered:(NSEvent*)event {
    [self updateHoverAtPoint:[self convertPoint:event.locationInWindow fromView:nil]];
}

- (void)mouseExited:(NSEvent*)event {
    (void)event;
    if (_hovered != AboutTarget::None) {
        _hovered = AboutTarget::None;
        [self setNeedsDisplay:YES];
    }
    [[NSCursor arrowCursor] set];
}

- (void)copyCardNumber {
    NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
    [pasteboard clearContents];
    [pasteboard setString:kCardNumber forType:NSPasteboardTypeString];

    _copied = YES;
    [self setNeedsDisplay:YES];

    [_copyTimer invalidate];
    __weak SegahAboutView* weakSelf = self;
    _copyTimer = [NSTimer scheduledTimerWithTimeInterval:kCopyFeedbackSeconds
                                                 repeats:NO
                                                   block:^(NSTimer*) {
                                                       SegahAboutView* strongSelf = weakSelf;
                                                       if (strongSelf == nil) {
                                                           return;
                                                       }
                                                       strongSelf->_copied = NO;
                                                       strongSelf->_copyTimer = nil;
                                                       [strongSelf setNeedsDisplay:YES];
                                                   }];
}

- (void)mouseDown:(NSEvent*)event {
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    switch ([self hitTestPoint:point]) {
        case AboutTarget::Copy:
            [self copyCardNumber];
            break;
        case AboutTarget::TimeIr:
            [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:kTimeIrUrl]];
            break;
        case AboutTarget::Author:
            [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:kAuthorUrl]];
            break;
        case AboutTarget::None:
            break;
    }
}

@end

namespace segah::mac {

MacAboutWindow::MacAboutWindow() {
    const NSRect initialFrame = NSMakeRect(0, 0, 396, 460);
    panel_ = [[SegahPanel alloc] initWithContentRect:initialFrame];
    panel_.allowsKeyWindow = YES;

    NSView* container = [[NSView alloc] initWithFrame:initialFrame];
    container.autoresizesSubviews = YES;

    effectView_ = [[NSVisualEffectView alloc] initWithFrame:initialFrame];
    effectView_.material = NSVisualEffectMaterialPopover;
    effectView_.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    effectView_.state = NSVisualEffectStateActive;
    effectView_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [container addSubview:effectView_];

    view_ = [[SegahAboutView alloc] initWithFrame:initialFrame];
    view_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [container addSubview:view_];

    panel_.contentView = container;

    MacAboutWindow* self = this;
    panel_.onEscapePressed = ^{
        self->Hide();
    };
}

MacAboutWindow::~MacAboutWindow() {
    Hide();
    panel_ = nil;
    effectView_ = nil;
    view_ = nil;
}

void MacAboutWindow::RefreshAppearance() {
    if (view_ != nil) {
        [view_ setNeedsDisplay:YES];
    }
    if (effectView_ != nil) {
        [effectView_ setNeedsDisplay:YES];
    }
    if (panel_ != nil && animator_.IsVisible()) {
        [panel_ invalidateShadow];
    }
}

bool MacAboutWindow::Show(NSRect anchorScreenRect, NSScreen* screen) {
    if (panel_ == nil || view_ == nil) {
        return false;
    }
    [view_ resetState];

    NSScreen* activeScreen = screen != nil ? screen : [NSScreen mainScreen];
    const NSRect visible =
        activeScreen != nil ? activeScreen.visibleFrame : NSMakeRect(0, 0, 1440, 900);

    const NSSize panelSize = [view_ preferredSize];
    const NSRect localBounds = NSMakeRect(0, 0, panelSize.width, panelSize.height);
    panel_.contentView.frame = localBounds;
    effectView_.frame = localBounds;
    view_.frame = localBounds;
    effectView_.maskImage = [view_ makeMaskImageForSize:panelSize];

    const CGFloat anchorCenterX = NSMidX(anchorScreenRect);
    const CGFloat minX = NSMinX(visible) + 6.0;
    const CGFloat maxX = std::max(minX, NSMaxX(visible) - panelSize.width - 6.0);
    const CGFloat originX = std::clamp(anchorCenterX - (panelSize.width * 0.5), minX, maxX);

    const CGFloat topEdge = NSMinY(anchorScreenRect) - 6.0 + kMargin;
    const CGFloat originY =
        std::clamp(topEdge - panelSize.height, NSMinY(visible) + 6.0,
                   std::max(NSMinY(visible) + 6.0, NSMaxY(visible) - panelSize.height - 6.0));

    targetFrame_ =
        NSMakeRect(std::round(originX), std::round(originY), panelSize.width, panelSize.height);
    animator_.BeginShow(panel_, targetFrame_, 8.0, 170.0);
    [panel_ makeKeyAndOrderFront:nil];
    return true;
}

void MacAboutWindow::Hide() {
    if (view_ != nil) {
        [view_ resetState];
    }
    animator_.HideNow(panel_);
}

bool MacAboutWindow::ContainsScreenPoint(NSPoint screenPoint, CGFloat tolerance) const {
    if (panel_ == nil || !animator_.IsVisible()) {
        return false;
    }
    const NSRect expanded = NSInsetRect(panel_.frame, -tolerance, -tolerance);
    return NSPointInRect(screenPoint, expanded) == YES;
}

}  // namespace segah::mac
