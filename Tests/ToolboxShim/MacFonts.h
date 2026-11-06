/*
 * MacFonts.h - Text drawn with the Mac's own bitmap fonts
 *
 * The native preview draws text the way QuickDraw does when it has the Mac's
 * fonts: the NFNT and FONT strikes their FOND families name, read from a
 * resource file of them (Code Beige's scripts/extract-mac-fonts.py copies them
 * from the user's own system disk and ROM; they're Apple's and are never
 * shipped). Sizes no strike has fall back to the TrueType renderer.
 */

#pragma once

#include "FrameBuffer.h"

#include <string>

namespace QDRaster {

// Loads the fonts in a resource file. Returns whether it held any.
bool loadMacFonts(const std::string& path);
bool hasMacFonts();

// A bitmap font at one size, with the style QuickDraw would add to it.
struct MacFontStrike {
  const void* strike = nullptr;  // null: no font for this family and size
  bool boldSmear = false;        // bold made by drawing each glyph twice
  int extra = 0;                 // pixels each character's width gains from the style
  explicit operator bool() const { return strike != nullptr; }
};

// The strike QuickDraw would draw a font family and size with (family 0 is
// the system font, 1 the application font; size 0 is 12), or none.
MacFontStrike findMacFont(short family, short size, short face);

// Width of the text in pixels, as StringWidth gives it.
int macTextWidth(const MacFontStrike& font, short face, const char* text, int length);

// Draws the text with its baseline starting at (x, y), clipped to the
// buffer's clip rect. Returns the width it advanced.
int macDrawText(FrameBuffer* buffer, const MacFontStrike& font, short face, const char* text, int length,
                int x, int y, Pixel color);

// GetFontInfo's numbers.
void macFontInfo(const MacFontStrike& font, short face, short* ascent, short* descent, short* widMax,
                 short* leading);

}  // namespace QDRaster
