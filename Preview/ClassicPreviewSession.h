/*
 * ClassicPreviewSession.h - C++ session managing a live Classic Mac preview
 *
 * Owns the PreviewApp (app's state/store/view tree) and FrameBuffer.
 * Renders frames and dispatches mouse/keyboard events.
 */

#pragma once

#include "FrameBuffer.h"
#include "PreviewApp.h"

#include <atomic>
#include <memory>

class ClassicPreviewSession {
public:
  ClassicPreviewSession(int width, int height);
  ~ClassicPreviewSession();

  // Render current state. Returns pointer to RGBA pixel data.
  const uint8_t* render();

  int width() const { return mWidth; }
  int height() const { return mHeight; }

  // Mouse events (framebuffer coordinates, top-left origin)
  void mouseDown(int x, int y);
  void mouseDragged(int x, int y);
  void mouseUp(int x, int y);

  // Keyboard event
  void keyDown(int charCode, int modifiers);

  // Resize framebuffer and trigger re-layout
  void resize(int width, int height);

  bool needsDisplay() const { return mNeedsDisplay; }
  // The app's idle time, between frames: what came in meanwhile (from its
  // own threads, say) is taken in, and the display needs redrawing if any
  // view changed.
  bool idle();

private:
  void doLayout();
  // A root view with no window of its own (an app that hands the preview its
  // view tree rather than making a ClassicWindow) gets one, with its controls
  // made, as ClassicWindow does on the Mac: views like the popup menu and the
  // text field only draw in a window.
  void attachWindow();
  void detachWindow();
  // A press, run on a cooperative thread of its own as an app's event loop
  // runs it on a Mac, so a view's tracking loop (StillDown) waits for the
  // release while the host goes on drawing.
  static void* clickThread(void* session);
  void dispatchClick();

  int mWidth;
  int mHeight;
  std::unique_ptr<QDRaster::FrameBuffer> mFrameBuffer;
  PreviewApp* mApp = nullptr;
  bool mNeedsDisplay = true;
  WindowPtr mWindow = nullptr;      // the window the session made, if any
  ViewPtr mAttachedRoot;            // the root view in it
  const View* mCheckedRoot = nullptr;  // the root view last looked at
  int mControlsWidth = 0;            // the size the attached root's controls were laid out at
  int mControlsHeight = 0;
  std::atomic<bool> mClicking{false};  // a press is being tracked
  Point mClickPoint = {0, 0};
};
