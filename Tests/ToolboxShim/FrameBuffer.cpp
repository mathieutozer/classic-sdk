/*
 * FrameBuffer.cpp - Software rasterizer implementation
 *
 * All drawing primitives use integer coordinates with no anti-aliasing,
 * matching Classic Mac's aliased rendering style.
 */

#include "FrameBuffer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace QDRaster {

// ============================================================================
// Global QDState
// ============================================================================

static QDState sState;

QDState& state() { return sState; }

void attachBuffer(FrameBuffer* fb) {
  sState.buffer = fb;
  // Reset drawing state
  sState.fgColor = kBlack;
  sState.bgColor = kWhite;
  sState.fgRGB = {0, 0, 0};
  sState.bgRGB = {65535, 65535, 65535};
  sState.penLoc = {0, 0};
  sState.penWidth = 1;
  sState.penHeight = 1;
  sState.clipRect = {0, 0, 32767, 32767};
  if (fb) {
    fb->resetClip();
  }
}

void detachBuffer() {
  sState.buffer = nullptr;
}

// ============================================================================
// FrameBuffer construction
// ============================================================================

FrameBuffer::FrameBuffer(int width, int height)
    : mWidth(width)
    , mHeight(height)
    , mPixels(width * height, kWhite)
    , mClipX(0)
    , mClipY(0)
    , mClipW(width)
    , mClipH(height) {}

// ============================================================================
// Pixel access
// ============================================================================

void FrameBuffer::setPixel(int x, int y, Pixel color) {
  if (x >= 0 && x < mWidth && y >= 0 && y < mHeight) {
    mPixels[y * mWidth + x] = color;
  }
}

Pixel FrameBuffer::getPixel(int x, int y) const {
  if (x >= 0 && x < mWidth && y >= 0 && y < mHeight) {
    return mPixels[y * mWidth + x];
  }
  return {0, 0, 0, 0};
}

// ============================================================================
// Clipping
// ============================================================================

bool FrameBuffer::clipPoint(int x, int y) const {
  return x >= mClipX && x < mClipX + mClipW &&
         y >= mClipY && y < mClipY + mClipH &&
         x >= 0 && x < mWidth && y >= 0 && y < mHeight;
}

void FrameBuffer::setPixelClipped(int x, int y, Pixel color) {
  if (clipPoint(x, y)) {
    mPixels[y * mWidth + x] = color;
  }
}

void FrameBuffer::setClipRect(int x, int y, int w, int h) {
  // Intersect with buffer bounds
  int x1 = std::max(0, x);
  int y1 = std::max(0, y);
  int x2 = std::min(mWidth, x + w);
  int y2 = std::min(mHeight, y + h);
  mClipX = x1;
  mClipY = y1;
  mClipW = std::max(0, x2 - x1);
  mClipH = std::max(0, y2 - y1);
}

void FrameBuffer::resetClip() {
  mClipX = 0;
  mClipY = 0;
  mClipW = mWidth;
  mClipH = mHeight;
}

// ============================================================================
// Buffer operations
// ============================================================================

void FrameBuffer::clear(Pixel color) {
  std::fill(mPixels.begin(), mPixels.end(), color);
}

// ============================================================================
// Drawing primitives
// ============================================================================

void FrameBuffer::fillRect(int x, int y, int w, int h, Pixel color) {
  // Clip to buffer + clip rect
  int x1 = std::max({x, mClipX, 0});
  int y1 = std::max({y, mClipY, 0});
  int x2 = std::min({x + w, mClipX + mClipW, mWidth});
  int y2 = std::min({y + h, mClipY + mClipH, mHeight});

  for (int py = y1; py < y2; py++) {
    for (int px = x1; px < x2; px++) {
      mPixels[py * mWidth + px] = color;
    }
  }
}

void FrameBuffer::frameRect(int x, int y, int w, int h, Pixel color,
                             int penW, int penH) {
  if (w <= 0 || h <= 0) return;

  // Top edge
  fillRect(x, y, w, penH, color);
  // Bottom edge
  fillRect(x, y + h - penH, w, penH, color);
  // Left edge
  fillRect(x, y + penH, penW, h - 2 * penH, color);
  // Right edge
  fillRect(x + w - penW, y + penH, penW, h - 2 * penH, color);
}

void FrameBuffer::invertRect(int x, int y, int w, int h) {
  int x1 = std::max({x, mClipX, 0});
  int y1 = std::max({y, mClipY, 0});
  int x2 = std::min({x + w, mClipX + mClipW, mWidth});
  int y2 = std::min({y + h, mClipY + mClipH, mHeight});

  for (int py = y1; py < y2; py++) {
    for (int px = x1; px < x2; px++) {
      Pixel& p = mPixels[py * mWidth + px];
      p.r = 255 - p.r;
      p.g = 255 - p.g;
      p.b = 255 - p.b;
    }
  }
}

void FrameBuffer::fillRectPattern(int x, int y, int w, int h,
                                   const uint8_t pat[8], Pixel fg, Pixel bg) {
  int x1 = std::max({x, mClipX, 0});
  int y1 = std::max({y, mClipY, 0});
  int x2 = std::min({x + w, mClipX + mClipW, mWidth});
  int y2 = std::min({y + h, mClipY + mClipH, mHeight});

  for (int py = y1; py < y2; py++) {
    uint8_t row = pat[py % 8];
    for (int px = x1; px < x2; px++) {
      // Pattern bit: MSB is leftmost pixel
      bool bit = (row >> (7 - (px % 8))) & 1;
      mPixels[py * mWidth + px] = bit ? fg : bg;
    }
  }
}

// ============================================================================
// Line drawing
//
// Classic Mac lines are drawn with a rectangular pen (penW x penH).
// For the GA controls, lines are mostly horizontal or vertical,
// so we optimize for those cases.
// ============================================================================

void FrameBuffer::drawLine(int x0, int y0, int x1, int y1, Pixel color,
                            int penW, int penH) {
  // Single-pixel pen or H/V lines use simple fill
  if (x0 == x1 && y0 == y1) {
    // Single point
    fillRect(x0, y0, penW, penH, color);
    return;
  }

  if (y0 == y1) {
    // Horizontal line
    int minX = std::min(x0, x1);
    int maxX = std::max(x0, x1);
    fillRect(minX, y0, maxX - minX + penW, penH, color);
    return;
  }

  if (x0 == x1) {
    // Vertical line
    int minY = std::min(y0, y1);
    int maxY = std::max(y0, y1);
    fillRect(x0, minY, penW, maxY - minY + penH, color);
    return;
  }

  // General case: Bresenham's line algorithm with pen rectangle
  int dx = std::abs(x1 - x0);
  int dy = std::abs(y1 - y0);
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx - dy;

  int cx = x0, cy = y0;
  while (true) {
    fillRect(cx, cy, penW, penH, color);
    if (cx == x1 && cy == y1) break;

    int e2 = 2 * err;
    if (e2 > -dy) {
      err -= dy;
      cx += sx;
    }
    if (e2 < dx) {
      err += dx;
      cy += sy;
    }
  }
}

// ============================================================================
// Rounded rectangles
//
// Classic Mac rounded rects use quarter-ellipse corners.
// For the small radii used by GA controls (typically 4-8px),
// we test each corner pixel with the ellipse equation.
// ============================================================================

// Helper: test if point (px, py) is inside a quarter-ellipse of radius (rx, ry)
// centered at (cx, cy). Tests the quadrant defined by direction (dx, dy).
static bool insideCorner(int px, int py, int cx, int cy, int rx, int ry) {
  if (rx <= 0 || ry <= 0) return true;
  float dx = static_cast<float>(px - cx);
  float dy = static_cast<float>(py - cy);
  float frx = static_cast<float>(rx);
  float fry = static_cast<float>(ry);
  return (dx * dx) / (frx * frx) + (dy * dy) / (fry * fry) <= 1.0f;
}

void FrameBuffer::fillRoundRect(int x, int y, int w, int h, int rx, int ry,
                                  Pixel color) {
  if (w <= 0 || h <= 0) return;

  // Clamp radii to half the dimension
  rx = std::min(rx, w / 2);
  ry = std::min(ry, h / 2);

  for (int py = y; py < y + h; py++) {
    for (int px = x; px < x + w; px++) {
      bool inside = true;

      // Check corner regions
      if (px < x + rx && py < y + ry) {
        // Top-left corner
        inside = insideCorner(px, py, x + rx, y + ry, rx, ry);
      } else if (px >= x + w - rx && py < y + ry) {
        // Top-right corner
        inside = insideCorner(px, py, x + w - 1 - rx, y + ry, rx, ry);
      } else if (px < x + rx && py >= y + h - ry) {
        // Bottom-left corner
        inside = insideCorner(px, py, x + rx, y + h - 1 - ry, rx, ry);
      } else if (px >= x + w - rx && py >= y + h - ry) {
        // Bottom-right corner
        inside = insideCorner(px, py, x + w - 1 - rx, y + h - 1 - ry, rx, ry);
      }

      if (inside) {
        setPixelClipped(px, py, color);
      }
    }
  }
}

void FrameBuffer::frameRoundRect(int x, int y, int w, int h, int rx, int ry,
                                   Pixel color, int penW, int penH) {
  if (w <= 0 || h <= 0) return;

  // Clamp radii
  rx = std::min(rx, w / 2);
  ry = std::min(ry, h / 2);

  // Frame = fill outer - fill inner
  // For each pixel, check if it's inside the outer rounded rect
  // but outside the inner rounded rect (inset by pen size)
  int ix = x + penW;
  int iy = y + penH;
  int iw = w - 2 * penW;
  int ih = h - 2 * penH;
  int irx = std::max(0, rx - penW);
  int iry = std::max(0, ry - penH);

  for (int py = y; py < y + h; py++) {
    for (int px = x; px < x + w; px++) {
      bool inOuter = true;
      bool inInner = false;

      // Check outer corners
      if (px < x + rx && py < y + ry) {
        inOuter = insideCorner(px, py, x + rx, y + ry, rx, ry);
      } else if (px >= x + w - rx && py < y + ry) {
        inOuter = insideCorner(px, py, x + w - 1 - rx, y + ry, rx, ry);
      } else if (px < x + rx && py >= y + h - ry) {
        inOuter = insideCorner(px, py, x + rx, y + h - 1 - ry, rx, ry);
      } else if (px >= x + w - rx && py >= y + h - ry) {
        inOuter = insideCorner(px, py, x + w - 1 - rx, y + h - 1 - ry, rx, ry);
      }

      if (!inOuter) continue;

      // Check if inside inner rect
      if (iw > 0 && ih > 0 &&
          px >= ix && px < ix + iw && py >= iy && py < iy + ih) {
        inInner = true;

        // Check inner corners
        if (px < ix + irx && py < iy + iry) {
          inInner = insideCorner(px, py, ix + irx, iy + iry, irx, iry);
        } else if (px >= ix + iw - irx && py < iy + iry) {
          inInner = insideCorner(px, py, ix + iw - 1 - irx, iy + iry, irx, iry);
        } else if (px < ix + irx && py >= iy + ih - iry) {
          inInner = insideCorner(px, py, ix + irx, iy + ih - 1 - iry, irx, iry);
        } else if (px >= ix + iw - irx && py >= iy + ih - iry) {
          inInner = insideCorner(px, py, ix + iw - 1 - irx, iy + ih - 1 - iry,
                                 irx, iry);
        }
      }

      if (!inInner) {
        setPixelClipped(px, py, color);
      }
    }
  }
}

// ============================================================================
// BMP output (24-bit, no external dependencies)
//
// 54-byte header + bottom-up BGR pixel data with row padding to 4 bytes.
// ============================================================================

bool FrameBuffer::saveBMP(const std::string& path) const {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;

  int rowBytes = ((mWidth * 3 + 3) / 4) * 4;  // Pad to 4-byte boundary
  int imageSize = rowBytes * mHeight;
  int fileSize = 54 + imageSize;

  // BMP file header (14 bytes)
  uint8_t fileHeader[14] = {};
  fileHeader[0] = 'B';
  fileHeader[1] = 'M';
  fileHeader[2] = fileSize & 0xFF;
  fileHeader[3] = (fileSize >> 8) & 0xFF;
  fileHeader[4] = (fileSize >> 16) & 0xFF;
  fileHeader[5] = (fileSize >> 24) & 0xFF;
  fileHeader[10] = 54;  // Pixel data offset

  // DIB header (40 bytes)
  uint8_t dibHeader[40] = {};
  dibHeader[0] = 40;  // Header size
  dibHeader[4] = mWidth & 0xFF;
  dibHeader[5] = (mWidth >> 8) & 0xFF;
  dibHeader[6] = (mWidth >> 16) & 0xFF;
  dibHeader[7] = (mWidth >> 24) & 0xFF;
  dibHeader[8] = mHeight & 0xFF;
  dibHeader[9] = (mHeight >> 8) & 0xFF;
  dibHeader[10] = (mHeight >> 16) & 0xFF;
  dibHeader[11] = (mHeight >> 24) & 0xFF;
  dibHeader[12] = 1;   // Planes
  dibHeader[14] = 24;  // Bits per pixel
  dibHeader[20] = imageSize & 0xFF;
  dibHeader[21] = (imageSize >> 8) & 0xFF;
  dibHeader[22] = (imageSize >> 16) & 0xFF;
  dibHeader[23] = (imageSize >> 24) & 0xFF;

  std::fwrite(fileHeader, 1, 14, f);
  std::fwrite(dibHeader, 1, 40, f);

  // Write pixels bottom-up, BGR
  std::vector<uint8_t> row(rowBytes, 0);
  for (int y = mHeight - 1; y >= 0; y--) {
    for (int x = 0; x < mWidth; x++) {
      const Pixel& p = mPixels[y * mWidth + x];
      row[x * 3 + 0] = p.b;
      row[x * 3 + 1] = p.g;
      row[x * 3 + 2] = p.r;
    }
    std::fwrite(row.data(), 1, rowBytes, f);
  }

  std::fclose(f);
  return true;
}

// ============================================================================
// BMP loading (24-bit, matching saveBMP format)
// ============================================================================

FrameBuffer FrameBuffer::loadBMP(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    return FrameBuffer(0, 0);
  }

  // Read file header (14 bytes)
  uint8_t fileHeader[14];
  if (std::fread(fileHeader, 1, 14, f) != 14 ||
      fileHeader[0] != 'B' || fileHeader[1] != 'M') {
    std::fclose(f);
    return FrameBuffer(0, 0);
  }

  uint32_t dataOffset = fileHeader[10] | (fileHeader[11] << 8) |
                         (fileHeader[12] << 16) | (fileHeader[13] << 24);

  // Read DIB header (at least 40 bytes)
  uint8_t dibHeader[40];
  if (std::fread(dibHeader, 1, 40, f) != 40) {
    std::fclose(f);
    return FrameBuffer(0, 0);
  }

  int width = dibHeader[4] | (dibHeader[5] << 8) |
              (dibHeader[6] << 16) | (dibHeader[7] << 24);
  int32_t rawHeight = static_cast<int32_t>(
    dibHeader[8] | (dibHeader[9] << 8) |
    (dibHeader[10] << 16) | (dibHeader[11] << 24));
  int bpp = dibHeader[14] | (dibHeader[15] << 8);

  // Negative height = top-down BMP, positive = bottom-up
  bool topDown = (rawHeight < 0);
  int height = topDown ? -rawHeight : rawHeight;

  if (bpp != 24 || width <= 0 || height <= 0) {
    std::fclose(f);
    return FrameBuffer(0, 0);
  }

  FrameBuffer fb(width, height);

  // Seek to pixel data
  std::fseek(f, dataOffset, SEEK_SET);

  int rowBytes = ((width * 3 + 3) / 4) * 4;
  std::vector<uint8_t> row(rowBytes);

  for (int i = 0; i < height; i++) {
    int y = topDown ? i : (height - 1 - i);
    if (std::fread(row.data(), 1, rowBytes, f) != static_cast<size_t>(rowBytes)) {
      break;
    }
    for (int x = 0; x < width; x++) {
      fb.setPixel(x, y, {row[x * 3 + 2], row[x * 3 + 1], row[x * 3 + 0], 255});
    }
  }

  std::fclose(f);
  return fb;
}

// ============================================================================
// Comparison helpers
// ============================================================================

bool FrameBuffer::pixelEquals(int x, int y, Pixel expected) const {
  return getPixel(x, y) == expected;
}

bool FrameBuffer::regionEquals(int x, int y, int w, int h,
                                Pixel expected) const {
  for (int py = y; py < y + h; py++) {
    for (int px = x; px < x + w; px++) {
      if (getPixel(px, py) != expected) return false;
    }
  }
  return true;
}

int FrameBuffer::diffCount(const FrameBuffer& other) const {
  if (mWidth != other.mWidth || mHeight != other.mHeight) {
    return mWidth * mHeight;  // Completely different
  }
  int count = 0;
  for (size_t i = 0; i < mPixels.size(); i++) {
    if (mPixels[i] != other.mPixels[i]) count++;
  }
  return count;
}

int FrameBuffer::countPixelsNotEqual(Pixel color) const {
  int count = 0;
  for (const auto& p : mPixels) {
    if (p != color) count++;
  }
  return count;
}

} // namespace QDRaster
