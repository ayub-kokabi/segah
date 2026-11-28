#pragma once

#import <Cocoa/Cocoa.h>

#include <string>

namespace segah::mac {

// Registers the bundled Vazirmatn font for the lifetime of this process.
void RegisterBundledFont();

// Returns the bundled Vazirmatn font at `size`, falling back to the system UI font.
NSFont* VazirmatnFont(CGFloat size);

// Returns true when `appearance` (or NSApp.effectiveAppearance when nil) is Dark Mode.
bool IsDarkAppearance(NSAppearance* appearance = nil);

// Adaptive Light/Dark color palette tinted by the macOS Appearance accent color
// (`NSColor.controlAccentColor`) while keeping desktop wallpaper vibrancy readable.
struct ThemePalette {
    NSColor* cardTop = nil;
    NSColor* cardBottom = nil;
    NSColor* border = nil;
    NSColor* text = nil;
    NSColor* muted = nil;
    NSColor* occasion = nil;
    NSColor* holiday = nil;
    NSColor* separator = nil;
    NSColor* link = nil;
    NSColor* dayNumber = nil;
    NSColor* chipFill = nil;
    NSColor* chipBorder = nil;
    NSColor* check = nil;
    bool dark = false;
};

// Resolves all theme colors for the given appearance (or NSApp.effectiveAppearance).
ThemePalette ResolveThemePalette(NSAppearance* appearance = nil);

// Converts UTF-32 std::wstring to NSString.
NSString* NSStringFromWide(const std::wstring& text);

// Builds a Google search URL with RFC 3986 percent-encoding for occasions
// that do not link to a dedicated page on time.ir.
NSURL* GoogleSearchURL(const std::wstring& text);

// Creates a unified closed CGPath for a rounded card with an optional upward
// speech-bubble arrow along its top edge (flipped Y-down coordinates). Caller
// owns the returned CGPathRef (CGPathRelease).
CGPathRef CreateCardBubblePath(CGRect bodyRect, CGFloat radius, CGFloat arrowCenter = 0.0,
                               CGFloat arrowWidth = 0.0, CGFloat arrowHeight = 0.0);

// Creates an opaque mask NSImage for NSVisualEffectView matching CreateCardBubblePath.
NSImage* CreateCardMaskImage(NSSize size, CGRect bodyRect, CGFloat radius,
                             CGFloat arrowCenter = 0.0, CGFloat arrowWidth = 0.0,
                             CGFloat arrowHeight = 0.0);

// Fills the translucent vertical card gradient clipped to `path`.
void FillCardGradientPath(CGContextRef context, CGPathRef path, CGRect gradientBounds,
                          const ThemePalette& palette);

// Helper for RTL Persian and LTR numeric paragraph styles.
NSParagraphStyle* MakeParagraphStyle(NSTextAlignment alignment, NSWritingDirection direction,
                                     NSLineBreakMode lineBreak, CGFloat lineHeightMultiple = 0.0);

// Template calendar silhouette icon for the macOS menu bar.
NSImage* CreateMenuBarCalendarIcon();

}  // namespace segah::mac
