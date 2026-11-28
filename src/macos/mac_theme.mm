#import "mac_theme.hpp"

#import <CoreText/CoreText.h>

#include <algorithm>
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

NSColor* ColorRGB(int r, int g, int b, CGFloat alpha = 1.0) {
    return [NSColor colorWithSRGBRed:static_cast<CGFloat>(r) / 255.0
                               green:static_cast<CGFloat>(g) / 255.0
                                blue:static_cast<CGFloat>(b) / 255.0
                               alpha:alpha];
}

NSColor* ResolveSystemAccentSRGB(NSAppearance* appearance) {
    __block NSColor* resolved = nil;
    NSAppearance* active = appearance != nil ? appearance : NSApp.effectiveAppearance;
    if (active != nil) {
        [active performAsCurrentDrawingAppearance:^{
            resolved = [[NSColor controlAccentColor]
                colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        }];
    }
    if (resolved == nil) {
        resolved = [[NSColor controlAccentColor] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    }
    if (resolved == nil) {
        // Fallback to Segah's signature warm amber when system accent cannot be resolved.
        resolved = ColorRGB(168, 128, 80);
    }
    return resolved;
}

NSColor* BlendSRGB(NSColor* base, NSColor* tint, CGFloat fraction, CGFloat alpha) {
    NSColor* b = [base colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    NSColor* t = [tint colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (b == nil || t == nil) {
        return [base colorWithAlphaComponent:alpha];
    }
    const CGFloat f = std::clamp<CGFloat>(fraction, 0.0, 1.0);
    const CGFloat r = (b.redComponent * (1.0 - f)) + (t.redComponent * f);
    const CGFloat g = (b.greenComponent * (1.0 - f)) + (t.greenComponent * f);
    const CGFloat bl = (b.blueComponent * (1.0 - f)) + (t.blueComponent * f);
    return [NSColor colorWithSRGBRed:r green:g blue:bl alpha:alpha];
}

// Adjusts macOS's system accent color so links and the large day number stay
// legible and balanced in both Light Mode and Dark Mode (even for yellow or
// graphite desktop accents).
NSColor* AdaptiveAccentTextColor(NSColor* accent, bool dark, CGFloat alpha = 1.0) {
    NSColor* srgb = [accent colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (srgb == nil) {
        return dark ? ColorRGB(218, 174, 118, alpha) : ColorRGB(150, 94, 42, alpha);
    }
    CGFloat h = 0.0;
    CGFloat s = 0.0;
    CGFloat b = 0.0;
    CGFloat a = 1.0;
    [srgb getHue:&h saturation:&s brightness:&b alpha:&a];

    if (dark) {
        b = std::max<CGFloat>(b, 0.96);
        if (s > 0.12) {
            s = std::clamp<CGFloat>(s, 0.36, 0.64);
        }
    } else {
        b = std::min<CGFloat>(b, 0.62);
        if (s > 0.15) {
            s = std::clamp<CGFloat>(s, 0.48, 0.88);
        }
    }
    return [NSColor colorWithHue:h saturation:s brightness:b alpha:alpha];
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

bool IsDarkAppearance(NSAppearance* appearance) {
    NSAppearance* active = appearance != nil ? appearance : NSApp.effectiveAppearance;
    if (active == nil) {
        return false;
    }
    NSAppearanceName match = [active bestMatchFromAppearancesWithNames:@[
        NSAppearanceNameAqua,
        NSAppearanceNameDarkAqua,
    ]];
    return [match isEqualToString:NSAppearanceNameDarkAqua] == YES;
}

ThemePalette ResolveThemePalette(NSAppearance* appearance) {
    const bool dark = IsDarkAppearance(appearance);
    NSColor* accent = ResolveSystemAccentSRGB(appearance);

    ThemePalette palette;
    palette.dark = dark;

    if (dark) {
        // Deep translucent frosted surface tinted subtly by macOS desktop accent
        // so the behind-window wallpaper vibrancy blends naturally.
        palette.cardTop = BlendSRGB(ColorRGB(34, 34, 38), accent, 0.08, 0.76);
        palette.cardBottom = BlendSRGB(ColorRGB(20, 20, 24), accent, 0.10, 0.82);
        palette.border = BlendSRGB(ColorRGB(255, 255, 255), accent, 0.20, 0.22);
        palette.text = ColorRGB(246, 244, 242);
        palette.muted = ColorRGB(184, 180, 174);
        palette.occasion = ColorRGB(228, 224, 218);
        palette.holiday = ColorRGB(255, 102, 98);
        palette.separator = ColorRGB(255, 255, 255, 0.12);
        palette.link = AdaptiveAccentTextColor(accent, true, 1.0);
        palette.dayNumber = AdaptiveAccentTextColor(accent, true, 0.90);
        palette.chipFill = BlendSRGB(ColorRGB(255, 255, 255), accent, 0.10, 0.07);
        palette.chipBorder = BlendSRGB(ColorRGB(255, 255, 255), accent, 0.18, 0.15);
        palette.check = ColorRGB(84, 214, 138);
    } else {
        // Warm translucent ivory frosted surface tinted gently by macOS desktop
        // accent, harmonizing with Light Mode wallpaper vibrancy.
        palette.cardTop = BlendSRGB(ColorRGB(255, 253, 249), accent, 0.05, 0.74);
        palette.cardBottom = BlendSRGB(ColorRGB(246, 241, 233), accent, 0.08, 0.78);
        palette.border = BlendSRGB(ColorRGB(205, 198, 188), accent, 0.18, 0.75);
        palette.text = ColorRGB(32, 29, 26);
        palette.muted = ColorRGB(108, 100, 92);
        palette.occasion = ColorRGB(56, 51, 46);
        palette.holiday = ColorRGB(194, 43, 43);
        palette.separator = ColorRGB(0, 0, 0, 0.09);
        palette.link = AdaptiveAccentTextColor(accent, false, 1.0);
        palette.dayNumber = AdaptiveAccentTextColor(accent, false, 0.84);
        palette.chipFill = ColorRGB(255, 255, 255, 0.56);
        palette.chipBorder = BlendSRGB(ColorRGB(190, 182, 172), accent, 0.16, 0.45);
        palette.check = ColorRGB(42, 130, 82);
    }
    return palette;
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

CGPathRef CreateCardBubblePath(CGRect bodyRect, CGFloat radius, CGFloat arrowCenter,
                               CGFloat arrowWidth, CGFloat arrowHeight) {
    const CGFloat minX = CGRectGetMinX(bodyRect);
    const CGFloat maxX = CGRectGetMaxX(bodyRect);
    const CGFloat minY = CGRectGetMinY(bodyRect);
    const CGFloat maxY = CGRectGetMaxY(bodyRect);
    const CGFloat r = std::min(radius, std::min(bodyRect.size.width, bodyRect.size.height) * 0.5);

    CGMutablePathRef path = CGPathCreateMutable();
    CGPathMoveToPoint(path, nullptr, minX + r, minY);
    if (arrowHeight > 0.0 && arrowWidth > 0.0) {
        const CGFloat halfArrow = arrowWidth * 0.5;
        const CGFloat clampedCenter =
            std::clamp(arrowCenter, minX + r + halfArrow, maxX - r - halfArrow);
        CGPathAddLineToPoint(path, nullptr, clampedCenter - halfArrow, minY);
        CGPathAddLineToPoint(path, nullptr, clampedCenter, minY - arrowHeight);
        CGPathAddLineToPoint(path, nullptr, clampedCenter + halfArrow, minY);
    }
    CGPathAddArcToPoint(path, nullptr, maxX, minY, maxX, maxY, r);
    CGPathAddArcToPoint(path, nullptr, maxX, maxY, minX, maxY, r);
    CGPathAddArcToPoint(path, nullptr, minX, maxY, minX, minY, r);
    CGPathAddArcToPoint(path, nullptr, minX, minY, minX + r, minY, r);
    CGPathCloseSubpath(path);
    return path;
}

NSImage* CreateCardMaskImage(NSSize size, CGRect bodyRect, CGFloat radius, CGFloat arrowCenter,
                             CGFloat arrowWidth, CGFloat arrowHeight) {
    return [NSImage imageWithSize:size
                          flipped:YES
                   drawingHandler:^BOOL(NSRect) {
                       CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
                       if (ctx == nullptr) {
                           return NO;
                       }
                       CGPathRef path = CreateCardBubblePath(bodyRect, radius, arrowCenter,
                                                             arrowWidth, arrowHeight);
                       CGContextAddPath(ctx, path);
                       CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 1.0);
                       CGContextFillPath(ctx);
                       CGPathRelease(path);
                       return YES;
                   }];
}

void FillCardGradientPath(CGContextRef context, CGPathRef path, CGRect gradientBounds,
                          const ThemePalette& palette) {
    CGContextSaveGState(context);
    CGContextAddPath(context, path);
    CGContextClip(context);

    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    NSArray* colors = @[
        (__bridge id)palette.cardTop.CGColor,
        (__bridge id)palette.cardBottom.CGColor,
    ];
    const CGFloat locations[2] = {0.0, 1.0};
    CGGradientRef gradient =
        CGGradientCreateWithColors(space, (__bridge CFArrayRef)colors, locations);
    if (gradient != nullptr) {
        CGContextDrawLinearGradient(
            context, gradient,
            CGPointMake(CGRectGetMinX(gradientBounds), CGRectGetMinY(gradientBounds)),
            CGPointMake(CGRectGetMinX(gradientBounds), CGRectGetMaxY(gradientBounds)), 0);
        CGGradientRelease(gradient);
    }
    CGColorSpaceRelease(space);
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
    NSImage* image = [NSImage
        imageWithSize:size
              flipped:YES
       drawingHandler:^BOOL(NSRect) {
           [[NSColor blackColor] setStroke];
           [[NSColor blackColor] setFill];

           NSBezierPath* frame =
               [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(1.5, 3.0, 13.0, 11.5)
                                               xRadius:2.2
                                               yRadius:2.2];
           frame.lineWidth = 1.4;
           [frame stroke];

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

           NSBezierPath* divider = [NSBezierPath bezierPath];
           divider.lineWidth = 1.2;
           [divider moveToPoint:NSMakePoint(1.5, 6.4)];
           [divider lineToPoint:NSMakePoint(14.5, 6.4)];
           [divider stroke];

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
