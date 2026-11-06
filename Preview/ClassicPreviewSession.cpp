/*
 * ClassicPreviewSession.cpp - Preview session implementation
 *
 * Manages rendering and event dispatch for a live Classic Mac app preview.
 * Event dispatch mirrors ClassicWindow::processEvent() but without the
 * Mac Toolbox event loop — no WaitNextEvent, FindWindow, or menu bar.
 */

#include "ClassicPreviewSession.h"
#include "CoreTextRenderer.h"
#include "TextField.h"
#include "TextEditor.h"
#include "ColumnListView.h"
#include "ListView.h"
#include "ClassicWindow.h"
#include "BlockEditor.h"
#include "Button.h"

#include <Events.h>
#include <Threads.h>
#include <cstring>
#include <cstdio>

ClassicPreviewSession::ClassicPreviewSession(int width, int height)
    : mWidth(width)
    , mHeight(height)
    , mFrameBuffer(std::make_unique<QDRaster::FrameBuffer>(width, height)) {
  mApp = createPreviewApp();
}

ClassicPreviewSession::~ClassicPreviewSession() {
  detachWindow();
  if (mWindow) {
    DisposeWindow(mWindow);
    mWindow = nullptr;
  }
  if (mApp) {
    destroyPreviewApp(mApp);
    mApp = nullptr;
  }
}

static bool anyNeedsDrawing(View* view) {
  if (!view) return false;
  if (view->needsRedraw() || view->needsLayout()) return true;
  for (const auto& child : view->children()) {
    if (anyNeedsDrawing(child.get())) return true;
  }
  return false;
}

bool ClassicPreviewSession::idle() {
  if (!mApp) return false;
  doLayout();
  // The idle time ClassicWindow gives views on a null event: carets blink.
  ClassicUI::ColumnListViewImpl::idleTick();
  ClassicUI::ListViewImpl::idleTick();
  ClassicUI::TextFieldView::idleTick();
  ClassicUI::TextEditorView::idleTick();
  ClassicUI::BlockEditorView::idleTick();
  mApp->tick();
  if (QDRaster::takeOffscreenDrawing()) mNeedsDisplay = true;
  if (anyNeedsDrawing(mApp->rootView.get())) mNeedsDisplay = true;
  return mNeedsDisplay;
}

void ClassicPreviewSession::doLayout() {
  if (!mApp || !mApp->rootView) return;
  // The preview is the window: an app's own ClassicWindow takes the
  // preview's size, as if its grow box had been dragged there, so it lays
  // its content out at the size the preview draws it.
  for (auto* window : ClassicUI::ClassicWindow::previewWindows()) {
    if (window->content() == mApp->rootView) window->resize(mWidth, mHeight);
  }
  mApp->rootView->layout(mWidth, mHeight);
  Point origin = {0, 0};
  mApp->rootView->resolveFrames(origin);
  attachWindow();
  // The window the session made has changed size: its controls follow, as
  // ClassicWindow::handleResize moves them (a text editor's TextEdit rects).
  if (mAttachedRoot && (mControlsWidth != mWidth || mControlsHeight != mHeight)) {
    Rect content = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
    mAttachedRoot->updateControlBounds(content);
    mControlsWidth = mWidth;
    mControlsHeight = mHeight;
  }
}

void ClassicPreviewSession::attachWindow() {
  View* root = mApp->rootView.get();
  if (root == mCheckedRoot) return;
  mCheckedRoot = root;
  for (auto* window : ClassicUI::ClassicWindow::previewWindows()) {
    if (window->content().get() == root) {  // in its own window
      ClassicUI::TextFieldView::windowActivated(window->nativeWindow());
      ClassicUI::TextEditorView::windowActivated(window->nativeWindow());
      ClassicUI::BlockEditorView::windowActivated(window->nativeWindow());
      return;
    }
  }
  detachWindow();
  if (!mWindow) {
    Rect bounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
    Str255 title = {0};
    mWindow = NewCWindow(nullptr, &bounds, title, true, documentProc, reinterpret_cast<WindowPtr>(-1), true, 0);
  }
  ClassicUI::setWindowForRoot(root, mWindow);
  Rect content = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
  root->createControls(mWindow, content);
  root->applyControlVisibility(true);
  mAttachedRoot = mApp->rootView;
  mControlsWidth = mWidth;
  mControlsHeight = mHeight;
  // The window opens in front, as an activate event tells its text views.
  ClassicUI::TextFieldView::windowActivated(mWindow);
  ClassicUI::TextEditorView::windowActivated(mWindow);
  ClassicUI::BlockEditorView::windowActivated(mWindow);
}

void ClassicPreviewSession::detachWindow() {
  if (!mAttachedRoot) return;
  mAttachedRoot->destroyControls();
  ClassicUI::setWindowForRoot(mAttachedRoot.get(), nullptr);
  mAttachedRoot.reset();
}

const uint8_t* ClassicPreviewSession::render() {
  if (!mApp || !mApp->rootView || !mFrameBuffer) {
    return nullptr;
  }

  // As on the Mac: the window is laid out before the app's idle time
  // (TCAApp makes the window before its first onIdle), and again after it.
  mFrameBuffer->clear();
  QDRaster::attachBuffer(mFrameBuffer.get());
  doLayout();
  mApp->tick();
  doLayout();

  Rect bounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
  mApp->rootView->draw(bounds);
  // Then the window's controls, as ClassicWindow's update does.
  if (mAttachedRoot) DrawControls(mWindow);

  // Render secondary windows overlaid on the main view
  for (auto& sw : mApp->secondaryWindows) {
    if (!sw.rootView) continue;

    const short kTitleBarHeight = 18;
    short wx = static_cast<short>(sw.x);
    short wy = static_cast<short>(sw.y);
    short wr = wx + static_cast<short>(sw.width);
    short wb = wy + static_cast<short>(sw.height) + kTitleBarHeight;

    // Window border
    Rect winFrame = {static_cast<short>(wy - 1), static_cast<short>(wx - 1),
                     static_cast<short>(wb + 1), static_cast<short>(wr + 1)};
    FrameRect(&winFrame);

    // Title bar
    Rect titleBar = {wy, wx, static_cast<short>(wy + kTitleBarHeight), wr};
    EraseRect(&titleBar);
    FrameRect(&titleBar);

    // Title text
    MoveTo(wx + 4, wy + 13);
    Str255 pTitle;
    size_t tLen = sw.title.length();
    if (tLen > 255) tLen = 255;
    pTitle[0] = tLen;
    std::memcpy(&pTitle[1], sw.title.c_str(), tLen);
    DrawString(pTitle);

    // Content area
    Rect contentArea = {static_cast<short>(wy + kTitleBarHeight), wx, wb, wr};
    EraseRect(&contentArea);

    // Layout + draw content below title bar
    sw.rootView->layout(sw.width, sw.height);
    Point contentOrigin = {static_cast<short>(wy + kTitleBarHeight), wx};
    sw.rootView->resolveFrames(contentOrigin);
    sw.rootView->draw(contentArea);
  }

  QDRaster::detachBuffer();
  mNeedsDisplay = false;

  return reinterpret_cast<const uint8_t*>(mFrameBuffer->data());
}

void ClassicPreviewSession::mouseDown(int x, int y) {
  if (!mApp || !mApp->rootView) return;
  QDRaster::setMousePosition(static_cast<short>(x), static_cast<short>(y));
  QDRaster::setMouseButton(true);
  mNeedsDisplay = true;
  if (mClicking) return;  // the last press is still being tracked
  mClicking = true;
  mClickPoint.h = static_cast<short>(x);
  mClickPoint.v = static_cast<short>(y);
  ThreadID thread = kNoThreadID;
  if (NewThread(kCooperativeThread, clickThread, this, 0, kCreateIfNeeded, nullptr, &thread) != noErr) {
    mClicking = false;
  }
}

void* ClassicPreviewSession::clickThread(void* session) {
  static_cast<ClassicPreviewSession*>(session)->dispatchClick();
  return nullptr;
}

// What ClassicWindow does with a mouse-down in a window's content: the view
// under it handles it, tracking the mouse until the button comes up.
void ClassicPreviewSession::dispatchClick() {
  Point pt = mClickPoint;
  const short kTitleBarHeight = 18;
  bool handled = false;
  // Secondary windows first (last = frontmost)
  for (int i = static_cast<int>(mApp->secondaryWindows.size()) - 1; i >= 0 && !handled; --i) {
    auto& sw = mApp->secondaryWindows[i];
    if (!sw.rootView) continue;
    short wx = static_cast<short>(sw.x);
    short wy = static_cast<short>(sw.y);
    short wr = wx + static_cast<short>(sw.width);
    short wb = wy + static_cast<short>(sw.height) + kTitleBarHeight;
    if (pt.h >= wx && pt.h < wr && pt.v >= wy && pt.v < wb) {
      // Title bar clicks are ignored (no drag in preview)
      if (pt.v >= wy + kTitleBarHeight) sw.rootView->handleClick(pt);
      handled = true;
    }
  }
  if (!handled && mApp->rootView) mApp->rootView->handleClick(pt);
  mNeedsDisplay = true;
  mClicking = false;
}

void ClassicPreviewSession::mouseDragged(int x, int y) {
  if (!mApp) return;
  // The press's tracking loop reads it with GetMouse.
  QDRaster::setMousePosition(static_cast<short>(x), static_cast<short>(y));
  mNeedsDisplay = true;
}

void ClassicPreviewSession::mouseUp(int x, int y) {
  if (!mApp) return;
  QDRaster::setMousePosition(static_cast<short>(x), static_cast<short>(y));
  QDRaster::setMouseButton(false);
  mNeedsDisplay = true;
}

// The default button under a view, or with cancel the one titled Cancel
// (as ClassicWindow finds them for Return and Escape).
static ClassicUI::ButtonView* findButton(View* view, bool cancel) {
  if (!view || view->isHidden()) return nullptr;
  if (std::strcmp(view->viewTypeName(), "Button") == 0) {
    auto* button = static_cast<ClassicUI::ButtonView*>(view);
    if (cancel ? button->title() == "Cancel" : button->isDefault()) return button;
  }
  for (const auto& child : view->children()) {
    if (auto* found = findButton(child.get(), cancel)) return found;
  }
  return nullptr;
}

void ClassicPreviewSession::keyDown(int charCode, int modifiers) {
  if (!mApp || !mApp->rootView) return;

  // Construct an EventRecord matching Classic Mac format.
  // message field: charCode in low byte.
  // Use literal 3 for keyDown event constant to avoid name collision with method.
  EventRecord event;
  std::memset(&event, 0, sizeof(event));
  event.what = 3;  // keyDown
  event.message = charCode & 0xFF;
  event.modifiers = static_cast<short>(modifiers);
  event.when = TickCount();

  // Dispatch in ClassicWindow::processEvent's order.
  using namespace ClassicUI;
  bool handled = ColumnListViewImpl::handleKeyEvent(event);
  if (!handled) handled = ListViewImpl::handleKeyEvent(event);
  if (!handled) handled = TextFieldView::handleKeyEvent(event);
  if (!handled) handled = BlockEditorView::handleKeyEvent(event);
  if (!handled) handled = TextEditorView::handleKeyEvent(event);
  // Return and Enter press the default button, Escape the Cancel one.
  char key = static_cast<char>(charCode & 0xFF);
  if (!handled && !(modifiers & cmdKey) && (key == '\r' || key == 0x03 || key == 0x1B)) {
    if (ButtonView* button = findButton(mApp->rootView.get(), key == 0x1B)) button->press();
  }
  mNeedsDisplay = true;
}

void ClassicPreviewSession::resize(int width, int height) {
  if (width <= 0 || height <= 0) return;
  mWidth = width;
  mHeight = height;
  mFrameBuffer = std::make_unique<QDRaster::FrameBuffer>(width, height);
  if (mWindow) SizeWindow(mWindow, width, height, false);
  mNeedsDisplay = true;
}
