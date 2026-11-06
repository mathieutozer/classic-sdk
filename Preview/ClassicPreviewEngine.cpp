/*
 * ClassicPreviewEngine.cpp - C API implementation
 *
 * Thin C wrappers around ClassicPreviewSession. Handles font initialization
 * on first session creation.
 */

#include "ClassicPreviewEngine.h"
#include "ClassicPreviewSession.h"
#include "CoreTextRenderer.h"
#include "MacFonts.h"

#include <string>

static bool sFontInitialized = false;

// The Toolbox stand-in's cooperative threads (ToolboxStubs.cpp): the engine
// holds the Mac while the app runs, and lets the app's threads have it
// between calls, as an app's event loop yields.
extern "C" void ClassicPreviewEnter(void);
extern "C" void ClassicPreviewLeave(void);
extern "C" void ClassicPreviewStopThreads(void);
extern "C" void ClassicPreviewSetTicks(long long ticks);

namespace {
struct HoldingTheMac {
  HoldingTheMac() { ClassicPreviewEnter(); }
  ~HoldingTheMac() { ClassicPreviewLeave(); }
};
}  // namespace

extern "C" {

CPSessionHandle cp_create(int width, int height, const char* fontPath) {
  HoldingTheMac mac;
  if (!fontPath) return nullptr;

  if (!sFontInitialized) {
    QDRaster::initFontRenderer(std::string(fontPath));
    sFontInitialized = true;
  }

  auto* session = new ClassicPreviewSession(width, height);
  return static_cast<CPSessionHandle>(session);
}

void cp_destroy(CPSessionHandle handle) {
  HoldingTheMac mac;
  if (!handle) return;
  delete static_cast<ClassicPreviewSession*>(handle);
  // Its threads park at their next yield.
  ClassicPreviewStopThreads();
}

const uint8_t* cp_render(CPSessionHandle handle) {
  HoldingTheMac mac;
  if (!handle) return nullptr;
  return static_cast<ClassicPreviewSession*>(handle)->render();
}

int cp_get_width(CPSessionHandle handle) {
  if (!handle) return 0;
  return static_cast<ClassicPreviewSession*>(handle)->width();
}

int cp_get_height(CPSessionHandle handle) {
  if (!handle) return 0;
  return static_cast<ClassicPreviewSession*>(handle)->height();
}

void cp_mouse_down(CPSessionHandle handle, int x, int y) {
  HoldingTheMac mac;
  if (!handle) return;
  static_cast<ClassicPreviewSession*>(handle)->mouseDown(x, y);
}

void cp_mouse_dragged(CPSessionHandle handle, int x, int y) {
  HoldingTheMac mac;
  if (!handle) return;
  static_cast<ClassicPreviewSession*>(handle)->mouseDragged(x, y);
}

void cp_mouse_up(CPSessionHandle handle, int x, int y) {
  HoldingTheMac mac;
  if (!handle) return;
  static_cast<ClassicPreviewSession*>(handle)->mouseUp(x, y);
}

void cp_key_down(CPSessionHandle handle, int charCode, int modifiers) {
  HoldingTheMac mac;
  if (!handle) return;
  static_cast<ClassicPreviewSession*>(handle)->keyDown(charCode, modifiers);
}

void cp_resize(CPSessionHandle handle, int width, int height) {
  HoldingTheMac mac;
  if (!handle) return;
  static_cast<ClassicPreviewSession*>(handle)->resize(width, height);
}

int cp_set_mac_fonts(const char* path) {
  HoldingTheMac mac;
  return path && QDRaster::loadMacFonts(path) ? 1 : 0;
}

void cp_set_ticks(long long ticks) {
  HoldingTheMac mac;
  ClassicPreviewSetTicks(ticks);
}

int cp_needs_display(CPSessionHandle handle) {
  if (!handle) return 0;
  // Asked many times a second: the app's idle time, as in its event loop.
  HoldingTheMac mac;
  return static_cast<ClassicPreviewSession*>(handle)->idle() ? 1 : 0;
}

} // extern "C"
