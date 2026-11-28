#import "popover_window.hpp"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "calendar/jalali.hpp"
#include "mac_theme.hpp"

namespace {

using segah::Occasion;
using segah::PopoverContent;
using namespace segah::mac;

struct DateRow {
    NSString* date = nil;
    NSString* month = nil;
};

struct EventRowLayout {
    NSAttributedString* text = nil;
    CGRect rect = CGRectZero;
    CGFloat firstLineCenter = 0.0;
    bool holiday = false;
    std::wstring url;
    std::wstring rawText;
};

constexpr CGFloat kMargin = 10.0;
constexpr CGFloat kPadding = 15.0;
constexpr CGFloat kMinBodyWidth = 248.0;
constexpr CGFloat kMaxBodyWidth = 340.0;
constexpr CGFloat kRowHeight = 29.0;
constexpr CGFloat kArrowWidth = 14.0;
constexpr CGFloat kArrowHeight = 8.0;
constexpr CGFloat kCornerRadius = 15.0;
constexpr CGFloat kAnchorGap = 4.0;
constexpr CGFloat kSeparatorGap = 6.0;
constexpr CGFloat kHeaderGap = 7.0;
constexpr CGFloat kHolidayHeight = 21.0;
constexpr CGFloat kHolidayGap = 3.0;
constexpr CGFloat kNoteGap = 7.0;
constexpr CGFloat kBulletSpace = 13.0;
constexpr CGFloat kEventGap = 3.0;
constexpr CGFloat kAboutHeight = 26.0;
constexpr CGFloat kAboutGap = 14.0;
constexpr CGFloat kAboutTopGap = 7.0;
constexpr CGFloat kAboutBottomGap = 12.0;

NSString* const kAboutRowText = @"درباره سه‌گاه";
NSString* const kHolidayNoteText = @"امروز تعطیل است";
NSString* const kOfflineNoteText =
    @"داده‌های time.ir دریافت نشده است؛ تاریخ‌ها تقریبی و با دقت کمتر محاسبه شده‌اند.";

CGSize MeasureSingleLine(NSString* text, NSDictionary<NSAttributedStringKey, id>* attrs) {
    if (text == nil || text.length == 0) {
        return CGSizeZero;
    }
    const NSRect bounds =
        [text boundingRectWithSize:NSMakeSize(4096.0, 4096.0)
                           options:NSStringDrawingUsesLineFragmentOrigin |
                                   NSStringDrawingUsesFontLeading
                        attributes:attrs];
    return CGSizeMake(std::ceil(bounds.size.width), std::ceil(bounds.size.height));
}

CGSize MeasureWrapped(NSAttributedString* attr, CGFloat maxWidth) {
    const NSRect bounds = [attr boundingRectWithSize:NSMakeSize(maxWidth, 4096.0)
                                             options:NSStringDrawingUsesLineFragmentOrigin |
                                                     NSStringDrawingUsesFontLeading];
    return CGSizeMake(std::ceil(bounds.size.width), std::ceil(bounds.size.height + 1.0));
}

}  // namespace

@interface SegahPopoverView : NSView {
    PopoverContent _content;
    CGFloat _bodyLeft;
    CGFloat _bodyTop;
    CGFloat _bodyWidth;
    CGFloat _bodyHeight;
    CGFloat _arrowCenter;
    std::vector<EventRowLayout> _events;
    CGRect _aboutRect;
    int _hoveredLink;
    BOOL _hoveredAbout;
    NSTrackingArea* _trackingArea;
    std::function<void()> _aboutHandler;
    std::function<void()> _linkOpenedHandler;
}

- (NSSize)configureWithContent:(const PopoverContent&)content
                maxScreenWidth:(CGFloat)maxScreenWidth;
- (void)setArrowCenter:(CGFloat)arrowCenter;
- (NSImage*)makeMaskImageForSize:(NSSize)size;
- (void)setAboutHandler:(std::function<void()>)handler;
- (void)setLinkOpenedHandler:(std::function<void()>)handler;
- (void)clearHover;

@end

@implementation SegahPopoverView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        _hoveredLink = -1;
        _hoveredAbout = NO;
    }
    return self;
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
    const CGRect bodyRect = CGRectMake(_bodyLeft, _bodyTop, _bodyWidth, _bodyHeight);
    return CreateCardMaskImage(size, bodyRect, kCornerRadius, _arrowCenter, kArrowWidth,
                               kArrowHeight);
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

- (void)setArrowCenter:(CGFloat)arrowCenter {
    _arrowCenter = arrowCenter;
    [self setNeedsDisplay:YES];
}

- (void)setAboutHandler:(std::function<void()>)handler {
    _aboutHandler = std::move(handler);
}

- (void)setLinkOpenedHandler:(std::function<void()>)handler {
    _linkOpenedHandler = std::move(handler);
}

- (void)clearHover {
    if (_hoveredLink != -1 || _hoveredAbout) {
        _hoveredLink = -1;
        _hoveredAbout = NO;
        [self setNeedsDisplay:YES];
    }
}

- (NSSize)configureWithContent:(const PopoverContent&)content
                maxScreenWidth:(CGFloat)maxScreenWidth {
    _content = content;
    _events.clear();
    _hoveredLink = -1;
    _hoveredAbout = NO;

    const CGFloat bodyWidth =
        std::min(kMaxBodyWidth, std::max(kMinBodyWidth, maxScreenWidth - (kMargin * 4.0)));

    NSDictionary* weekdayAttrs = @{
        NSFontAttributeName : VazirmatnFont(18.0),
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                               NSLineBreakByClipping),
    };
    CGFloat headerHeight = 26.0;
    NSString* weekdayStr = NSStringFromWide(content.weekday);
    if (weekdayStr.length > 0) {
        const CGSize sz = MeasureSingleLine(weekdayStr, weekdayAttrs);
        if (sz.height > 0.0) {
            headerHeight = sz.height;
        }
    }

    const int dateRowCount = content.hasHijri ? 3 : 2;

    CGFloat noteHeight = 0.0;
    if (!content.fromApi) {
        NSAttributedString* noteAttr = [[NSAttributedString alloc]
            initWithString:kOfflineNoteText
                attributes:@{
                    NSFontAttributeName : VazirmatnFont(11.5),
                    NSParagraphStyleAttributeName : MakeParagraphStyle(
                        NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                        NSLineBreakByWordWrapping, 1.15),
                }];
        noteHeight = MeasureWrapped(noteAttr, bodyWidth - (kPadding * 2.0)).height;
    }

    NSFont* occasionFont = VazirmatnFont(12.0);
    NSParagraphStyle* occasionStyle = MakeParagraphStyle(
        NSTextAlignmentRight, NSWritingDirectionRightToLeft, NSLineBreakByWordWrapping, 1.15);
    const CGFloat eventTextWidth = bodyWidth - (kPadding * 2.0) - kBulletSpace;
    const CGFloat firstLineCenter = std::max<CGFloat>(7.0, occasionFont.ascender * 0.92);

    CGFloat eventsHeight = 0.0;
    for (const Occasion& occasion : content.occasions) {
        if (occasion.text.empty()) {
            continue;
        }
        NSString* str = NSStringFromWide(occasion.text);
        NSAttributedString* attr = [[NSAttributedString alloc]
            initWithString:str
                attributes:@{
                    NSFontAttributeName : occasionFont,
                    NSParagraphStyleAttributeName : occasionStyle,
                }];
        const CGFloat h = std::max<CGFloat>(20.0, MeasureWrapped(attr, eventTextWidth).height);
        EventRowLayout row;
        row.text = attr;
        row.rect = CGRectMake(0.0, 0.0, bodyWidth - (kPadding * 2.0), h);
        row.firstLineCenter = firstLineCenter;
        row.holiday = occasion.holiday;
        row.url = occasion.url;
        row.rawText = occasion.text;
        eventsHeight += h;
        _events.push_back(std::move(row));
    }
    if (_events.size() > 1) {
        eventsHeight += kEventGap * static_cast<CGFloat>(_events.size() - 1);
    }

    CGFloat contentHeight = headerHeight + kHeaderGap + (dateRowCount * kRowHeight);
    if (content.holiday) {
        contentHeight += kHolidayGap + kHolidayHeight;
    }
    if (noteHeight > 0.0) {
        contentHeight += kNoteGap + noteHeight;
    }
    if (!_events.empty()) {
        contentHeight += kSeparatorGap + 1.0 + kPadding + eventsHeight;
    }
    contentHeight += kAboutGap + 1.0 + kAboutTopGap + kAboutHeight + kAboutBottomGap;

    _bodyLeft = kMargin;
    _bodyTop = kMargin + kArrowHeight;
    _bodyWidth = bodyWidth;
    _bodyHeight = std::max<CGFloat>(kPadding + contentHeight, (kPadding * 2.0) + kRowHeight);
    _arrowCenter = _bodyLeft + (_bodyWidth * 0.5);

    const CGFloat totalWidth = _bodyWidth + (kMargin * 2.0);
    const CGFloat totalHeight = kMargin + kArrowHeight + _bodyHeight + kMargin;
    [self setNeedsDisplay:YES];
    return NSMakeSize(std::ceil(totalWidth), std::ceil(totalHeight));
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    if (ctx == nullptr) {
        return;
    }

    const ThemePalette palette = ResolveThemePalette(self.effectiveAppearance);

    // Unified rounded card + upward speech-bubble arrow so translucent gradient
    // fills and borders join with zero double-blended seam.
    const CGRect bodyRect = CGRectMake(_bodyLeft, _bodyTop, _bodyWidth, _bodyHeight);
    const CGRect gradientBounds =
        CGRectMake(_bodyLeft, _bodyTop - kArrowHeight, _bodyWidth, _bodyHeight + kArrowHeight);
    CGPathRef bubblePath = CreateCardBubblePath(bodyRect, kCornerRadius, _arrowCenter, kArrowWidth,
                                                kArrowHeight);
    FillCardGradientPath(ctx, bubblePath, gradientBounds, palette);
    CGPathRelease(bubblePath);

    // Stroke 0.5 pt inside the mask contour so hairline edges stay crisp on 1x/2x.
    const CGRect strokeBody = CGRectInset(bodyRect, 0.5, 0.5);
    CGPathRef strokePath = CreateCardBubblePath(strokeBody, kCornerRadius - 0.5, _arrowCenter,
                                                kArrowWidth - 0.5, kArrowHeight - 0.5);
    CGContextSaveGState(ctx);
    CGContextAddPath(ctx, strokePath);
    CGContextSetStrokeColorWithColor(ctx, palette.border.CGColor);
    CGContextSetLineWidth(ctx, 1.0);
    CGContextSetLineJoin(ctx, kCGLineJoinRound);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);
    CGPathRelease(strokePath);

    const CGFloat left = _bodyLeft + kPadding;
    const CGFloat right = _bodyLeft + _bodyWidth - kPadding;

    // Build date rows.
    std::vector<DateRow> rows;
    rows.push_back({NSStringFromWide(segah::ToPersianDigits(segah::FormatDate(_content.jalali))),
                    NSStringFromWide(_content.jalaliMonthName)});
    rows.push_back({NSStringFromWide(segah::ToPersianDigits(segah::FormatDate(_content.gregorian))),
                    NSStringFromWide(_content.gregorianMonthName)});
    if (_content.hasHijri) {
        rows.push_back({NSStringFromWide(segah::ToPersianDigits(segah::FormatDate(_content.hijri))),
                        NSStringFromWide(_content.hijriMonthName)});
    }

    NSFont* dateFont = VazirmatnFont(16.0);
    NSFont* monthFont = VazirmatnFont(16.0);
    NSFont* weekdayFont = VazirmatnFont(18.0);
    NSFont* holidayFont = VazirmatnFont(12.5);
    NSFont* aboutFont = VazirmatnFont(12.5);
    NSFont* dayFont = VazirmatnFont(54.0);
    NSFont* noteFont = VazirmatnFont(11.5);

    NSDictionary* dateAttrs = @{
        NSFontAttributeName : dateFont,
        NSForegroundColorAttributeName : palette.text,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionLeftToRight,
                               NSLineBreakByClipping),
    };
    NSDictionary* monthAttrs = @{
        NSFontAttributeName : monthFont,
        NSForegroundColorAttributeName : palette.text,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                               NSLineBreakByClipping),
    };
    NSDictionary* weekdayAttrs = @{
        NSFontAttributeName : weekdayFont,
        NSForegroundColorAttributeName : _content.holiday ? palette.holiday : palette.text,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                               NSLineBreakByClipping),
    };
    NSDictionary* holidayAttrs = @{
        NSFontAttributeName : holidayFont,
        NSForegroundColorAttributeName : palette.holiday,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                               NSLineBreakByClipping),
    };
    NSDictionary* dayAttrs = @{
        NSFontAttributeName : dayFont,
        NSForegroundColorAttributeName : _content.holiday ? palette.holiday : palette.dayNumber,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentCenter, NSWritingDirectionLeftToRight,
                               NSLineBreakByClipping),
    };

    wchar_t dayBuf[16]{};
    std::swprintf(dayBuf, std::size(dayBuf), L"%d", _content.jalali.day);
    NSString* dayText = NSStringFromWide(segah::ToPersianDigits(dayBuf));
    const CGSize daySize = MeasureSingleLine(dayText, dayAttrs);

    const CGFloat dayColumnGap = 6.0;
    const CGFloat dayColumnWidth = (daySize.width > 0.0 ? daySize.width : 24.0) + dayColumnGap;
    const CGFloat contentLeft = left + dayColumnWidth;
    const CGFloat dateColumnWidth = 96.0;
    const CGFloat columnGap = 8.0;
    const CGFloat monthColumnWidth =
        std::max<CGFloat>(1.0, (_bodyWidth - (kPadding * 2.0)) - dayColumnWidth - dateColumnWidth -
                                   columnGap);
    const CGFloat dateLeft = right - dateColumnWidth;
    const CGFloat monthRight = dateLeft - columnGap;
    const CGFloat monthLeft = monthRight - monthColumnWidth;

    const CGFloat blockTop = _bodyTop + kPadding;
    CGFloat rowTop = blockTop;

    NSString* weekdayStr = NSStringFromWide(_content.weekday);
    CGFloat headerHeight = 26.0;
    if (weekdayStr.length > 0) {
        const CGSize sz = MeasureSingleLine(weekdayStr, weekdayAttrs);
        if (sz.height > 0.0) {
            headerHeight = sz.height;
        }
        [weekdayStr drawWithRect:NSMakeRect(contentLeft, rowTop, right - contentLeft, headerHeight)
                         options:NSStringDrawingUsesLineFragmentOrigin |
                                 NSStringDrawingUsesFontLeading
                      attributes:weekdayAttrs];
    }
    rowTop += headerHeight;

    if (_content.holiday) {
        rowTop += kHolidayGap;
        const CGSize holidaySz = MeasureSingleLine(kHolidayNoteText, holidayAttrs);
        const CGFloat holidayY = rowTop + std::max<CGFloat>(0.0, (kHolidayHeight - holidaySz.height) * 0.5);
        [kHolidayNoteText drawWithRect:NSMakeRect(contentLeft, holidayY, right - contentLeft, kHolidayHeight)
                               options:NSStringDrawingUsesLineFragmentOrigin |
                                       NSStringDrawingUsesFontLeading
                            attributes:holidayAttrs];
        rowTop += kHolidayHeight;
    }

    rowTop += kHeaderGap;

    const CGFloat dateLineHeight = MeasureSingleLine(@"۱۴۰۵/۰۹/۰۶", dateAttrs).height;
    const CGFloat monthLineHeight = MeasureSingleLine(@"جمادی الثانیه", monthAttrs).height;

    for (const DateRow& row : rows) {
        const CGFloat dateY = rowTop + std::max<CGFloat>(0.0, (kRowHeight - dateLineHeight) * 0.5);
        const CGFloat monthY = rowTop + std::max<CGFloat>(0.0, (kRowHeight - monthLineHeight) * 0.5);
        [row.date drawWithRect:NSMakeRect(dateLeft, dateY, dateColumnWidth, kRowHeight)
                       options:NSStringDrawingUsesLineFragmentOrigin |
                               NSStringDrawingUsesFontLeading
                    attributes:dateAttrs];
        [row.month drawWithRect:NSMakeRect(monthLeft, monthY, monthColumnWidth, kRowHeight)
                        options:NSStringDrawingUsesLineFragmentOrigin |
                                NSStringDrawingUsesFontLeading
                     attributes:monthAttrs];
        rowTop += kRowHeight;
    }

    const CGFloat datesBottom = rowTop;

    if (!_content.fromApi) {
        rowTop += kNoteGap;
        NSDictionary* noteAttrs = @{
            NSFontAttributeName : noteFont,
            NSForegroundColorAttributeName : palette.link,
            NSParagraphStyleAttributeName :
                MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                                   NSLineBreakByWordWrapping, 1.15),
        };
        NSAttributedString* noteAttr =
            [[NSAttributedString alloc] initWithString:kOfflineNoteText attributes:noteAttrs];
        const CGFloat noteH = MeasureWrapped(noteAttr, right - left).height;
        [noteAttr drawWithRect:NSMakeRect(left, rowTop, right - left, noteH)
                       options:NSStringDrawingUsesLineFragmentOrigin |
                               NSStringDrawingUsesFontLeading];
        rowTop += noteH;
    }

    // Center the large Jalali day number in the free whitespace band on the left.
    CGFloat textLeftEdge = right;
    if (weekdayStr.length > 0) {
        textLeftEdge = std::min(textLeftEdge, right - MeasureSingleLine(weekdayStr, weekdayAttrs).width);
    }
    for (const DateRow& row : rows) {
        textLeftEdge = std::min(textLeftEdge, right - MeasureSingleLine(row.date, dateAttrs).width);
        textLeftEdge =
            std::min(textLeftEdge, monthRight - MeasureSingleLine(row.month, monthAttrs).width);
    }
    textLeftEdge = std::max(textLeftEdge, contentLeft);
    const CGFloat dayBandWidth = std::max(daySize.width, textLeftEdge - dayColumnGap - left);
    const CGFloat dayTop = blockTop + std::max<CGFloat>(0.0, (datesBottom - blockTop - daySize.height) * 0.5);
    [dayText drawWithRect:NSMakeRect(left, dayTop, dayBandWidth, std::max<CGFloat>(daySize.height, 1.0))
                  options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading
               attributes:dayAttrs];

    // Occasions list.
    if (!_events.empty()) {
        rowTop += kSeparatorGap;
        [palette.separator setStroke];
        NSBezierPath* sep = [NSBezierPath bezierPath];
        sep.lineWidth = 1.0;
        [sep moveToPoint:NSMakePoint(left, rowTop + 0.5)];
        [sep lineToPoint:NSMakePoint(right, rowTop + 0.5)];
        [sep stroke];
        rowTop += 1.0 + kPadding;

        const CGFloat bulletRadius = 1.9;
        const CGFloat bulletX = right - bulletRadius - 2.0;

        for (size_t i = 0; i < _events.size(); ++i) {
            EventRowLayout& event = _events[i];
            const bool hovered = static_cast<int>(i) == _hoveredLink;
            NSColor* color = (event.holiday || hovered) ? palette.holiday : palette.occasion;

            NSMutableAttributedString* styled =
                [[NSMutableAttributedString alloc] initWithAttributedString:event.text];
            [styled addAttribute:NSForegroundColorAttributeName
                           value:color
                           range:NSMakeRange(0, styled.length)];

            const CGFloat textWidth = (right - left) - kBulletSpace;
            [styled drawWithRect:NSMakeRect(left, rowTop, textWidth, event.rect.size.height)
                         options:NSStringDrawingUsesLineFragmentOrigin |
                                 NSStringDrawingUsesFontLeading];

            [color setFill];
            const CGRect dotRect = CGRectMake(
                bulletX - bulletRadius, rowTop + event.firstLineCenter - bulletRadius,
                bulletRadius * 2.0, bulletRadius * 2.0);
            [[NSBezierPath bezierPathWithOvalInRect:dotRect] fill];

            event.rect = CGRectMake(left, rowTop, right - left, event.rect.size.height);
            rowTop += event.rect.size.height + kEventGap;
        }
    }

    // Footer separator + About row.
    rowTop += kAboutGap;
    [palette.separator setStroke];
    NSBezierPath* footerSep = [NSBezierPath bezierPath];
    footerSep.lineWidth = 1.0;
    [footerSep moveToPoint:NSMakePoint(left, rowTop + 0.5)];
    [footerSep lineToPoint:NSMakePoint(right, rowTop + 0.5)];
    [footerSep stroke];
    rowTop += 1.0 + kAboutTopGap;

    NSDictionary* aboutAttrs = @{
        NSFontAttributeName : aboutFont,
        NSForegroundColorAttributeName : _hoveredAbout ? palette.holiday : palette.link,
        NSParagraphStyleAttributeName :
            MakeParagraphStyle(NSTextAlignmentRight, NSWritingDirectionRightToLeft,
                               NSLineBreakByClipping),
    };
    const CGSize aboutSz = MeasureSingleLine(kAboutRowText, aboutAttrs);
    const CGFloat aboutY = rowTop + std::max<CGFloat>(0.0, (kAboutHeight - aboutSz.height) * 0.5);
    [kAboutRowText drawWithRect:NSMakeRect(left, aboutY, right - left, kAboutHeight)
                        options:NSStringDrawingUsesLineFragmentOrigin |
                                NSStringDrawingUsesFontLeading
                     attributes:aboutAttrs];

    const CGFloat aboutHitWidth = std::max<CGFloat>(1.0, aboutSz.width + 4.0);
    _aboutRect = CGRectMake(right - aboutHitWidth, rowTop, aboutHitWidth, kAboutHeight);
}

- (int)hitTestEventAtPoint:(NSPoint)point {
    for (size_t i = 0; i < _events.size(); ++i) {
        if (CGRectContainsPoint(_events[i].rect, point)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

- (void)updateHoverForPoint:(NSPoint)point {
    const int hit = [self hitTestEventAtPoint:point];
    const BOOL overAbout = CGRectContainsPoint(_aboutRect, point) ? YES : NO;
    if (hit != _hoveredLink || overAbout != _hoveredAbout) {
        _hoveredLink = hit;
        _hoveredAbout = overAbout;
        [self setNeedsDisplay:YES];
    }
    if (hit >= 0 || overAbout) {
        [[NSCursor pointingHandCursor] set];
    } else {
        [[NSCursor arrowCursor] set];
    }
}

- (void)mouseMoved:(NSEvent*)event {
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    [self updateHoverForPoint:point];
}

- (void)mouseEntered:(NSEvent*)event {
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    [self updateHoverForPoint:point];
}

- (void)mouseExited:(NSEvent*)event {
    (void)event;
    [self clearHover];
    [[NSCursor arrowCursor] set];
}

- (void)mouseDown:(NSEvent*)event {
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    if (CGRectContainsPoint(_aboutRect, point)) {
        if (_aboutHandler) {
            _aboutHandler();
        }
        return;
    }
    const int hit = [self hitTestEventAtPoint:point];
    if (hit >= 0 && static_cast<size_t>(hit) < _events.size()) {
        const EventRowLayout& row = _events[static_cast<size_t>(hit)];
        NSURL* url = nil;
        if (!row.url.empty()) {
            url = [NSURL URLWithString:NSStringFromWide(row.url)];
        }
        if (url == nil) {
            url = GoogleSearchURL(row.rawText);
        }
        if (url != nil) {
            [[NSWorkspace sharedWorkspace] openURL:url];
            if (_linkOpenedHandler) {
                _linkOpenedHandler();
            }
        }
    }
}

@end

namespace segah::mac {

MacPopoverWindow::MacPopoverWindow() {
    const NSRect initialFrame = NSMakeRect(0, 0, 360, 200);
    panel_ = [[SegahPanel alloc] initWithContentRect:initialFrame];
    panel_.allowsKeyWindow = NO;

    NSView* container = [[NSView alloc] initWithFrame:initialFrame];
    container.autoresizesSubviews = YES;

    effectView_ = [[NSVisualEffectView alloc] initWithFrame:initialFrame];
    effectView_.material = NSVisualEffectMaterialPopover;
    effectView_.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    effectView_.state = NSVisualEffectStateActive;
    effectView_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [container addSubview:effectView_];

    view_ = [[SegahPopoverView alloc] initWithFrame:initialFrame];
    view_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [container addSubview:view_];

    panel_.contentView = container;
}

MacPopoverWindow::~MacPopoverWindow() {
    HideNow();
    panel_ = nil;
    effectView_ = nil;
    view_ = nil;
}

void MacPopoverWindow::RefreshAppearance() {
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

void MacPopoverWindow::SetAboutHandler(std::function<void()> handler) {
    aboutHandler_ = std::move(handler);
    [view_ setAboutHandler:aboutHandler_];
}

void MacPopoverWindow::SetLinkOpenedHandler(std::function<void()> handler) {
    linkOpenedHandler_ = std::move(handler);
    [view_ setLinkOpenedHandler:linkOpenedHandler_];
}

NSRect MacPopoverWindow::LayoutAndPrepare(const PopoverContent& content, NSRect anchorScreenRect,
                                          NSScreen* screen) {
    NSScreen* activeScreen = screen != nil ? screen : [NSScreen mainScreen];
    const NSRect visible =
        activeScreen != nil ? activeScreen.visibleFrame : NSMakeRect(0, 0, 1440, 900);

    const NSSize panelSize = [view_ configureWithContent:content
                                          maxScreenWidth:visible.size.width];
    const NSRect localBounds = NSMakeRect(0, 0, panelSize.width, panelSize.height);
    panel_.contentView.frame = localBounds;
    effectView_.frame = localBounds;
    view_.frame = localBounds;

    const CGFloat anchorCenterX = NSMidX(anchorScreenRect);
    const CGFloat minX = NSMinX(visible) + 4.0;
    const CGFloat maxX = std::max(minX, NSMaxX(visible) - panelSize.width - 4.0);
    const CGFloat originX = std::clamp(anchorCenterX - (panelSize.width * 0.5), minX, maxX);

    // Anchor just below the menu bar status button (Cocoa Y grows upward).
    const CGFloat topEdge = NSMinY(anchorScreenRect) - kAnchorGap + kMargin;
    const CGFloat originY =
        std::max(NSMinY(visible) + 4.0, topEdge - panelSize.height);

    const CGFloat leftArrowLimit = kMargin + kCornerRadius + (kArrowWidth * 0.5);
    const CGFloat rightArrowLimit =
        panelSize.width - kMargin - kCornerRadius - (kArrowWidth * 0.5);
    const CGFloat arrowCenter =
        std::clamp(anchorCenterX - originX, leftArrowLimit, rightArrowLimit);
    [view_ setArrowCenter:arrowCenter];
    effectView_.maskImage = [view_ makeMaskImageForSize:panelSize];

    return NSMakeRect(std::round(originX), std::round(originY), panelSize.width, panelSize.height);
}

bool MacPopoverWindow::Show(const PopoverContent& content, NSRect anchorScreenRect,
                            NSScreen* screen) {
    if (panel_ == nil || content.jalali.year == 0) {
        return false;
    }
    lastContent_ = content;
    lastAnchor_ = anchorScreenRect;
    targetFrame_ = LayoutAndPrepare(content, anchorScreenRect, screen);
    animator_.BeginShow(panel_, targetFrame_, 6.0, 125.0);
    return true;
}

bool MacPopoverWindow::Update(const PopoverContent& content, NSRect anchorScreenRect,
                              NSScreen* screen) {
    if (panel_ == nil || content.jalali.year == 0 || !animator_.IsVisible()) {
        return false;
    }
    lastContent_ = content;
    lastAnchor_ = anchorScreenRect;
    targetFrame_ = LayoutAndPrepare(content, anchorScreenRect, screen);
    animator_.UpdateTargetFrame(targetFrame_);
    return true;
}

void MacPopoverWindow::Hide() {
    if (!animator_.IsVisible()) {
        return;
    }
    [view_ clearHover];
    animator_.BeginHide(panel_, targetFrame_, 6.0, 85.0);
}

void MacPopoverWindow::HideNow() {
    [view_ clearHover];
    animator_.HideNow(panel_);
}

bool MacPopoverWindow::ContainsScreenPoint(NSPoint screenPoint, CGFloat tolerance) const {
    if (panel_ == nil || !animator_.IsVisible()) {
        return false;
    }
    const NSRect expanded = NSInsetRect(panel_.frame, -tolerance, -tolerance);
    return NSPointInRect(screenPoint, expanded) == YES;
}

}  // namespace segah::mac
