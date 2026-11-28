#import "mac_theme.hpp"

#import <CoreText/CoreText.h>

#include <mutex>
#include <string>

namespace segah::mac {
namespace {

NSString* gRegisteredFontName = nil;
std::once_flag gFontOnce;

NSURL* LocateBundledFontURL() {
    NSURL* bundleUrl = [[NSBundle mainBundle] URLForResource:@"vazirmatn-ui-regular"
                                               withExtension:@"ttf"];
    if (bundleUrl != nil) {
        return bundleUrl;
    }

    NSString* execPath = NSBundle.mainBundle.executablePath;
    if (execPath != nil) {
        NSString* execDir = execPath.stringByDeletingLastPathComponent;
        NSArray<NSString*>* candidates = @[
            [execDir stringByAppendingPathComponent:@"../Resources/vazirmatn-ui-regular.ttf"],
            [execDir stringByAppendingPathComponent:@"resources/vazirmatn-ui-regular.ttf"],
            @"resources/vazirmatn-ui-regular.ttf",
        ];
        NSFileManager* fm = [NSFileManager defaultManager];
        for (NSString* rawPath in candidates) {
            NSString* normalized = rawPath.stringByStandardizingPath;
            if ([fm fileExistsAtPath:normalized]) {
                return [NSURL fileURLWithPath:normalized];
            }
        }
    }
    return nil;
}

}  // namespace

void RegisterBundledFont() {
    std::call_once(gFontOnce, [] {
        NSURL* fontUrl = LocateBundledFontURL();
        if (fontUrl == nil) {
            return;
        }
        CTFontManagerRegisterFontsForURL((__bridge CFURLRef)fontUrl, kCTFontManagerScopeProcess,
                                         nullptr);
        CFArrayRef descriptors =
            CTFontManagerCreateFontDescriptorsFromURL((__bridge CFURLRef)fontUrl);
        if (descriptors != nullptr) {
            if (CFArrayGetCount(descriptors) > 0) {
                CTFontDescriptorRef descriptor =
                    (CTFontDescriptorRef)CFArrayGetValueAtIndex(descriptors, 0);
                CFTypeRef name = CTFontDescriptorCopyAttribute(descriptor, kCTFontNameAttribute);
                if (name == nullptr) {
                    name = CTFontDescriptorCopyAttribute(descriptor, kCTFontFamilyNameAttribute);
                }
                if (name != nullptr && CFGetTypeID(name) == CFStringGetTypeID()) {
                    gRegisteredFontName = [(__bridge NSString*)name copy];
                }
                if (name != nullptr) {
                    CFRelease(name);
                }
            }
            CFRelease(descriptors);
        }
    });
}

NSFont* VazirmatnFont(CGFloat size) {
    RegisterBundledFont();
    if (gRegisteredFontName != nil) {
        NSFont* font = [NSFont fontWithName:gRegisteredFontName size:size];
        if (font != nil) {
            return font;
        }
    }
    NSFont* fallback = [NSFont fontWithName:@"Vazirmatn UI" size:size];
    if (fallback != nil) {
        return fallback;
    }
    return [NSFont systemFontOfSize:size weight:NSFontWeightRegular];
}

NSColor* ColorRGB(int r, int g, int b, CGFloat alpha) {
    return [NSColor colorWithSRGBRed:static_cast<CGFloat>(r) / 255.0
                               green:static_cast<CGFloat>(g) / 255.0
                                blue:static_cast<CGFloat>(b) / 255.0
                               alpha:alpha];
}

NSColor* CardTopColor() {
    return ColorRGB(255, 253, 248);
}

NSColor* CardBottomColor() {
    return ColorRGB(246, 240, 229);
}

NSColor* BorderColor() {
    return ColorRGB(221, 211, 196);
}

NSColor* TextColor() {
    return ColorRGB(37, 33, 28);
}

NSColor* MutedColor() {
    return ColorRGB(122, 110, 93);
}

NSColor* OccasionColor() {
    return ColorRGB(63, 57, 49);
}

NSColor* HolidayColor() {
    return ColorRGB(190, 43, 43);
}

NSColor* SeparatorColor() {
    return ColorRGB(231, 223, 211);
}

NSColor* LinkColor() {
    return ColorRGB(150, 94, 42);
}

NSColor* DayNumberColor() {
    return ColorRGB(168, 128, 80);
}

NSColor* ChipFillColor() {
    return ColorRGB(255, 252, 246);
}

NSColor* ChipBorderColor() {
    return ColorRGB(236, 227, 213);
}

NSColor* CheckColor() {
    return ColorRGB(45, 120, 78);
}

NSString* NSStringFromWide(const std::wstring& text) {
    if (text.empty()) {
        return @"";
    }
    return [[NSString alloc] initWithBytes:text.data()
                                    length:text.size() * sizeof(wchar_t)
                                  encoding:NSUTF32LittleEndianStringEncoding];
}

NSURL* GoogleSearchURL(const std::wstring& text) {
    NSString* query = NSStringFromWide(text);
    const char* utf8 = query.UTF8String;
    if (utf8 == nullptr) {
        return [NSURL URLWithString:@"https://www.google.com/search?q="];
    }
    static constexpr char kHexDigits[] = "0123456789ABCDEF";
    std::string encoded = "https://www.google.com/search?q=";
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8); *p != '\0'; ++p) {
        const unsigned char byte = *p;
        if ((byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
            (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' || byte == '.' ||
            byte == '~') {
            encoded.push_back(static_cast<char>(byte));
        } else if (byte == ' ') {
            encoded.push_back('+');
        } else {
            encoded.push_back('%');
            encoded.push_back(kHexDigits[byte / 16]);
            encoded.push_back(kHexDigits[byte % 16]);
        }
    }
    return [NSURL URLWithString:[NSString stringWithUTF8String:encoded.c_str()]];
}

void FillCardGradient(CGContextRef context, CGRect rect, CGFloat radius) {
    CGContextSaveGState(context);
    CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, nullptr);
    CGContextAddPath(context, path);
    CGContextClip(context);

    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    NSArray* colors = @[
        (__bridge id)CardTopColor().CGColor,
        (__bridge id)CardBottomColor().CGColor,
    ];
    const CGFloat locations[2] = {0.0, 1.0};
    CGGradientRef gradient =
        CGGradientCreateWithColors(space, (__bridge CFArrayRef)colors, locations);
    if (gradient != nullptr) {
        CGContextDrawLinearGradient(context, gradient, CGPointMake(CGRectGetMinX(rect), CGRectGetMinY(rect)),
                                    CGPointMake(CGRectGetMinX(rect), CGRectGetMaxY(rect)), 0);
        CGGradientRelease(gradient);
    }
    CGColorSpaceRelease(space);
    CGPathRelease(path);
    CGContextRestoreGState(context);
}

NSParagraphStyle* MakeParagraphStyle(NSTextAlignment alignment, NSWritingDirection direction,
                                     NSLineBreakMode lineBreak, CGFloat lineHeightMultiple) {
    NSMutableParagraphStyle* style = [[NSMutableParagraphStyle alloc] init];
    style.alignment = alignment;
    style.baseWritingDirection = direction;
    style.lineBreakMode = lineBreak;
    if (lineHeightMultiple > 0.0) {
        style.lineHeightMultiple = lineHeightMultiple;
    }
    return style;
}

NSImage* CreateMenuBarCalendarIcon() {
    const NSSize size = NSMakeSize(16.0, 16.0);
    NSImage* image = [NSImage imageWithSize:size
                                    flipped:YES
                             drawingHandler:^BOOL(NSRect) {
                                 [[NSColor blackColor] setStroke];
                                 [[NSColor blackColor] setFill];

                                 // Outer rounded calendar frame matching resources/segah.png.
                                 NSBezierPath* frame =
                                     [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(1.5, 3.0, 13.0, 11.5)
                                                                     xRadius:2.2
                                                                     yRadius:2.2];
                                 frame.lineWidth = 1.4;
                                 [frame stroke];

                                 // Top binding rings.
                                 NSBezierPath* leftRing =
                                     [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(4.3, 1.0, 1.5, 3.4)
                                                                     xRadius:0.75
                                                                     yRadius:0.75];
                                 [leftRing fill];

                                 NSBezierPath* rightRing =
                                     [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(10.2, 1.0, 1.5, 3.4)
                                                                     xRadius:0.75
                                                                     yRadius:0.75];
                                 [rightRing fill];

                                 // Header separator line.
                                 NSBezierPath* divider = [NSBezierPath bezierPath];
                                 divider.lineWidth = 1.2;
                                 [divider moveToPoint:NSMakePoint(1.5, 6.4)];
                                 [divider lineToPoint:NSMakePoint(14.5, 6.4)];
                                 [divider stroke];

                                 // Subtle filled body block echoing the teal block in segah.png.
                                 NSBezierPath* body =
                                     [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(3.4, 8.2, 9.2, 4.4)
                                                                     xRadius:0.9
                                                                     yRadius:0.9];
                                 [[NSColor colorWithWhite:0.0 alpha:0.35] setFill];
                                 [body fill];
                                 return YES;
                             }];
    [image setTemplate:YES];
    return image;
}

}  // namespace segah::mac
