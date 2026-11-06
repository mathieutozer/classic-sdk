/*
 * CoreTextRenderer.h - Text rendering using macOS CoreText + ChicagoFLF font
 *
 * Loads the bundled ChicagoFLF.ttf (the same Classic Mac system font used
 * by Constructor) and renders text into raw RGBA bitmaps via CoreGraphics.
 *
 * This header is intentionally independent of FrameBuffer.h and Quickdraw.h
 * to avoid type conflicts between macOS SDK and Retro68 Multiverse headers.
 * The ToolboxStubs.cpp layer bridges between these bitmaps and the FrameBuffer.
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace QDRaster {

// A rendered text bitmap ready to be composited into a FrameBuffer.
// Pixels are RGBA, row-major, top-down (row 0 = top of bitmap).
struct TextBitmap {
  std::vector<uint8_t> pixels;  // width * height * 4 bytes (RGBA)
  int width = 0;
  int height = 0;
  int ascent = 0;   // pixels above baseline
};

// Font metrics matching Classic Mac GetFontInfo output.
struct FontMetrics {
  int ascent;
  int descent;
  int leading;
  int widMax;
};

// Initialize the font renderer by registering ChicagoFLF.ttf with CoreText.
// Call once before any text rendering. Safe to call multiple times.
void initFontRenderer(const std::string& fontPath);

// Render text into an RGBA bitmap.
// The bitmap contains the full glyph rasterization; alpha channel indicates
// where text pixels are. The caller should composite using the desired color.
// fontSize: point size (0 = default 12pt)
// styleBits: 0=plain, 1=bold, 2=italic
TextBitmap renderTextBitmap(const char* text, int length,
                            int fontSize = 0, int styleBits = 0);

// Measure text width in pixels using CoreText.
int measureTextWidth(const char* text, int length, int fontSize = 0);

// Get font metrics for the given size.
FontMetrics getFontMetrics(int fontSize = 0);

} // namespace QDRaster
