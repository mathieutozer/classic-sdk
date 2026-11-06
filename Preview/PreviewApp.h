/*
 * PreviewApp.h - Base struct for preview-able Classic Mac applications
 *
 * Each app provides a createPreviewApp() that returns a PreviewApp subclass
 * containing the app's state, store, and root view. The preview engine
 * renders and dispatches events to the root view without knowing anything
 * about the app's internals.
 */

#pragma once

#include "View.h"

#include <string>
#include <vector>

using namespace ClassicUI;

struct PreviewApp {
  ViewPtr rootView;

  // Secondary windows rendered overlaid on the main framebuffer
  struct SecondaryWindow {
    std::string id;
    std::string title;
    int width, height;
    int x, y;  // Position offset in framebuffer
    ViewPtr rootView;
  };
  std::vector<SecondaryWindow> secondaryWindows;

  virtual ~PreviewApp() = default;
  virtual void tick() {}  // Called before each render frame
};

// An app with its own event loop (a ClassicWindow and processEvent()) runs
// in the preview as it is: its main, on a cooperative thread of its own,
// with the engine drawing its windows. In the app's main.cpp:
//   PreviewApp* createPreviewApp() { return previewRunningMain(appMain); }
PreviewApp* previewRunningMain(int (*appMain)());

// Each app implements these (in its main.cpp, or a preview_main.cpp):
extern PreviewApp* createPreviewApp();
extern void destroyPreviewApp(PreviewApp* app);
