/*
 * MacFonts.cpp - Text drawn with the Mac's own fonts
 *
 * Reads a resource file's FOND, NFNT, FONT and sfnt resources (Inside
 * Macintosh: Text, "Font Resources") and draws as QuickDraw does: a bitmap
 * strike when the family has one at the size, each glyph's image placed by
 * its offset/width table; otherwise the family's TrueType font, rendered as
 * Mac OS's scaler renders it (FreeType's classic v35 hinting, black and
 * white), when the preview is built with FreeType.
 */

#include "MacFonts.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <vector>

#ifdef CLASSIC_PREVIEW_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_DRIVER_H
#include FT_MODULE_H
#endif

namespace QDRaster {

namespace {

// A TrueType glyph at one size, as black and white pixels.
struct OutlineGlyph {
  int advance = 0;
  int left = 0, top = 0;  // the image's top left, from the pen and baseline
  int width = 0, rows = 0;
  std::vector<uint8_t> bits;  // width * rows, 1 where ink
};

struct Strike {
  int first = 0, last = 0;
  int kernMax = 0, widMax = 0;
  int height = 0, ascent = 0, descent = 0, leading = 0;
  int rowBytes = 0;
  const uint8_t* image = nullptr;
  const uint8_t* locTable = nullptr;    // (last - first + 3) words
  const uint8_t* widthTable = nullptr;  // offset/width words, -1 for none

  // A TrueType font at one size instead of a bitmap.
  bool outline = false;
#ifdef CLASSIC_PREVIEW_FREETYPE
  FT_Face face = nullptr;
  bool macRoman = false;  // the font maps Mac OS Roman codes itself
#endif
  std::map<unsigned char, OutlineGlyph> glyphs;
};

struct Association {
  short size, style, id;
};

struct Family {
  std::string name;
  std::vector<Association> sizes;
  bool integerExtra = true;  // the classic whole-pixel extra widths for styles
  short properties[9] = {};  // else: extra width per style, 4.12 fractions of the size
};

std::vector<uint8_t> gFile;
std::map<short, Family> gFamilies;     // by family ID
std::map<short, Strike> gStrikes;      // by resource ID; NFNT before FONT
std::map<short, std::pair<const uint8_t*, size_t>> gOutlines;  // sfnt by resource ID
std::map<std::pair<short, short>, Strike> gOutlineStrikes;     // (sfnt ID, size)
short gSystemFamily = 0;               // Chicago's family ID, or the one the file names
short gApplicationFamily = 3;          // Geneva

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
int16_t s16(const uint8_t* p) { return static_cast<int16_t>(u16(p)); }
uint32_t u32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

#ifdef CLASSIC_PREVIEW_FREETYPE
FT_Library library() {
  static FT_Library lib = [] {
    FT_Library l = nullptr;
    if (FT_Init_FreeType(&l)) return static_cast<FT_Library>(nullptr);
    // The hinting Mac OS's TrueType scaler did, not FreeType's newer kind.
    FT_UInt version = TT_INTERPRETER_VERSION_35;
    FT_Property_Set(l, "truetype", "interpreter-version", &version);
    return l;
  }();
  return lib;
}

// Mac OS Roman's upper half in Unicode, for fonts with no Mac cmap.
const uint16_t kMacRomanHigh[128] = {
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1, 0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5,
    0x00E7, 0x00E9, 0x00E8, 0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3, 0x00F2, 0x00F4,
    0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC, 0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6,
    0x00DF, 0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8, 0x221E, 0x00B1, 0x2264, 0x2265,
    0x00A5, 0x00B5, 0x2202, 0x2211, 0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8, 0x00BF,
    0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB, 0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5,
    0x0152, 0x0153, 0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA, 0x00FF, 0x0178, 0x2044,
    0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02, 0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,
    0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4, 0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9,
    0x0131, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7};

Strike* outlineStrike(short sfnt, short size) {
  auto key = std::make_pair(sfnt, size);
  auto found = gOutlineStrikes.find(key);
  if (found != gOutlineStrikes.end()) return found->second.face ? &found->second : nullptr;
  Strike& s = gOutlineStrikes[key];
  auto data = gOutlines.find(sfnt);
  FT_Library lib = library();
  if (!lib || data == gOutlines.end()) return nullptr;
  if (FT_New_Memory_Face(lib, data->second.first, static_cast<FT_Long>(data->second.second), 0, &s.face)) {
    s.face = nullptr;
    return nullptr;
  }
  FT_Set_Pixel_Sizes(s.face, 0, size);  // 72 dpi: a point is a pixel
  s.macRoman = FT_Select_Charmap(s.face, FT_ENCODING_APPLE_ROMAN) == 0;
  if (!s.macRoman) FT_Select_Charmap(s.face, FT_ENCODING_UNICODE);
  const FT_Size_Metrics& m = s.face->size->metrics;
  s.outline = true;
  s.ascent = static_cast<int>((m.ascender + 32) >> 6);
  s.descent = static_cast<int>((-m.descender + 32) >> 6);
  s.leading = static_cast<int>((m.height + 32) >> 6) - s.ascent - s.descent;
  if (s.leading < 0) s.leading = 0;
  s.widMax = static_cast<int>((m.max_advance + 32) >> 6);
  return &s;
}

const OutlineGlyph& outlineGlyph(Strike& s, unsigned char c) {
  auto found = s.glyphs.find(c);
  if (found != s.glyphs.end()) return found->second;
  OutlineGlyph& g = s.glyphs[c];
  FT_ULong code = c;
  if (!s.macRoman && c >= 0x80) code = kMacRomanHigh[c - 0x80];
  FT_UInt index = FT_Get_Char_Index(s.face, code);
  if (FT_Load_Glyph(s.face, index, FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME)) return g;
  FT_GlyphSlot slot = s.face->glyph;
  g.advance = static_cast<int>((slot->advance.x + 32) >> 6);
  g.left = slot->bitmap_left;
  g.top = slot->bitmap_top;
  g.width = static_cast<int>(slot->bitmap.width);
  g.rows = static_cast<int>(slot->bitmap.rows);
  g.bits.assign(static_cast<size_t>(g.width) * g.rows, 0);
  for (int r = 0; r < g.rows; ++r) {
    const uint8_t* row = slot->bitmap.buffer + r * slot->bitmap.pitch;
    for (int col = 0; col < g.width; ++col) g.bits[r * g.width + col] = (row[col >> 3] >> (7 - (col & 7))) & 1;
  }
  return g;
}
#endif

bool parseStrike(const uint8_t* p, size_t length, Strike& s) {
  if (length < 26) return false;
  s.first = s16(p + 2);
  s.last = s16(p + 4);
  s.widMax = s16(p + 6);
  s.kernMax = s16(p + 8);
  s.height = s16(p + 14);
  int owTLoc = u16(p + 16);
  s.ascent = s16(p + 18);
  s.descent = s16(p + 20);
  s.leading = s16(p + 22);
  s.rowBytes = u16(p + 24) * 2;
  if (s.last < s.first || s.height <= 0 || s.rowBytes <= 0) return false;  // a name-only FONT
  size_t glyphs = static_cast<size_t>(s.last - s.first + 3);
  size_t imageEnd = 26 + static_cast<size_t>(s.rowBytes) * s.height;
  size_t owAt = 16 + static_cast<size_t>(owTLoc) * 2;
  // The offset/width table's closing -1 is sometimes left off (Geneva's
  // FONT 393 in System 7.6): it's never read.
  if (imageEnd + glyphs * 2 > length || owAt + (glyphs - 1) * 2 > length) return false;
  s.image = p + 26;
  s.locTable = p + imageEnd;
  s.widthTable = p + owAt;
  return true;
}

Strike* strikeFor(const MacFontStrike& font) { return static_cast<Strike*>(const_cast<void*>(font.strike)); }

// The glyph QuickDraw draws for a character: its own, or the missing-glyph
// one after the last.
int glyphIndex(const Strike& s, unsigned char c) {
  int index = c - s.first;
  if (c < s.first || c > s.last || u16(s.widthTable + index * 2) == 0xFFFF) index = s.last - s.first + 1;
  return index;
}

int glyphWidth(Strike& s, unsigned char c) {
#ifdef CLASSIC_PREVIEW_FREETYPE
  if (s.outline) return outlineGlyph(s, c).advance;
#endif
  uint16_t ow = u16(s.widthTable + glyphIndex(s, c) * 2);
  return ow == 0xFFFF ? 0 : (ow & 0xFF);
}

// How much wider QuickDraw makes each character for the styles it adds
// itself: the classic pixel for bold and extend (one less for condense), or
// what the family's style-property table says (Times and Helvetica: a
// twelfth of the size for bold; Charcoal: nothing).
int styleExtra(const Family* family, short face, short size, bool synthesizedBold) {
  static const short kStyles[] = {1, 32, 64};       // bold, condense, extend
  static const int kProperty[] = {1, 6, 7};         // their places in the table
  static const int kClassic[] = {1, -1, 1};
  int extra = 0;
  for (int i = 0; i < 3; ++i) {
    if (!(face & kStyles[i]) || (i == 0 && !synthesizedBold)) continue;
    if (!family || family->integerExtra) {
      extra += kClassic[i];
    } else {
      long fixed = static_cast<long>(family->properties[kProperty[i]]) * size;
      extra += static_cast<int>((fixed + (fixed >= 0 ? 2048 : -2048)) / 4096);
    }
  }
  return extra;
}

void plot(FrameBuffer* buffer, int x, int y, Pixel color, bool smear) {
  if (buffer->clipPoint(x, y)) buffer->setPixel(x, y, color);
  if (smear && buffer->clipPoint(x + 1, y)) buffer->setPixel(x + 1, y, color);
}

void releaseOutlines() {
#ifdef CLASSIC_PREVIEW_FREETYPE
  for (auto& [key, strike] : gOutlineStrikes) {
    if (strike.face) FT_Done_Face(strike.face);
  }
#endif
  gOutlineStrikes.clear();
}

}  // namespace

bool loadMacFonts(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  releaseOutlines();
  gFile.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  gFamilies.clear();
  gStrikes.clear();
  gOutlines.clear();
  const uint8_t* f = gFile.data();
  if (gFile.size() < 16) return false;
  uint32_t dataAt = u32(f), mapAt = u32(f + 4);
  if (mapAt + 28 > gFile.size()) return false;
  const uint8_t* map = f + mapAt;
  const uint8_t* types = map + u16(map + 24);
  const uint8_t* names = map + u16(map + 26);
  int typeCount = u16(types) + 1;
  std::map<short, std::pair<const uint8_t*, size_t>> nfnt, font;
  std::string systemFontName = "Chicago";
  for (int t = 0; t < typeCount; ++t) {
    const uint8_t* entry = types + 2 + 8 * t;
    uint32_t kind = u32(entry);
    int count = u16(entry + 4) + 1;
    const uint8_t* refs = types + u16(entry + 6);
    for (int r = 0; r < count; ++r) {
      const uint8_t* ref = refs + 12 * r;
      short id = s16(ref);
      short nameAt = s16(ref + 2);
      uint32_t offset = (ref[5] << 16) | (ref[6] << 8) | ref[7];
      const uint8_t* body = f + dataAt + offset;
      if (body + 4 > f + gFile.size()) continue;
      size_t length = u32(body);
      body += 4;
      if (body + length > f + gFile.size()) continue;
      if (kind == 'FOND' && length >= 54) {
        Family family;
        if (nameAt != -1) family.name.assign(reinterpret_cast<const char*>(names + nameAt + 1), names[nameAt]);
        int associations = u16(body + 52) + 1;
        for (int a = 0; a < associations && 54 + 6 * a + 6 <= static_cast<int>(length); ++a) {
          const uint8_t* e = body + 54 + 6 * a;
          family.sizes.push_back({s16(e), s16(e + 2), s16(e + 4)});
        }
        // FOND flag bit 13: whole-pixel extra widths for styles.
        family.integerExtra = (u16(body) & 0x2000) != 0;
        for (int i = 0; i < 9; ++i) family.properties[i] = s16(body + 28 + 2 * i);
        short familyID = s16(body + 2);
        gFamilies[familyID] = family;
        if (familyID != id) gFamilies.emplace(id, family);
      } else if (kind == 'NFNT') {
        nfnt[id] = {body, length};
      } else if (kind == 'FONT') {
        font[id] = {body, length};
      } else if (kind == 'sfnt') {
        gOutlines[id] = {body, length};
      } else if (kind == 'sysf' && length >= 1 && body[0] < length) {
        // The system font the Mac uses (the Appearance control panel's
        // choice), written by scripts/extract-mac-fonts.py.
        systemFontName.assign(reinterpret_cast<const char*>(body + 1), body[0]);
      }
    }
  }
  for (const auto& [id, family] : gFamilies) {
    if (family.name == systemFontName) gSystemFamily = id;
    if (family.name == "Geneva") gApplicationFamily = id;
  }
  for (auto* table : {&nfnt, &font}) {
    for (const auto& [id, data] : *table) {
      Strike s;
      if (!gStrikes.count(id) && parseStrike(data.first, data.second, s)) gStrikes[id] = s;
    }
  }
  return !gStrikes.empty();
}

bool hasMacFonts() { return !gStrikes.empty(); }

MacFontStrike findMacFont(short family, short size, short face) {
  MacFontStrike result;
  if (gStrikes.empty()) return result;
  if (family == 0) family = gSystemFamily;
  else if (family == 1) family = gApplicationFamily;
  if (size <= 0) size = 12;
  short wanted = face & 3;  // the bold and italic a FOND can have fonts for
  auto it = gFamilies.find(family);
  if (it != gFamilies.end()) {
    // A bitmap at exactly this size first, as the Font Manager prefers.
    const Association* plain = nullptr;
    for (const auto& a : it->second.sizes) {
      if (a.size != size || !gStrikes.count(a.id)) continue;
      if (a.style == wanted) {
        result.strike = &gStrikes[a.id];
        result.extra = styleExtra(&it->second, face, size, false);
        return result;  // drawn as it is
      }
      if (a.style == 0) plain = &a;
    }
    if (plain) {
      result.strike = &gStrikes[plain->id];
      result.boldSmear = (face & 1) != 0;
      result.extra = styleExtra(&it->second, face, size, result.boldSmear);
      return result;
    }
#ifdef CLASSIC_PREVIEW_FREETYPE
    // Then the family's TrueType font (size 0 in the FOND), at any size.
    const Association* outline = nullptr;
    for (const auto& a : it->second.sizes) {
      if (a.size != 0 || !gOutlines.count(a.id)) continue;
      if (a.style == wanted) outline = &a;
      else if (a.style == 0 && !outline) outline = &a;
    }
    if (outline) {
      if (Strike* s = outlineStrike(outline->id, size)) {
        result.strike = s;
        result.boldSmear = (face & 1) && !(outline->style & 1);
        result.extra = styleExtra(&it->second, face, size, result.boldSmear);
        return result;
      }
    }
#endif
  }
  // Fonts with no FOND go by the old numbering: family * 128 + size.
  auto old = gStrikes.find(static_cast<short>(family * 128 + size));
  if (old != gStrikes.end() && family < 256) {
    result.strike = &old->second;
    result.boldSmear = (face & 1) != 0;
    result.extra = styleExtra(nullptr, face, size, result.boldSmear);
  }
  return result;
}

int macTextWidth(const MacFontStrike& font, short face, const char* text, int length) {
  Strike* s = strikeFor(font);
  if (!s || !text) return 0;
  int width = 0;
  int extra = font.extra;
  for (int i = 0; i < length; ++i) width += glyphWidth(*s, static_cast<unsigned char>(text[i])) + extra;
  return width;
}

int macDrawText(FrameBuffer* buffer, const MacFontStrike& font, short face, const char* text, int length,
                int x, int y, Pixel color) {
  Strike* s = strikeFor(font);
  if (!s || !text) return 0;
  int start = x;
  int extra = font.extra;
  for (int i = 0; i < length; ++i) {
    unsigned char c = static_cast<unsigned char>(text[i]);
#ifdef CLASSIC_PREVIEW_FREETYPE
    if (s->outline) {
      const OutlineGlyph& g = outlineGlyph(*s, c);
      if (buffer) {
        for (int r = 0; r < g.rows; ++r) {
          for (int col = 0; col < g.width; ++col) {
            if (g.bits[r * g.width + col]) plot(buffer, x + g.left + col, y - g.top + r, color, font.boldSmear);
          }
        }
      }
      x += g.advance + extra;
      continue;
    }
#endif
    int index = glyphIndex(*s, c);
    uint16_t ow = u16(s->widthTable + index * 2);
    if (ow == 0xFFFF) continue;
    int left = x + s->kernMax + (ow >> 8);
    int from = u16(s->locTable + index * 2), to = u16(s->locTable + (index + 1) * 2);
    if (buffer) {
      int top = y - s->ascent;
      for (int row = 0; row < s->height; ++row) {
        const uint8_t* bits = s->image + row * s->rowBytes;
        for (int bit = from; bit < to; ++bit) {
          if (bits[bit >> 3] & (0x80 >> (bit & 7))) plot(buffer, left + bit - from, top + row, color, font.boldSmear);
        }
      }
    }
    x += (ow & 0xFF) + extra;
  }
  if (buffer && (face & 4)) {  // underline, a pixel below the baseline
    for (int px = start; px < x; ++px) plot(buffer, px, y + 1, color, false);
  }
  return x - start;
}

void macFontInfo(const MacFontStrike& font, short face, short* ascent, short* descent, short* widMax,
                 short* leading) {
  Strike* s = strikeFor(font);
  if (!s) return;
  if (ascent) *ascent = static_cast<short>(s->ascent);
  if (descent) *descent = static_cast<short>(s->descent);
  if (widMax) *widMax = static_cast<short>(s->widMax + font.extra);
  if (leading) *leading = static_cast<short>(s->leading);
}

}  // namespace QDRaster
