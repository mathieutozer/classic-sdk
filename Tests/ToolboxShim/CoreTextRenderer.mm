/*
 * CoreTextRenderer.mm - CoreText/CoreGraphics text rendering implementation
 *
 * Registers the bundled ChicagoFLF.ttf font and renders text into raw RGBA
 * bitmaps. This file MUST NOT include FrameBuffer.h or Quickdraw.h to avoid
 * type conflicts between macOS SDK and Retro68 Multiverse headers.
 */

#include "CoreTextRenderer.h"

#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>

#include <cmath>
#include <mutex>

namespace QDRaster {

// ============================================================================
// Font state
// ============================================================================

static bool sFontRegistered = false;
static std::once_flag sInitFlag;

// The original Classic Mac Chicago was a 12pt bitmap font with ascent=10,
// descent=3, widMax=8. ChicagoFLF (TrueType recreation) achieves matching
// metrics at 10pt: ascent=10, descent=2, leading=1, widMax=10.
static const int kDefaultFontSize = 10;

static int effectiveSize(int fontSize) {
  return (fontSize <= 0) ? kDefaultFontSize : fontSize;
}

// ============================================================================
// initFontRenderer - register ChicagoFLF.ttf with CoreText
// ============================================================================

void initFontRenderer(const std::string& fontPath) {
  std::call_once(sInitFlag, [&fontPath]() {
    CFStringRef pathStr = CFStringCreateWithCString(
        kCFAllocatorDefault, fontPath.c_str(), kCFStringEncodingUTF8);
    if (!pathStr) return;

    CFURLRef fontURL = CFURLCreateWithFileSystemPath(
        kCFAllocatorDefault, pathStr, kCFURLPOSIXPathStyle, false);
    CFRelease(pathStr);
    if (!fontURL) return;

    CFErrorRef error = nullptr;
    bool ok = CTFontManagerRegisterFontsForURL(
        fontURL, kCTFontManagerScopeProcess, &error);
    CFRelease(fontURL);

    if (!ok && error) {
      // Font may already be registered — that's fine
      CFRelease(error);
    }

    sFontRegistered = true;
  });
}

// ============================================================================
// Font creation helper
// ============================================================================

static CTFontRef createFont(int fontSize, int styleBits) {
  int size = effectiveSize(fontSize);

  CFStringRef fontName = CFSTR("ChicagoFLF");
  CTFontRef baseFont = CTFontCreateWithName(fontName, (CGFloat)size, nullptr);

  if (!baseFont) {
    // Fallback to system font
    baseFont = CTFontCreateWithName(CFSTR("Helvetica"), (CGFloat)size, nullptr);
  }
  if (!baseFont) return nullptr;

  // Apply bold trait if requested (bit 0)
  if (styleBits & 1) {
    CTFontRef boldFont = CTFontCreateCopyWithSymbolicTraits(
        baseFont, (CGFloat)size, nullptr,
        kCTFontBoldTrait, kCTFontBoldTrait);
    if (boldFont) {
      CFRelease(baseFont);
      return boldFont;
    }
  }

  return baseFont;
}

// ============================================================================
// Helper: create attributed string for text
// ============================================================================

static CFAttributedStringRef createAttrString(
    CTFontRef font, const char* text, int length) {

  CFStringRef str = CFStringCreateWithBytes(
      kCFAllocatorDefault,
      reinterpret_cast<const UInt8*>(text), length,
      kCFStringEncodingMacRoman, false);
  if (!str) return nullptr;

  CFStringRef keys[] = { kCTFontAttributeName };
  CFTypeRef values[] = { font };
  CFDictionaryRef attrs = CFDictionaryCreate(
      kCFAllocatorDefault,
      (const void**)keys, (const void**)values, 1,
      &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

  CFAttributedStringRef attrStr = CFAttributedStringCreate(
      kCFAllocatorDefault, str, attrs);
  CFRelease(str);
  CFRelease(attrs);

  return attrStr;
}

// ============================================================================
// measureTextWidth
// ============================================================================

int measureTextWidth(const char* text, int length, int fontSize) {
  if (!text || length <= 0) return 0;

  CTFontRef font = createFont(fontSize, 0);
  if (!font) return length * 8;

  CFAttributedStringRef attrStr = createAttrString(font, text, length);
  if (!attrStr) {
    CFRelease(font);
    return length * 8;
  }

  CTLineRef line = CTLineCreateWithAttributedString(attrStr);
  CFRelease(attrStr);

  CGFloat ascent, descent, leading;
  double width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
  CFRelease(line);
  CFRelease(font);

  return (int)ceil(width);
}

// ============================================================================
// getFontMetrics
// ============================================================================

FontMetrics getFontMetrics(int fontSize) {
  CTFontRef font = createFont(fontSize, 0);
  if (!font) {
    return {10, 3, 1, 8};  // fallback
  }

  FontMetrics m;
  m.ascent = (int)ceil(CTFontGetAscent(font));
  m.descent = (int)ceil(CTFontGetDescent(font));
  m.leading = (int)ceil(CTFontGetLeading(font));

  // widMax: measure 'M' as representative max width
  CFAttributedStringRef attrStr = createAttrString(font, "M", 1);
  if (attrStr) {
    CTLineRef line = CTLineCreateWithAttributedString(attrStr);
    CGFloat asc, desc, lead;
    double w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    m.widMax = (int)ceil(w);
    CFRelease(line);
    CFRelease(attrStr);
  } else {
    m.widMax = 8;
  }

  CFRelease(font);
  return m;
}

// ============================================================================
// renderTextBitmap - rasterize text into an RGBA bitmap
// ============================================================================

TextBitmap renderTextBitmap(const char* text, int length,
                            int fontSize, int styleBits) {
  TextBitmap result;
  if (!text || length <= 0) return result;

  CTFontRef font = createFont(fontSize, styleBits);
  if (!font) return result;

  CFAttributedStringRef attrStr = createAttrString(font, text, length);
  if (!attrStr) {
    CFRelease(font);
    return result;
  }

  CTLineRef line = CTLineCreateWithAttributedString(attrStr);
  CFRelease(attrStr);

  // Get text metrics
  CGFloat ascent, descent, leading;
  double width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);

  int bmpWidth = (int)ceil(width) + 2;   // +2 horizontal safety margin
  int intDescent = (int)ceil(descent);
  int bmpHeight = (int)ceil(ascent + descent) + 2;

  if (bmpWidth <= 0 || bmpHeight <= 0) {
    CFRelease(line);
    CFRelease(font);
    return result;
  }

  // Create RGBA bitmap context
  size_t bytesPerRow = bmpWidth * 4;
  result.pixels.resize(bytesPerRow * bmpHeight, 0);
  result.width = bmpWidth;
  result.height = bmpHeight;
  // ascent = baseline row index in the bitmap (accounts for safety margin)
  result.ascent = bmpHeight - 1 - intDescent;

  CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
  CGContextRef ctx = CGBitmapContextCreate(
      result.pixels.data(), bmpWidth, bmpHeight, 8, bytesPerRow,
      colorSpace,
      kCGImageAlphaPremultipliedLast | (CGBitmapInfo)kCGBitmapByteOrder32Big);
  CGColorSpaceRelease(colorSpace);

  if (!ctx) {
    CFRelease(line);
    CFRelease(font);
    result.pixels.clear();
    return result;
  }

  // Clear to transparent
  CGContextClearRect(ctx, CGRectMake(0, 0, bmpWidth, bmpHeight));

  // Draw text in white — we use alpha as the mask
  CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);

  // CoreGraphics is Y-up: baseline at y = intDescent (pixel-aligned)
  CGContextSetTextPosition(ctx, 0, (CGFloat)intDescent);
  CTLineDraw(line, ctx);

  CGContextRelease(ctx);
  CFRelease(line);
  CFRelease(font);

  // CGBitmapContext data is already top-down (row 0 = top of image),
  // matching our FrameBuffer convention. No flip needed.

  return result;
}

} // namespace QDRaster
