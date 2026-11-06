/*
 * FrameBuffer.h - Software rasterizer for QuickDraw snapshot testing
 *
 * Provides a 32-bit RGBA pixel buffer with integer-coordinate drawing
 * primitives matching Classic Mac's aliased rendering. Used by the
 * ToolboxStubs QuickDraw implementations when a buffer is attached.
 *
 * When no buffer is attached (QDState::buffer == nullptr), all QuickDraw
 * stubs remain no-ops, preserving backward compatibility with Phase 1 tests.
 */

#pragma once

#include <Quickdraw.h>

#include <cstdint>
#include <string>
#include <vector>

namespace QDRaster {

// ============================================================================
// Pixel - 32-bit RGBA color value
// ============================================================================

struct Pixel {
  uint8_t r, g, b, a;

  bool operator==(const Pixel& o) const {
    return r == o.r && g == o.g && b == o.b && a == o.a;
  }
  bool operator!=(const Pixel& o) const { return !(*this == o); }
};

// Named colors
constexpr Pixel kWhite = {255, 255, 255, 255};
constexpr Pixel kBlack = {0, 0, 0, 255};

// ============================================================================
// Color conversion
//
// Mac RGBColor uses 16-bit channels (0-65535). Divide by 257 for 8-bit.
// This is lossless for the GA grayscale ramp — all 14 values are
// multiples of 257 in the 8-bit domain.
// ============================================================================

inline Pixel fromRGBColor(const RGBColor& c) {
  return {
    static_cast<uint8_t>(c.red / 257),
    static_cast<uint8_t>(c.green / 257),
    static_cast<uint8_t>(c.blue / 257),
    255
  };
}

inline RGBColor toRGBColor(Pixel p) {
  return {
    static_cast<unsigned short>(p.r * 257),
    static_cast<unsigned short>(p.g * 257),
    static_cast<unsigned short>(p.b * 257)
  };
}

// ============================================================================
// FrameBuffer - RGBA pixel buffer with aliased drawing primitives
// ============================================================================

class FrameBuffer {
public:
  FrameBuffer(int width, int height);

  int width() const { return mWidth; }
  int height() const { return mHeight; }

  // Pixel access
  void setPixel(int x, int y, Pixel color);
  // Whether a point is inside the buffer and the current clip rect.
  bool clipPoint(int x, int y) const;
  Pixel getPixel(int x, int y) const;

  // Drawing primitives (all clipped to buffer bounds + current clip rect)
  void fillRect(int x, int y, int w, int h, Pixel color);
  void frameRect(int x, int y, int w, int h, Pixel color, int penW = 1,
                 int penH = 1);
  void fillRoundRect(int x, int y, int w, int h, int rx, int ry, Pixel color);
  void frameRoundRect(int x, int y, int w, int h, int rx, int ry, Pixel color,
                      int penW = 1, int penH = 1);
  void drawLine(int x0, int y0, int x1, int y1, Pixel color, int penW = 1,
                int penH = 1);
  void invertRect(int x, int y, int w, int h);
  void fillRectPattern(int x, int y, int w, int h, const uint8_t pat[8],
                       Pixel fg, Pixel bg);

  // Buffer operations
  void clear(Pixel color = kWhite);
  void setClipRect(int x, int y, int w, int h);
  void resetClip();

  // Output (24-bit BMP, no external dependencies)
  bool saveBMP(const std::string& path) const;

  // Load from a 24-bit BMP file (matching saveBMP format)
  static FrameBuffer loadBMP(const std::string& path);

  // Comparison helpers
  bool pixelEquals(int x, int y, Pixel expected) const;
  bool regionEquals(int x, int y, int w, int h, Pixel expected) const;
  int diffCount(const FrameBuffer& other) const;

  // Count non-matching pixels in the entire buffer
  int countPixelsNotEqual(Pixel color) const;

  // Raw pixel data access (for preview engine → CGImage)
  const Pixel* data() const { return mPixels.data(); }
  size_t dataSize() const { return mPixels.size() * sizeof(Pixel); }

private:
  int mWidth;
  int mHeight;
  std::vector<Pixel> mPixels;

  // Clip rectangle (in buffer coordinates)
  int mClipX, mClipY, mClipW, mClipH;

  // Helper: set pixel with clip check (no bounds check beyond clip)
  void setPixelClipped(int x, int y, Pixel color);
};

// ============================================================================
// QDState - QuickDraw drawing state for the rasterizer
//
// Managed alongside the existing sCurrentPort in ToolboxStubs.cpp.
// When buffer is nullptr, all drawing operations remain no-ops.
// ============================================================================

struct QDState {
  FrameBuffer* buffer = nullptr;  // nullptr = no-op mode
  Pixel fgColor = kBlack;
  Pixel bgColor = kWhite;
  RGBColor fgRGB = {0, 0, 0};
  RGBColor bgRGB = {65535, 65535, 65535};
  Point penLoc = {0, 0};
  int penWidth = 1;
  int penHeight = 1;
  Rect clipRect = {0, 0, 32767, 32767};

  // Text state
  short textFont = 0;   // font ID (0 = system = Chicago)
  short textSize = 0;    // point size (0 = default 12pt)
  short textFace = 0;    // style bits: 1=bold, 2=italic
};

// ============================================================================
// Global state management
// ============================================================================

// Get the current QD state (always valid)
QDState& state();

// Attach/detach a framebuffer for rendering
// When attached, QD drawing functions write into the buffer.
// When detached (or nullptr), they remain no-ops.
void attachBuffer(FrameBuffer* fb);
void detachBuffer();

// Set the mouse position returned by GetMouse().
// Used by the preview engine before dispatching handleClick().
void setMousePosition(short h, short v);
// Whether the mouse button is down, as Button() and StillDown() report it.
void setMouseButton(bool down);

// Drawing the app did with no frame buffer attached (outside a frame: say
// TextEdit drawing a key at once, or a button showing itself pressed) means
// the screen has changed; the session redraws when it sees it.
void noteOffscreenDrawing();
bool takeOffscreenDrawing();

// Register a resource for the in-memory resource manager.
// Allows GetResource() to return data in the native preview environment.
void registerResource(unsigned int type, short id,
                      const unsigned char* data, long size);

// ============================================================================
// RegionData - Minimal rectangular region for clip operations
//
// The codebase only uses rectangular regions (via RectRgn).
// ============================================================================

struct RegionData {
  Region header;  // rgnSize + rgnBBox (the bounding Rect)
};

} // namespace QDRaster
