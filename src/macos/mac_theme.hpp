#pragma once

#import <Cocoa/Cocoa.h>

#include <string>

namespace segah::mac {

// Registers the bundled Vazirmatn font for the lifetime of this process.
void RegisterBundledFont();

// Returns the bundled Vazirmatn font at `size`, falling back to the system UI font.
NSFont* VazirmatnFont(CGFloat size);

// Exact color palette shared with the Windows build.
NSColor* ColorRGB(int r, int g, int b, CGFloat alpha = 1.0);
NSColor* CardTopColor();
NSColor* CardBottomColor();
NSColor* BorderColor();
NSColor* TextColor();
NSColor* MutedColor();
NSColor* OccasionColor();
NSColor* HolidayColor();
NSColor* SeparatorColor();
NSColor* LinkColor();
NSColor* DayNumberColor();
NSColor* ChipFillColor();
NSColor* ChipBorderColor();
NSColor* CheckColor();

// Converts UTF-32 std::wstring to NSString.
NSString* NSStringFromWide(const std::wstring& text);

// Builds a Google search URL with RFC 3986 percent-encoding for occasions
// that do not link to a dedicated page on time.ir.
NSURL* GoogleSearchURL(const std::wstring& text);

// Draws the milky-white vertical card gradient clipped to a rounded rectangle.
void FillCardGradient(CGContextRef context, CGRect rect, CGFloat radius);

// Helper for RTL Persian and LTR numeric paragraph styles.
NSParagraphStyle* MakeParagraphStyle(NSTextAlignment alignment, NSWritingDirection direction,
                                     NSLineBreakMode lineBreak, CGFloat lineHeightMultiple = 0.0);

// Template calendar silhouette icon for the macOS menu bar.
NSImage* CreateMenuBarCalendarIcon();

}  // namespace segah::mac
