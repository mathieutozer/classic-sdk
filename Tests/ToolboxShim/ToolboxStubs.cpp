#include <chrono>
#include <ctime>
#include <unistd.h>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <mutex>
/*
 * ToolboxStubs.cpp - Toolbox implementations for Classic Mac testing
 *
 * This file provides implementations for the Classic Mac Toolbox functions
 * declared in Multiverse.h (from Retro68's Multiversal Interfaces). These
 * stubs allow ClassicUI to compile and run on modern macOS for testing.
 *
 * Phase 1: Geometry functions (InsetRect, OffsetRect, PtInRect) have real
 * implementations. Non-geometry functions were no-ops.
 *
 * Phase 2: Drawing primitives (EraseRect, PaintRect, FrameRect, MoveTo,
 * LineTo, etc.) now render into a QDRaster::FrameBuffer when one is
 * attached. When no buffer is attached (default), they remain no-ops,
 * preserving backward compatibility with existing tests.
 */

#include "ToolboxCompat.h"
#include "FrameBuffer.h"
#include "CoreTextRenderer.h"
#include "MacFonts.h"

#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

// ============================================================================
// QDGlobals - the global QuickDraw state
//
// QDGlobals uses #pragma pack(2) from Multiverse.h which misaligns pointer
// members on arm64. Zero-initialize and set up screenBits at runtime.
// ============================================================================

static GrafPort sDefaultPort = {};

// Zero-init qd; thePort and screenBits set at runtime via static constructor
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunaligned-access"
QDGlobals qd = {};

static struct QDInit {
  QDInit() {
    qd.screenBits.bounds = {0, 0, 480, 640};
    qd.thePort = &sDefaultPort;
    // QuickDraw's standard patterns, as InitGraf sets them.
    for (int row = 0; row < 8; row++) {
      qd.white.pat[row] = 0x00;
      qd.black.pat[row] = 0xFF;
      qd.gray.pat[row] = row % 2 ? 0x55 : 0xAA;
      qd.ltGray.pat[row] = row % 2 ? 0x22 : 0x88;
      qd.dkGray.pat[row] = row % 2 ? 0xDD : 0x77;
    }
  }
} sQdInit;
#pragma clang diagnostic pop

// ============================================================================
// Toolbox Initialization (all no-ops)
// ============================================================================

void InitGraf(GrafPtr*) {}
void InitFonts() {}
void InitWindows() {}
void InitMenus() {}
void InitDialogs(ProcPtr) {}
void InitCursor() {}

// ============================================================================
// Port Management
// ============================================================================

static GrafPtr sCurrentPort = &sDefaultPort;

void SetPort(GrafPtr p) { sCurrentPort = p; }
void GetPort(GrafPtr* pp) { if (pp) *pp = sCurrentPort; }

// ============================================================================
// Geometric Helpers (real implementations - tests depend on these)
// ============================================================================

void InsetRect(Rect* r, INTEGER dh, INTEGER dv) {
  if (!r) return;
  r->left += dh;
  r->right -= dh;
  r->top += dv;
  r->bottom -= dv;
}

void OffsetRect(Rect* r, INTEGER dh, INTEGER dv) {
  if (!r) return;
  r->left += dh;
  r->right += dh;
  r->top += dv;
  r->bottom += dv;
}

Boolean EqualRect(const Rect* a, const Rect* b) {
  return a->top == b->top && a->left == b->left && a->bottom == b->bottom && a->right == b->right;
}

Boolean PtInRect(Point p, const Rect* r) {
  if (!r) return false;
  return p.h >= r->left && p.h < r->right &&
         p.v >= r->top && p.v < r->bottom;
}

// ============================================================================
// Drawing Primitives (FrameBuffer-backed when buffer attached, no-op otherwise)
// ============================================================================

// Helper: convert Rect (top,left,bottom,right) to x,y,w,h
static inline void rectToXYWH(const Rect* r, int& x, int& y, int& w, int& h) {
  x = r->left;
  y = r->top;
  w = r->right - r->left;
  h = r->bottom - r->top;
}

// Classic Mac color constants → RGB
static QDRaster::Pixel colorConstantToPixel(LONGINT color) {
  switch (color) {
    case blackColor:   return {0, 0, 0, 255};
    case whiteColor:   return {255, 255, 255, 255};
    case redColor:     return {221, 0, 0, 255};
    case greenColor:   return {0, 128, 0, 255};
    case blueColor:    return {0, 0, 221, 255};
    case cyanColor:    return {0, 221, 221, 255};
    case magentaColor: return {221, 0, 221, 255};
    case yellowColor:  return {221, 221, 0, 255};
    default:           return {0, 0, 0, 255};
  }
}

void MoveTo(INTEGER h, INTEGER v) {
  auto& s = QDRaster::state();
  s.penLoc.h = h;
  s.penLoc.v = v;
}

void LineTo(INTEGER h, INTEGER v) {
  auto& s = QDRaster::state();
  if (s.buffer) {
    s.buffer->drawLine(s.penLoc.h, s.penLoc.v, h, v,
                       s.fgColor, s.penWidth, s.penHeight);
  }
  s.penLoc.h = h;
  s.penLoc.v = v;
}

void PenNormal() {
  auto& s = QDRaster::state();
  s.penWidth = 1;
  s.penHeight = 1;
  s.fgColor = QDRaster::kBlack;
  s.fgRGB = {0, 0, 0};
}

void GetPenState(PenState* ps) {
  if (!ps) return;
  auto& s = QDRaster::state();
  ps->pnLoc = s.penLoc;
  ps->pnSize.h = s.penWidth;
  ps->pnSize.v = s.penHeight;
  ps->pnMode = 0;
  ps->pnPat = {};
}

void SetPenState(PenState* ps) {
  if (!ps) return;
  auto& s = QDRaster::state();
  s.penLoc = ps->pnLoc;
  s.penWidth = ps->pnSize.h;
  s.penHeight = ps->pnSize.v;
}

// No patterned pens here: a pattern draws in the grey it averages to, so a
// 50% grey rule shows as mid-grey, as QuickDraw's dither reads on screen.
// PenNormal puts the pen back to black.
void PenPat(const Pattern* pat) {
  if (!pat) return;
  int ink = 0;
  for (int row = 0; row < 8; row++) {
    for (int bit = 0; bit < 8; bit++) ink += (pat->pat[row] >> bit) & 1;
  }
  auto& s = QDRaster::state();
  uint8_t level = uint8_t(255 - ink * 255 / 64);
  s.fgColor = {level, level, level, 255};
  s.fgRGB = QDRaster::toRGBColor(s.fgColor);
}

void PenSize(INTEGER width, INTEGER height) {
  auto& s = QDRaster::state();
  s.penWidth = width;
  s.penHeight = height;
}

void ForeColor(LONGINT color) {
  auto& s = QDRaster::state();
  s.fgColor = colorConstantToPixel(color);
  s.fgRGB = QDRaster::toRGBColor(s.fgColor);
}

void BackColor(LONGINT color) {
  auto& s = QDRaster::state();
  s.bgColor = colorConstantToPixel(color);
  s.bgRGB = QDRaster::toRGBColor(s.bgColor);
}

void RGBForeColor(RGBColor* c) {
  if (!c) return;
  auto& s = QDRaster::state();
  s.fgRGB = *c;
  s.fgColor = QDRaster::fromRGBColor(*c);
}

void RGBBackColor(RGBColor* c) {
  if (!c) return;
  auto& s = QDRaster::state();
  s.bgRGB = *c;
  s.bgColor = QDRaster::fromRGBColor(*c);
}

void GetForeColor(RGBColor* c) {
  if (!c) return;
  *c = QDRaster::state().fgRGB;
}

void GetBackColor(RGBColor* c) {
  if (!c) return;
  *c = QDRaster::state().bgRGB;
}

void EraseRect(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->fillRect(x, y, w, h, s.bgColor);
}

void PaintRect(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->fillRect(x, y, w, h, s.fgColor);
}

void FrameRect(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->frameRect(x, y, w, h, s.fgColor, s.penWidth, s.penHeight);
}

void InvalRect(const Rect*) {}

void FrameRoundRect(const Rect* r, INTEGER ovalWidth, INTEGER ovalHeight) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  // QuickDraw ovalWidth/ovalHeight are full diameters; radius = half
  s.buffer->frameRoundRect(x, y, w, h, ovalWidth / 2, ovalHeight / 2,
                           s.fgColor, s.penWidth, s.penHeight);
}

void PaintRoundRect(const Rect* r, INTEGER ovalWidth, INTEGER ovalHeight) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->fillRoundRect(x, y, w, h, ovalWidth / 2, ovalHeight / 2,
                          s.fgColor);
}

// An oval is a rounded rectangle whose corners are half its size.
void FrameOval(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->frameRoundRect(x, y, w, h, w / 2, h / 2, s.fgColor, s.penWidth, s.penHeight);
}

void PaintOval(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->fillRoundRect(x, y, w, h, w / 2, h / 2, s.fgColor);
}

void EraseOval(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->fillRoundRect(x, y, w, h, w / 2, h / 2, s.bgColor);
}

void DrawPicture(PicHandle, const Rect*) {}
void KillPicture(PicHandle) {}

// ============================================================================
// Text Drawing (CoreText-backed via ChicagoFLF font)
// ============================================================================

void TextFont(INTEGER id) {
  QDRaster::state().textFont = id;
}

void TextFace(INTEGER face) {
  QDRaster::state().textFace = face;
}

void TextSize(INTEGER size) {
  QDRaster::state().textSize = size;
}

// Transfer modes aren't emulated; text draws in the foreground color.
// Text's transfer mode. srcBic clears the text's pixels: white text, for
// a black box's label (a selected row, today in a calendar).
static INTEGER sTextMode = 1;  // srcOr
void TextMode(INTEGER mode) { sTextMode = mode; }
static QDRaster::Pixel textColor() {
  return sTextMode == 3 ? QDRaster::kWhite : QDRaster::state().fgColor;
}

// Helper: composite a TextBitmap into the FrameBuffer at baseline position
static void compositeTextBitmap(const QDRaster::TextBitmap& bmp,
                                QDRaster::FrameBuffer* fb,
                                int baselineX, int baselineY,
                                QDRaster::Pixel color) {
  if (bmp.pixels.empty() || !fb) return;

  int destStartX = baselineX;
  int destStartY = baselineY - bmp.ascent;

  for (int row = 0; row < bmp.height; row++) {
    int destY = destStartY + row;
    for (int col = 0; col < bmp.width; col++) {
      size_t offset = (row * bmp.width + col) * 4;
      uint8_t a = bmp.pixels[offset + 3];  // Alpha channel

      if (a > 0) {
        int destX = destStartX + col;
        if (!fb->clipPoint(destX, destY)) continue;  // the port's clip, as QuickDraw honours it
        if (a > 128) {
          fb->setPixel(destX, destY, color);
        } else {
          // Semi-transparent: blend with existing pixel
          QDRaster::Pixel existing = fb->getPixel(destX, destY);
          float af = a / 255.0f;
          QDRaster::Pixel blended = {
            (uint8_t)(color.r * af + existing.r * (1.0f - af)),
            (uint8_t)(color.g * af + existing.g * (1.0f - af)),
            (uint8_t)(color.b * af + existing.b * (1.0f - af)),
            255
          };
          fb->setPixel(destX, destY, blended);
        }
      }
    }
  }
}

// The Mac's own bitmap font for the port's font, size and style, if the
// preview has the Mac's fonts and one fits (MacFonts.h).
static QDRaster::MacFontStrike macFont() {
  if (!QDRaster::state().buffer) QDRaster::noteOffscreenDrawing();
  auto& st = QDRaster::state();
  return QDRaster::findMacFont(st.textFont, st.textSize, st.textFace);
}

void DrawString(ConstStringPtr s) {
  if (!s || s[0] == 0) return;
  auto& st = QDRaster::state();
  int len = s[0];
  const char* text = reinterpret_cast<const char*>(&s[1]);

  if (auto font = macFont()) {
    st.penLoc.h += QDRaster::macDrawText(st.buffer, font, st.textFace, text, len, st.penLoc.h, st.penLoc.v,
                                         textColor());
    return;
  }
  if (!st.buffer) QDRaster::noteOffscreenDrawing();
  if (st.buffer) {
    auto bmp = QDRaster::renderTextBitmap(text, len, st.textSize, st.textFace);
    compositeTextBitmap(bmp, st.buffer, st.penLoc.h, st.penLoc.v, textColor());
  }

  // Advance pen by text width (even without buffer)
  int w = QDRaster::measureTextWidth(text, len, st.textSize);
  st.penLoc.h += w;
}

void DrawText(Ptr text, INTEGER first, INTEGER count) {
  if (!text || count <= 0) return;
  auto& st = QDRaster::state();
  const char* str = text + first;

  if (auto font = macFont()) {
    st.penLoc.h += QDRaster::macDrawText(st.buffer, font, st.textFace, str, count, st.penLoc.h, st.penLoc.v,
                                         textColor());
    return;
  }
  if (!st.buffer) QDRaster::noteOffscreenDrawing();
  if (st.buffer) {
    auto bmp = QDRaster::renderTextBitmap(str, count, st.textSize, st.textFace);
    compositeTextBitmap(bmp, st.buffer, st.penLoc.h, st.penLoc.v, textColor());
  }

  // Advance pen by text width (even without buffer)
  int w = QDRaster::measureTextWidth(str, count, st.textSize);
  st.penLoc.h += w;
}

INTEGER StringWidth(ConstStringPtr s) {
  if (!s || s[0] == 0) return 0;
  const char* text = reinterpret_cast<const char*>(&s[1]);
  if (auto font = macFont()) return QDRaster::macTextWidth(font, QDRaster::state().textFace, text, s[0]);
  return QDRaster::measureTextWidth(text, s[0], QDRaster::state().textSize);
}

// Cuts the string to fit, ending it with an ellipsis.
INTEGER TruncString(INTEGER width, Str255 string, TruncCode) {
  if (!string || StringWidth(string) <= width) return 0;
  // One character fewer each time, the last one an ellipsis (Mac OS Roman).
  while (string[0] > 1) {
    string[0]--;
    string[string[0]] = 0xC9;
    if (StringWidth(string) <= width) break;
  }
  return 1;
}

INTEGER TextWidth(Ptr text, INTEGER first, INTEGER count) {
  if (!text || count <= 0) return 0;
  if (auto font = macFont()) return QDRaster::macTextWidth(font, QDRaster::state().textFace, text + first, count);
  return QDRaster::measureTextWidth(text + first, count,
                                    QDRaster::state().textSize);
}

void GetFontInfo(FontInfo* ip) {
  if (!ip) return;
  if (auto font = macFont()) {
    QDRaster::macFontInfo(font, QDRaster::state().textFace, &ip->ascent, &ip->descent, &ip->widMax, &ip->leading);
    return;
  }
  auto m = QDRaster::getFontMetrics(QDRaster::state().textSize);
  ip->ascent = m.ascent;
  ip->descent = m.descent;
  ip->widMax = m.widMax;
  ip->leading = m.leading;
}

// ============================================================================
// Coordinate Conversion (no-ops)
// ============================================================================

void LocalToGlobal(Point*) {}
void GlobalToLocal(Point*) {}

// ============================================================================
// Region Operations (rectangular region implementation)
// ============================================================================

RgnHandle NewRgn() {
  auto* rd = new QDRaster::RegionData();
  std::memset(&rd->header, 0, sizeof(Region));
  rd->header.rgnSize = sizeof(Region);
  rd->header.rgnBBox = {0, 0, 0, 0};
  // Return a handle (pointer to pointer)
  auto** handle = new QDRaster::RegionData*;
  *handle = rd;
  return reinterpret_cast<RgnHandle>(handle);
}

void DisposeRgn(RgnHandle rgn) {
  if (!rgn) return;
  auto** handle = reinterpret_cast<QDRaster::RegionData**>(rgn);
  delete *handle;
  delete handle;
}

void SetClip(RgnHandle rgn) {
  auto& s = QDRaster::state();
  if (!rgn) return;
  auto** handle = reinterpret_cast<QDRaster::RegionData**>(rgn);
  if (!*handle) return;
  s.clipRect = (*handle)->header.rgnBBox;
  if (s.buffer) {
    s.buffer->setClipRect(s.clipRect.left, s.clipRect.top,
                          s.clipRect.right - s.clipRect.left,
                          s.clipRect.bottom - s.clipRect.top);
  }
}

void GetClip(RgnHandle rgn) {
  if (!rgn) return;
  auto** handle = reinterpret_cast<QDRaster::RegionData**>(rgn);
  if (!*handle) return;
  (*handle)->header.rgnBBox = QDRaster::state().clipRect;
}

void ClipRect(Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  s.clipRect = *r;
  if (s.buffer) {
    s.buffer->setClipRect(r->left, r->top,
                          r->right - r->left, r->bottom - r->top);
  }
}

// ============================================================================
// Polygon Operations (stubs)
// ============================================================================

PolyHandle OpenPoly() { return nullptr; }
void ClosePoly() {}
void KillPoly(PolyHandle) {}
void FillPoly(PolyHandle, const Pattern*) {}

// ============================================================================
// Window Management (stubs)
// ============================================================================

// Helper: allocate a WindowRecord with portRect in local coordinates
static WindowPtr allocWindowRecord(const Rect* bounds) {
  WindowRecord* wr = new WindowRecord{};
  std::memset(wr, 0, sizeof(WindowRecord));
  if (bounds) {
    // Set portRect in local coordinates (Classic Mac convention: origin at 0,0)
    wr->port.portRect.top = 0;
    wr->port.portRect.left = 0;
    wr->port.portRect.right = bounds->right - bounds->left;
    wr->port.portRect.bottom = bounds->bottom - bounds->top;
  }
  return reinterpret_cast<WindowPtr>(&wr->port);
}

WindowPtr NewWindow(void*, const Rect* bounds, ConstStringPtr, Boolean,
                    INTEGER, WindowPtr, Boolean, LONGINT) {
  return allocWindowRecord(bounds);
}

WindowPtr NewCWindow(void*, const Rect* bounds, ConstStringPtr, Boolean,
                     INTEGER, WindowPtr, Boolean, LONGINT) {
  return allocWindowRecord(bounds);
}

WindowPtr GetNewWindow(INTEGER, void*, WindowPtr) { return nullptr; }
WindowPtr GetNewCWindow(INTEGER, void*, WindowPtr) { return nullptr; }

void DisposeWindow(WindowPtr w) {
  if (w) delete reinterpret_cast<WindowRecord*>(w);
}
void SelectWindow(WindowPtr) {}
void SizeWindow(WindowPtr w, INTEGER width, INTEGER height, Boolean) {
  if (w) {
    w->portRect.right = w->portRect.left + width;
    w->portRect.bottom = w->portRect.top + height;
  }
}
void DragWindow(WindowPtr, Point, const Rect*) {}
LONGINT GrowWindow(WindowPtr, Point, const Rect*) { return 0; }
void ZoomWindow(WindowPtr, INTEGER, Boolean) {}
INTEGER FindWindow(Point, WindowPtr*) { return 0; }
WindowPtr FrontWindow() { return nullptr; }
Boolean TrackGoAway(WindowPtr, Point) { return false; }
Boolean TrackBox(WindowPtr, Point, INTEGER) { return false; }
void BeginUpdate(WindowPtr) {}
void EndUpdate(WindowPtr) {}
void DrawGrowIcon(WindowPtr) {}
void ShowWindow(WindowPtr) {}
void HideWindow(WindowPtr) {}

// ============================================================================
// Control Management (stubs)
// ============================================================================

ControlHandle NewControl(WindowPtr, const Rect*, ConstStringPtr, Boolean,
                         INTEGER, INTEGER, INTEGER, INTEGER, LONGINT) {
  return nullptr;
}

ControlHandle GetNewControl(INTEGER, WindowPtr) { return nullptr; }
void DisposeControl(ControlHandle) {}
void DrawControls(WindowPtr) {}
void HiliteControl(ControlHandle, INTEGER) {}
INTEGER TrackControl(ControlHandle, Point, ControlActionUPP) { return 0; }
INTEGER GetControlValue(ControlHandle) { return 0; }
void SetControlValue(ControlHandle, INTEGER) {}
void SetControlMinimum(ControlHandle, INTEGER) {}
void SetControlMaximum(ControlHandle, INTEGER) {}
INTEGER GetControlMaximum(ControlHandle) { return 0; }
void MoveControl(ControlHandle, INTEGER, INTEGER) {}
void SizeControl(ControlHandle, INTEGER, INTEGER) {}

// ============================================================================
// TextEdit (stubs)
// ============================================================================

// TextEdit: TextEditStandIn.cpp.

// ============================================================================
// Menu Management (stubs)
// ============================================================================

MenuHandle NewMenu(INTEGER, ConstStringPtr) { return nullptr; }
MenuHandle GetMenuHandle(INTEGER) { return nullptr; }
void InsertMenu(MenuHandle, INTEGER) {}
void DeleteMenu(INTEGER) {}
void DrawMenuBar() {}
void AppendMenu(MenuHandle, ConstStringPtr) {}
void AppendResMenu(MenuHandle, ResType) {}
void SetMenuItemText(MenuHandle, INTEGER, ConstStringPtr) {}
void CheckItem(MenuHandle, INTEGER, Boolean) {}
void EnableItem(MenuHandle, INTEGER) {}
void DisableItem(MenuHandle, INTEGER) {}
void SetItemCmd(MenuHandle, INTEGER, CharParameter) {}
void HiliteMenu(INTEGER) {}
LONGINT MenuSelect(Point) { return 0; }
LONGINT MenuKey(CharParameter) { return 0; }
INTEGER CountMItems(MenuHandle) { return 0; }
LONGINT PopUpMenuSelect(MenuHandle, INTEGER, INTEGER, INTEGER) { return 0; }

// ============================================================================
// Memory Manager
// ============================================================================

// Track allocated handle sizes for GetHandleSize
static std::unordered_map<Handle, Size> sHandleSizes;

Handle NewHandle(Size s) {
  if (s <= 0) return nullptr;
  // Allocate master pointer (Handle is Ptr*, i.e. a pointer to a pointer)
  Ptr* master = static_cast<Ptr*>(std::malloc(sizeof(Ptr)));
  if (!master) return nullptr;
  *master = static_cast<Ptr>(std::malloc(s));
  if (!*master) { std::free(master); return nullptr; }
  std::memset(*master, 0, s);
  sHandleSizes[master] = s;
  return master;
}

void DisposeHandle(Handle h) {
  if (!h) return;
  if (*h) std::free(*h);
  sHandleSizes.erase(h);
  std::free(h);
}

void HLock(Handle) {}
void HUnlock(Handle) {}

Size GetHandleSize(Handle h) {
  if (!h) return 0;
  auto it = sHandleSizes.find(h);
  return it != sHandleSizes.end() ? it->second : 0;
}

Ptr NewPtr(Size s) {
  if (s <= 0) return nullptr;
  Ptr p = static_cast<Ptr>(std::malloc(s));
  if (p) std::memset(p, 0, s);
  return p;
}

void DisposePtr(Ptr p) { std::free(p); }

// ============================================================================
// Resource Manager (with in-memory registry for preview)
// ============================================================================

// Key: (resType << 16) | (resID & 0xFFFF)
static std::unordered_map<uint32_t, std::vector<unsigned char>> sResourceRegistry;

static uint32_t resourceKey(uint32_t type, short id) {
  return (type << 16) | (static_cast<uint32_t>(id) & 0xFFFF);
}

Handle GetResource(ResType type, INTEGER id) {
  auto it = sResourceRegistry.find(resourceKey(type, id));
  if (it == sResourceRegistry.end()) return nullptr;
  const auto& data = it->second;
  Handle h = NewHandle(data.size());
  if (h && *h) {
    std::memcpy(*h, data.data(), data.size());
  }
  return h;
}

void ReleaseResource(Handle h) { DisposeHandle(h); }

namespace QDRaster {
void registerResource(uint32_t type, short id,
                      const unsigned char* data, long size) {
  sResourceRegistry[resourceKey(type, id)] =
      std::vector<unsigned char>(data, data + size);
}
}

// ============================================================================
// Scrap Manager (stubs)
// ============================================================================

namespace QDRaster {
std::string& deskScrapText() {
  static std::string text;
  return text;
}
}  // namespace QDRaster

LONGINT ZeroScrap() {
  QDRaster::deskScrapText().clear();
  return 0;
}
LONGINT PutScrap(LONGINT length, ResType type, Ptr data) {
  if (type == 'TEXT' && data && length >= 0) QDRaster::deskScrapText().assign(data, length);
  return 0;
}
LONGINT GetScrap(Handle h, ResType type, LONGINT* offset) {
  const std::string& text = QDRaster::deskScrapText();
  if (type != 'TEXT' || text.empty()) return -102;  // noTypeErr
  if (offset) *offset = 0;
  if (h) {
    SetHandleSize(h, static_cast<Size>(text.size()));
    std::memcpy(*h, text.data(), text.size());
  }
  return static_cast<LONGINT>(text.size());
}

// ============================================================================
// Event Manager (stubs)
// ============================================================================

// Event injection queue for tests
static std::vector<EventRecord> sPendingEvents;

void injectEvent(const EventRecord& evt) {
  sPendingEvents.push_back(evt);
}

Boolean WaitNextEvent(INTEGER, EventRecord* event, LONGINT, RgnHandle) {
  if (!sPendingEvents.empty() && event) {
    *event = sPendingEvents.front();
    sPendingEvents.erase(sPendingEvents.begin());
    return true;
  }
  if (event) std::memset(event, 0, sizeof(EventRecord));
  return false;
}

// Global mouse position for preview engine click dispatch.
// Default {0,0} preserves backward compatibility with existing tests.
static Point gCurrentMousePoint = {0, 0};

void GetMouse(Point* p) {
  if (p) *p = gCurrentMousePoint;
}

// QDRaster::setMousePosition - sets gCurrentMousePoint for GetMouse()
namespace QDRaster {
void setMousePosition(short h, short v) {
  gCurrentMousePoint.h = h;
  gCurrentMousePoint.v = v;
}
} // namespace QDRaster

// The mouse button as the preview's host has it (cp_mouse_down/up). While
// it's held, a tracking loop (a button, TextEdit's drag-selection, a scroll
// bar) yields each time round, so the host can draw and let go of it.
extern "C" void ClassicPreviewYieldToAnyThread(void);
namespace QDRaster {
static std::atomic<bool> gMouseButton{false};
void setMouseButton(bool down) { gMouseButton = down; }
static std::atomic<bool> gOffscreenDrawing{false};
void noteOffscreenDrawing() { gOffscreenDrawing = true; }
bool takeOffscreenDrawing() { return gOffscreenDrawing.exchange(false); }
}  // namespace QDRaster
Boolean Button() { return QDRaster::gMouseButton.load(); }
Boolean StillDown() {
  ClassicPreviewYieldToAnyThread();
  return QDRaster::gMouseButton.load();
}
Boolean WaitMouseUp() { return StillDown(); }
// A clock the host can stop and step, so snapshot tests draw animations at
// the same moment every run. Negative: the real clock.
static std::atomic<long long> gFixedTicks{-1};
extern "C" void ClassicPreviewSetTicks(long long ticks) { gFixedTicks.store(ticks); }

// Sixtieths of a second since the preview started, as a Mac counts them.
ULONGINT TickCount() {
  long long fixed = gFixedTicks.load();
  if (fixed >= 0) return ULONGINT(fixed);
  static const auto start = std::chrono::steady_clock::now();
  auto elapsed = std::chrono::steady_clock::now() - start;
  return ULONGINT(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() * 60 / 1000);
}
void Delay(LONGINT, LONGINT*) {}

// The current date and time as a DateTimeRec, as SecondsToDate fills it:
// the full year (1904-2040), not years since 1904.
// Snapshot tests can pin it with ClassicPreviewSetDate; negative means real clock.
static std::atomic<long long> gFixedDate{-1};
extern "C" void ClassicPreviewSetDate(long long macSecondsSince1904) { gFixedDate.store(macSecondsSince1904); }
void GetTime(DateTimeRec* d) {
  if (!d) return;
  long long fixed = gFixedDate.load();
  std::time_t now;
  if (fixed >= 0) {
    // macSecondsSince1904 is seconds since 1904-01-01 in Mac OS time.
    static const auto kMacEpochOffset = 2082844800LL;  // seconds between 1970 and 1904
    now = std::time_t(fixed - kMacEpochOffset);
  } else {
    now = std::time(nullptr);
  }
  std::tm tmv{};
#if defined(__APPLE__) || defined(__MACH__)
  localtime_r(&now, &tmv);
#else
  tmv = *std::localtime(&now);
#endif
  d->year = INTEGER(tmv.tm_year + 1900);
  d->month = INTEGER(tmv.tm_mon + 1);
  d->day = INTEGER(tmv.tm_mday);
  d->hour = INTEGER(tmv.tm_hour);
  d->minute = INTEGER(tmv.tm_min);
  d->second = INTEGER(tmv.tm_sec);
  // dayOfWeek: Mac OS counts Sunday=1 .. Saturday=7 (Apple's convention).
  d->dayOfWeek = INTEGER(tmv.tm_wday + 1);
}

// ============================================================================
// Mixed Mode Manager (stubs for UPP creation)
// ============================================================================

UniversalProcPtr NewRoutineDescriptor(ProcPtr proc, ProcInfoType, ISAType) {
  // Just return the proc pointer cast - no thunking needed on modern systems
  return reinterpret_cast<UniversalProcPtr>(proc);
}

void DisposeRoutineDescriptor(UniversalProcPtr) {}

LONGINT CallUniversalProc(UniversalProcPtr, ProcInfoType, ...) { return 0; }

// ============================================================================
// Miscellaneous stubs
// ============================================================================

// Note: SetPortWindowPort is a macro in Multiverse.h → SetPort(), no stub needed
void GetPortBounds(CGrafPtr, Rect*) {}
void PmForeColor(INTEGER) {}
void PmBackColor(INTEGER) {}
void GetIndPattern(Byte*, INTEGER, INTEGER) {}

void FillRect(const Rect* r, const Pattern* pat) {
  if (!r || !pat) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->fillRectPattern(x, y, w, h,
                            reinterpret_cast<const uint8_t*>(pat),
                            s.fgColor, s.bgColor);
}

void FillRoundRect(const Rect*, INTEGER, INTEGER, const Pattern*) {}

void InvertRect(const Rect* r) {
  if (!r) return;
  auto& s = QDRaster::state();
  if (!s.buffer) { QDRaster::noteOffscreenDrawing(); return; }
  int x, y, w, h;
  rectToXYWH(r, x, y, w, h);
  s.buffer->invertRect(x, y, w, h);
}

void DisposeMenu(MenuHandle) {}
void HideControl(ControlHandle) {}
void ShowControl(ControlHandle) {}
INTEGER TestControl(ControlHandle, Point) { return 0; }
void Draw1Control(ControlHandle) {}

void RectRgn(RgnHandle rgn, const Rect* r) {
  if (!rgn || !r) return;
  auto** handle = reinterpret_cast<QDRaster::RegionData**>(rgn);
  if (!*handle) return;
  (*handle)->header.rgnBBox = *r;
}

// Ports here have no regions of their own (null), which hold everything.
Boolean RectInRgn(const Rect* r, RgnHandle rgn) {
  if (!r) return false;
  if (!rgn) return true;
  auto** handle = reinterpret_cast<QDRaster::RegionData**>(rgn);
  if (!*handle) return true;
  const Rect& b = (*handle)->header.rgnBBox;
  return r->left < b.right && b.left < r->right && r->top < b.bottom && b.top < r->bottom;
}

void SectRgn(RgnHandle srcA, RgnHandle srcB, RgnHandle dst) {
  if (!srcA || !srcB || !dst) return;
  auto** hA = reinterpret_cast<QDRaster::RegionData**>(srcA);
  auto** hB = reinterpret_cast<QDRaster::RegionData**>(srcB);
  auto** hD = reinterpret_cast<QDRaster::RegionData**>(dst);
  if (!*hA || !*hB || !*hD) return;

  const Rect& a = (*hA)->header.rgnBBox;
  const Rect& b = (*hB)->header.rgnBBox;
  Rect& d = (*hD)->header.rgnBBox;

  // Intersect bounding boxes
  d.left = std::max(a.left, b.left);
  d.top = std::max(a.top, b.top);
  d.right = std::min(a.right, b.right);
  d.bottom = std::min(a.bottom, b.bottom);

  // Empty if no intersection
  if (d.right <= d.left || d.bottom <= d.top) {
    d = {0, 0, 0, 0};
  }
}
void ExitToShell() {}
Handle GetNewMBar(INTEGER) { return nullptr; }
void SetMenuBar(Handle) {}
void ClearMenuBar() {}
OSErr PBDirCreateSync(HParmBlkPtr) { return -1; }
OSErr PBGetCatInfoSync(CInfoPBPtr) { return -1; }

// ============================================================================
// TextEditorView / ListViewImpl stubs
// When real TextEditor.cpp and ListView.cpp are compiled (preview build),
// these stubs are not needed. Only provide them for test builds that exclude
// those source files.
// ============================================================================

#ifndef CLASSIC_PREVIEW

#include "TextEditor.h"
#include "ListView.h"
#include "ColumnListView.h"

namespace ClassicUI {

ListViewImpl* ListViewImpl::sActiveEditor = nullptr;
ListViewImpl* ListViewImpl::sFocusedList = nullptr;

ListViewImpl::ListViewImpl() {}
ListViewImpl::~ListViewImpl() {}

void ListViewImpl::draw(const Rect&) {}
bool ListViewImpl::handleClick(Point) { return false; }
void ListViewImpl::createControls(WindowPtr, const Rect&) {}
void ListViewImpl::destroyControls() {}
void ListViewImpl::updateControlBounds(const Rect&) {}
void ListViewImpl::setItems(const std::vector<std::string>&) {}
void ListViewImpl::setItems(const std::vector<std::string>&, const std::vector<std::string>&) {}
void ListViewImpl::setImageURLs(const std::vector<std::string>&) {}
int ListViewImpl::selectedIndex() const { return -1; }
void ListViewImpl::setSelectedIndex(int) {}
std::string ListViewImpl::selectedItem() const { return ""; }
ListViewImpl& ListViewImpl::onSelection(SelectionCallback) { return *this; }
ListViewImpl& ListViewImpl::onItemEdit(EditCallback) { return *this; }
ListViewImpl& ListViewImpl::singleSelection(bool) { return *this; }
ListViewImpl& ListViewImpl::showScrollbar(bool) { return *this; }
void ListViewImpl::beginEditing(int) {}
void ListViewImpl::endEditing(bool) {}
bool ListViewImpl::handleKeyEvent(const EventRecord&) { return false; }
void ListViewImpl::idleTick() {}
void ListViewImpl::rebuildList() {}
void ListViewImpl::updateListSize() {}
void ListViewImpl::rebuildImages() {}
void ListViewImpl::drawImages(const Rect&) {}
void ListViewImpl::updateScrollbar() {}
bool ListViewImpl::handleScrollbarClick(Point) { return false; }
void ListViewImpl::scrollToRow(short) {}
short ListViewImpl::visibleRows() const { return 0; }
short ListViewImpl::totalRows() const { return 0; }
short ListViewImpl::currentScrollRow() const { return 0; }
Rect ListViewImpl::getCellRect(int) const { return {0, 0, 0, 0}; }
void ListViewImpl::drawEditBox() {}

#ifndef CLASSICUI_HAS_COLUMN_LIST_VIEW
bool ColumnListViewImpl::handleKeyEvent(const EventRecord&) { return false; }
void ColumnListViewImpl::idleTick() {}
#endif

TextEditorView* TextEditorView::sActiveEditor = nullptr;
ControlActionUPP TextEditorView::sScrollActionUPP = nullptr;
std::set<TextEditorView*> TextEditorView::sValidEditors;

TextEditorView::TextEditorView(const std::string&)
    : mReadOnly(false) {}

TextEditorView::~TextEditorView() {}

void TextEditorView::draw(const Rect&) {}
bool TextEditorView::handleClick(Point) { return false; }
void TextEditorView::createControls(WindowPtr, const Rect&) {}
void TextEditorView::destroyControls() {}
void TextEditorView::updateControlBounds(const Rect&) {}

void TextEditorView::setText(const std::string& text) { mText = text; }
void TextEditorView::setTextPreservingCursor(const std::string&) {}
std::string TextEditorView::text() const { return mText; }
short TextEditorView::selectionStart() const { return 0; }
short TextEditorView::selectionEnd() const { return 0; }
void TextEditorView::setSelection(short, short) {}
void TextEditorView::selectAll() {}

TextEditorView& TextEditorView::onTextChange(std::function<void(const std::string&)>) { return *this; }
TextEditorView& TextEditorView::onPaste(std::function<void(const std::string&)>) { return *this; }
TextEditorView& TextEditorView::onSelectionChange(std::function<void(short, short)>) { return *this; }
TextEditorView& TextEditorView::readOnly(bool flag) { mReadOnly = flag; return *this; }
TextEditorView& TextEditorView::font(short, short, Style) { return *this; }
TextEditorView& TextEditorView::contentInset(short, short) { return *this; }
TextEditorView& TextEditorView::autoFocus(bool) { return *this; }
TextEditorView& TextEditorView::showsFocusRing(bool) { return *this; }
TextEditorView& TextEditorView::showsScrollbarBorder(bool) { return *this; }
TextEditorView& TextEditorView::scrollMode(ScrollMode) { return *this; }

void TextEditorView::setStyleRuns(const std::vector<StyleRun>&) {}
void TextEditorView::setStrikethroughRanges(const std::vector<std::pair<short, short>>&) {}
void TextEditorView::setInlineImages(const std::vector<InlineImageData>&) {}

bool TextEditorView::handleKeyEvent(const EventRecord&) { return false; }
void TextEditorView::idleTick() {}
void TextEditorView::windowActivated(WindowPtr) {}
void TextEditorView::windowDeactivated(WindowPtr) {}
void TextEditorView::deactivateAll() {}
bool TextEditorView::hasActiveEditor() { return false; }
bool TextEditorView::activeEditorHasSelection() { return false; }
void TextEditorView::doCut() {}
void TextEditorView::doCopy() {}
void TextEditorView::doPaste() {}
void TextEditorView::doClear() {}
void TextEditorView::doSelectAll() {}
void TextEditorView::scrollToLine(short) {}
void TextEditorView::updateScrollbar() {}

void TextEditorView::activate() {}
void TextEditorView::deactivate() {}
void TextEditorView::applyStyle() {}
void TextEditorView::redraw() {}
void TextEditorView::notifyChangeIfNeeded() {}
Rect TextEditorView::scrollbarRect() const { return {0, 0, 0, 0}; }
Rect TextEditorView::scrollbarTrackRect(const Rect&) const { return {0, 0, 0, 0}; }
short TextEditorView::scrollbarThumbHeight(const Rect&) const { return 0; }
Rect TextEditorView::scrollbarThumbRect(const Rect&) const { return {0, 0, 0, 0}; }
short TextEditorView::scrollValueFromThumbTop(const Rect&, short, short) const { return 0; }
void TextEditorView::drawCustomScrollbar(const Rect&) {}
bool TextEditorView::handleCustomScrollbarClick(Point) { return false; }
void TextEditorView::createScrollbar() {}
void TextEditorView::destroyScrollbar() {}
void TextEditorView::scrollActionProc(ControlHandle, short) {}
void scrollToInsertionPoint(TextEditorView*, TEHandle, WindowPtr) {}

} // namespace ClassicUI

#endif // !CLASSIC_PREVIEW

// ============================================================================
// Resource Manager (extended stubs for Preferences.cpp)
// ============================================================================

Handle Get1Resource(ResType type, INTEGER id) {
  return GetResource(type, id);
}
void AddResource(Handle, ResType, INTEGER, ConstStringPtr) {}
void RemoveResource(Handle) {}
void ChangedResource(Handle) {}
void WriteResource(Handle) {}
void UpdateResFile(INTEGER) {}
void CloseResFile(INTEGER) {}
void UseResFile(INTEGER) {}
INTEGER CurResFile() { return 0; }
OSErr PlotIconID(const Rect*, IconAlignmentType, IconTransformType, int16_t) { return noErr; }
// The preview has no icon resources: nothing to draw.
Handle GetIcon(int16_t) { return nullptr; }
CIconHandle GetCIcon(int16_t) { return nullptr; }
void PlotIcon(const Rect*, Handle) {}
void PlotCIcon(const Rect*, CIconHandle) {}
void DisposeCIcon(CIconHandle) {}
// Preview windows are document windows.
INTEGER GetWVariant(WindowPtr) { return documentProc; }
OSErr ResError() { return 0; }

void SetHandleSize(Handle h, Size newSize) {
  if (!h || newSize < 0) return;
  Ptr newP = static_cast<Ptr>(std::realloc(*h, newSize > 0 ? newSize : 1));
  if (!newP) return;
  *h = newP;
  sHandleSizes[h] = newSize;
}


// ============================================================================
// File System (stubs for Preferences.cpp)
// ============================================================================

OSErr FindFolder(int16_t, OSType, Boolean, int16_t*, int32_t*) { return -1; }
OSErr FSMakeFSSpec(INTEGER, LONGINT, ConstStringPtr, FSSpecPtr) { return -1; }
OSErr FSpDelete(FSSpecPtr) { return -1; }
void FSpCreateResFile(FSSpecPtr, OSType, OSType, ScriptCode) {}
INTEGER FSpOpenResFile(FSSpecPtr, SignedByte) { return -1; }

// ============================================================================
// Dialog Manager (stubs)
// ============================================================================

DialogPtr GetNewDialog(INTEGER, void*, WindowPtr) { return nullptr; }
void DisposeDialog(DialogPtr) {}
void ModalDialog(ModalFilterUPP, INTEGER*) {}
void GetDialogItem(DialogPtr, INTEGER, INTEGER*, Handle*, Rect*) {}
void GetDialogItemText(Handle, StringPtr) {}
void SetDialogItemText(Handle, ConstStringPtr) {}
void SelectDialogItemText(DialogPtr, INTEGER, INTEGER, INTEGER) {}

// ============================================================================
// List Manager (stubs for ListView.cpp)
// ============================================================================

ListHandle LNew(const Rect*, const Rect*, Point, INTEGER, WindowPtr,
                Boolean, Boolean, Boolean, Boolean) { return nullptr; }
void LDispose(ListHandle) {}
void LSetCell(Ptr, INTEGER, Cell, ListHandle) {}
Boolean LClick(Point, INTEGER, ListHandle) { return false; }
INTEGER LAddRow(INTEGER, INTEGER, ListHandle) { return 0; }
void LDelRow(INTEGER, INTEGER, ListHandle) {}
void LSize(INTEGER, INTEGER, ListHandle) {}
void LScroll(INTEGER, INTEGER, ListHandle) {}
void LUpdate(RgnHandle, ListHandle) {}
void LActivate(Boolean, ListHandle) {}
void LCellSize(Point, ListHandle) {}
void LSetDrawingMode(Boolean, ListHandle) {}
Boolean LGetSelect(Boolean, Cell*, ListHandle) { return false; }
void LSetSelect(Boolean, Cell, ListHandle) {}
void LAutoScroll(ListHandle) {}
Boolean EventAvail(INTEGER, EventRecord*) { return false; }
Boolean GetNextEvent(INTEGER, EventRecord*) { return false; }

// ============================================================================
// Thread Manager stubs (AsyncGraphQLClient links against these)
// Sync-only mode never calls threading, but the linker needs the symbols.
// ============================================================================

#include <Threads.h>
#include <Gestalt.h>

// MARK: Cooperative threads
// The Thread Manager's threads, as real threads that take turns: only the
// one holding "the Mac" runs, and it lets go at YieldToAnyThread, so an
// app's code (written for cooperative threads, without locks) is as safe as
// on a Mac. The preview engine holds the Mac while it calls into the app and
// lets go between frames (ClassicPreviewEnter/Leave), as an event loop
// yields. A session's threads park at their next yield once it ends
// (ClassicPreviewStopThreads), so none runs on in code being unloaded.
// (The SDK's Thread:: API still says threads aren't available, so the async
// GraphQL client keeps to its synchronous way in the preview.)
namespace {
// Never destroyed: an app's own threads may still be taking turns with it
// as the host process exits, after static destructors have run.
std::mutex& theMac() {
  static std::mutex* mac = new std::mutex;
  return *mac;
}
thread_local bool tHoldsMac = false;
thread_local unsigned tGeneration = 0;
std::atomic<unsigned> gGeneration{1};
std::atomic<ThreadID> gNextThreadID{2};

void takeMac() {
  theMac().lock();
  tHoldsMac = true;
}

void releaseMac() {
  tHoldsMac = false;
  theMac().unlock();
}
}  // namespace

extern "C" void ClassicPreviewEnter(void) {
  if (!tHoldsMac) takeMac();
}

extern "C" void ClassicPreviewLeave(void) {
  if (tHoldsMac) releaseMac();
}

extern "C" void ClassicPreviewStopThreads(void) { gGeneration++; }

OSErr NewThread(ThreadStyle, ThreadEntryTPP entry, void* param, Size,
                ThreadOptions, void**, ThreadID* id) {
  if (!entry) return -50;
  ThreadID thread = gNextThreadID++;
  unsigned generation = gGeneration;
  std::thread([entry, param, generation] {
    tGeneration = generation;
    takeMac();
    entry(param);
    releaseMac();
  }).detach();
  if (id) *id = thread;
  return 0;
}

void DisposeThread(ThreadID, void*, Boolean) {}

void YieldToAnyThread() {
  if (!tHoldsMac) return;
  releaseMac();
  usleep(500);  // a turn for whoever's waiting
  takeMac();
  if (tGeneration && tGeneration != gGeneration) {
    // Its session ended while it waited (the engine ends it holding the
    // Mac): park for good, before running on into code being unloaded.
    releaseMac();
    static std::mutex* parking = new std::mutex;
    static std::condition_variable* never = new std::condition_variable;
    std::unique_lock<std::mutex> lock(*parking);
    never->wait(lock, [] { return false; });
  }
}
// For preview code built with Apple's headers, whose YieldToAnyThread differs.
extern "C" void ClassicPreviewYieldToAnyThread(void) { YieldToAnyThread(); }

// The Memory Manager, as a roomy Mac: an app's checks for space pass, and
// its stack and zone adjustments have nothing to adjust.
int32_t FreeMem() { return 16L * 1024 * 1024; }
Size MaxBlock() { return 16L * 1024 * 1024; }
void MaxApplZone() {}
Ptr GetApplLimit() { return nullptr; }
void SetApplLimit(Ptr) {}
Handle NewHandleClear(Size size) {
    Handle h = NewHandle(size);
    if (h && *h && size > 0) std::memset(*h, 0, size);
    return h;
}

// The Process Manager: the app, in a partition as roomy as the above.
OSErr GetProcessInformation(ProcessSerialNumber*, ProcessInfoPtr info) {
    if (!info) return -50;
    info->processSize = 16UL * 1024 * 1024;
    info->processFreeMem = 16UL * 1024 * 1024;
    return 0;
}

// The font IDs System 7 gives its fonts' names; others are the system font.
void GetFNum(ConstStringPtr name, INTEGER* id) {
    if (!id) return;
    *id = 0;
    if (!name) return;
    std::string font(reinterpret_cast<const char*>(name) + 1, name[0]);
    static const struct { const char* name; INTEGER id; } kFonts[] = {
        {"Chicago", 0}, {"New York", 2}, {"Geneva", 3}, {"Monaco", 4}, {"Venice", 5}, {"London", 6},
        {"Athens", 7}, {"San Francisco", 8}, {"Toronto", 9}, {"Cairo", 11}, {"Los Angeles", 12},
        {"Times", 20}, {"Helvetica", 21}, {"Courier", 22}, {"Symbol", 23}, {"Palatino", 16},
        {"Charcoal", 0}};
    for (const auto& known : kFonts) {
        if (font == known.name) *id = known.id;
    }
}

void SetWinColor(WindowPtr, CTabHandle) {}
void SysBeep(INTEGER) {}
OSErr GetCurrentThread(ThreadID* id) { if (id) *id = 1; return 0; }
OSErr SetThreadState(ThreadID, ThreadState, ThreadID) { return 0; }
OSErr SetThreadStateEndCritical(ThreadID, ThreadState, ThreadID) { return 0; }
void ThreadBeginCritical() {}
void ThreadEndCritical() {}

// Gestalt - Thread::initialize() checks for Thread Manager
OSErr Gestalt(OSType, LONGINT* response) {
  if (response) *response = 0;
  return -1;  // Feature not available
}

// Queue operations - used by Semaphore
void Enqueue(QElemPtr, QHdrPtr) {}
OSErr Dequeue(QElemPtr, QHdrPtr) { return 0; }
