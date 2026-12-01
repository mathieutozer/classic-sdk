/*
 * ClassicWindow - Implementation
 */

#include "ClassicWindow.h"

#include <algorithm>
#ifdef CLASSIC_PREVIEW
#include <Threads.h>
#endif
#include "GAColorRamp.h"
#include "BlockEditor.h"
#include "Button.h"
#include "RunLoop.h"
#include "TextEditor.h"
#include "TextField.h"
#include "ListView.h"
#ifdef CLASSICUI_HAS_COLUMN_LIST_VIEW
#include "ColumnListView.h"
#endif
#include "MenuBar.h"
#include "SerialDebug.h"

#include <Windows.h>
#include <Menus.h>
#include <Events.h>
#ifndef CLASSIC_PREVIEW
#include <AppleEvents.h>
#endif

#include <cstring>
#include <cstdio>

namespace ClassicUI {

namespace {
bool gQuitAppleEvent = false;
// The app asked to quit from its own code (ClassicUI::quit), as its
// File > Quit would, rather than from the Finder or Beige Link.
bool gProgrammaticQuit = false;

#ifndef CLASSIC_PREVIEW
pascal OSErr handleOpenApplication(const AppleEvent*, AppleEvent*, long) { return noErr; }

// The Finder's Shut Down, or Beige Link replacing the app with a new build.
pascal OSErr handleQuitApplication(const AppleEvent*, AppleEvent*, long) {
    gQuitAppleEvent = true;
    return noErr;
}

void installAppleEventHandlers() {
    static bool installed = false;
    if (installed) return;
    installed = true;
    AEInstallEventHandler(kCoreEventClass, kAEOpenApplication,
                          NewAEEventHandlerUPP(handleOpenApplication), 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication,
                          NewAEEventHandlerUPP(handleQuitApplication), 0, false);
}
#endif
} // namespace

bool quitRequested() { return gQuitAppleEvent; }

void quit() { gProgrammaticQuit = true; }

// The default button under a view, or with cancel the one titled Cancel.
static ButtonView* findButton(View* view, bool cancel) {
    if (!view || view->isHidden()) return nullptr;
    if (std::strcmp(view->viewTypeName(), "Button") == 0) {
        ButtonView* button = static_cast<ButtonView*>(view);
        if (cancel ? button->title() == "Cancel" : button->isDefault()) return button;
    }
    for (const auto& child : view->children()) {
        if (ButtonView* found = findButton(child.get(), cancel)) return found;
    }
    return nullptr;
}

ClassicWindow::ClassicWindow(const std::string& title, int width, int height, ViewPtr content,
                             bool hasZoomBox, short procID)
    : mContent(std::move(content))
    , mWidth(width)
    , mHeight(height)
    , mHasZoomBox(hasZoomBox)
    , mProcID(procID)
    , mUseExplicitBounds(false)
{
    DEBUG_ENTER();
    createWindow(title);
    registry()[mWindow] = this;
#ifdef CLASSIC_PREVIEW
    mPreviewTitle = title;
    previewWindows().push_back(this);
#endif
    setWindowForRoot(mContent.get(), mWindow);
    layoutContent();

    // Create controls for views that need them
    Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
    mContent->createControls(mWindow, contentBounds);
    mContent->applyControlVisibility(true);
    DEBUG_EXIT();
}

ClassicWindow::ClassicWindow(const std::string& title, const Rect& bounds, ViewPtr content,
                             bool hasZoomBox, short procID)
    : mContent(std::move(content))
    , mWidth(bounds.right - bounds.left)
    , mHeight(bounds.bottom - bounds.top)
    , mHasZoomBox(hasZoomBox)
    , mProcID(procID)
    , mUseExplicitBounds(true)
    , mExplicitBounds(bounds)
{
    DEBUG_ENTER();
    createWindow(title);
    registry()[mWindow] = this;
#ifdef CLASSIC_PREVIEW
    mPreviewTitle = title;
    previewWindows().push_back(this);
#endif
    setWindowForRoot(mContent.get(), mWindow);
    layoutContent();

    // Create controls for views that need them
    Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
    mContent->createControls(mWindow, contentBounds);
    mContent->applyControlVisibility(true);
    DEBUG_EXIT();
}

ClassicWindow::~ClassicWindow() {
#ifdef CLASSIC_PREVIEW
    auto& open = previewWindows();
    open.erase(std::remove(open.begin(), open.end(), this), open.end());
#endif
    if (mWindow) {
        registry().erase(mWindow);
    }
    if (mContent) {
        mContent->destroyControls();
    }
    if (mWindow) {
        // Views outlive the window (the app may still hold its content) and
        // invalidate through the current window when they change, e.g. when
        // an animation stops on destruction. Drawing into a disposed window
        // corrupts the heap and hangs the Mac.
        if (getCurrentWindow() == mWindow) {
            setCurrentWindow(nullptr);
        }
        if (mContent) setWindowForRoot(mContent.get(), nullptr);
        DisposeWindow(mWindow);
    }
}

void ClassicWindow::close() {
    if (mShouldClose) return;
    if (mOnClose) mOnClose();
    mShouldClose = true;
}

void ClassicWindow::setContent(ViewPtr newContent) {
    // Destroy controls from old content
    if (mContent) {
        mContent->destroyControls();
    }

    // Set new content
    if (mContent) setWindowForRoot(mContent.get(), nullptr);
    mContent = std::move(newContent);
    setWindowForRoot(mContent.get(), mWindow);
    mLayoutSignature = 0;

    // Layout and create controls for new content
    if (mContent && mWindow) {
        layoutContent();
        Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
        mContent->createControls(mWindow, contentBounds);
        mContent->applyControlVisibility(true);
    }

    // Mark for full redraw since content structure changed
    mNeedsFullRedraw = true;

    // Trigger redraw
    invalidate();
}

void ClassicWindow::rebuildContent() {
    ViewPtr content = mContent;
    setContent(content);
}

void ClassicWindow::createWindow(const std::string& title) {
    DEBUG_ENTER();

    Rect windowBounds;
    if (mUseExplicitBounds) {
        // Use provided bounds (but still clamp to screen)
        windowBounds = mExplicitBounds;
    } else {
        // Calculate window bounds centered on screen, clamped to fit
        Rect screenBounds = qd.screenBits.bounds;

        int screenWidth = screenBounds.right - screenBounds.left;
        int screenHeight = screenBounds.bottom - screenBounds.top;

        // Account for menu bar and window chrome
        const int kMenuBarHeight = 20;
        const int kTitleBarHeight = 20;  // Window title bar
        const int kWindowBorder = 4;     // Window frame/shadow
        const int kPadding = 12;         // Breathing room

        // Calculate maximum usable content dimensions
        int maxWidth = screenWidth - (kPadding * 2) - (kWindowBorder * 2);
        int maxHeight = screenHeight - kMenuBarHeight - kTitleBarHeight - (kPadding * 2) - kWindowBorder;

        // Clamp requested size to available space
        int width = mWidth;
        int height = mHeight;
        if (width > maxWidth) width = maxWidth;
        if (height > maxHeight) height = maxHeight;

        // Enforce minimum usable size
        // Documents have a minimum size; a dialog is as designed.
        const int kMinWidth = 200;
        const int kMinHeight = 150;
        if (!isDialog() && width < kMinWidth) width = kMinWidth;
        if (!isDialog() && height < kMinHeight) height = kMinHeight;

        // Update stored dimensions
        mWidth = width;
        mHeight = height;

        // Center on screen (accounting for menu bar)
        int availableTop = kMenuBarHeight + kPadding;
        int availableBottom = screenHeight - kPadding - kWindowBorder;
        int totalHeight = height + kTitleBarHeight;

        // The bounds are the content's: the title bar sits above them.
        windowBounds.left = (screenWidth - width) / 2;
        windowBounds.top = availableTop + (availableBottom - availableTop - totalHeight) / 2 + kTitleBarHeight;
        windowBounds.right = windowBounds.left + width;
        windowBounds.bottom = windowBounds.top + height;
    }

    // Convert title to Pascal string
    Str255 pstr;
    size_t len = title.length();
    if (len > 255) len = 255;
    pstr[0] = len;
    std::memcpy(&pstr[1], title.c_str(), len);

    // Create color document window with grow box (and optionally zoom box)
    // Must use NewCWindow (not NewWindow) to get a CGrafPort that supports
    // RGBForeColor/RGBBackColor for GA appearance drawing.
    // zoomDocProc = 8 (document window with zoom box)
    // documentProc = 0 (standard document window)
    short windowProc = isDialog() ? movableDBoxProc : isPlain() ? plainDBox
                     : mHasZoomBox ? zoomDocProc : documentProc;
    mWindow = NewCWindow(
        nullptr,            // storage (let system allocate)
        &windowBounds,
        pstr,
        true,               // visible
        windowProc,         // window type
        (WindowPtr)-1,      // in front
        !isDialog() && !isPlain(),  // close box: documents only
        0                   // refCon
    );

    SetPort(mWindow);
    // A dialog is Platinum grey inside. The Window Manager erases with the
    // window's content colour, white unless the window has a colour table,
    // which left a white band inside the frame.
    if (isDialog()) {
        RGBColor grey = {0xDDDD, 0xDDDD, 0xDDDD};
        GA::BackRGB(grey);
        // The window keeps the table, and disposes of it with the window.
        CTabHandle colors = reinterpret_cast<CTabHandle>(NewHandleClear(sizeof(ColorTable)));
        if (colors) {
            (**colors).ctSize = 0;  // one entry
            (**colors).ctTable[0].value = wContentColor;
            (**colors).ctTable[0].rgb = grey;
            SetWinColor(mWindow, colors);
        }
    }

    DEBUG_EXIT();
}

bool ClassicWindow::screenIsSmall() {
    const Rect& screen = qd.screenBits.bounds;
    return screen.right - screen.left < 640 || screen.bottom - screen.top < 480;
}

Rect ClassicWindow::screenBelowMenuBar() {
    // A plain box's one-pixel frame sits outside its bounds: at the top it
    // falls on the menu bar's own bottom line, and off the screen elsewhere.
    Rect screen = qd.screenBits.bounds;
#ifdef CLASSIC_PREVIEW
    screen.top += 20;  // the preview has no low memory to read it from
#else
    screen.top += GetMBarHeight();
#endif
    return screen;
}

Rect ClassicWindow::largestDocumentBounds() {
    // A document window's frame is a line round its content, with the title
    // bar above (19 pixels to the content) and a one-pixel shadow right and
    // below.
    Rect r = screenBelowMenuBar();
    r.top += 19;
    r.left += 1;
    r.right -= 2;
    r.bottom -= 2;
    return r;
}

void ClassicWindow::fitFrameToScreen() {
#ifndef CLASSIC_PREVIEW
    if (!mWindow) return;
    WindowPeek peek = reinterpret_cast<WindowPeek>(mWindow);
    if (!peek->strucRgn || !peek->contRgn) return;
    // How far the frame reaches beyond the content on each side.
    Rect frame = (**peek->strucRgn).rgnBBox;
    Rect content = (**peek->contRgn).rgnBBox;
    Rect screen = screenBelowMenuBar();
    Rect fit = {short(screen.top + (content.top - frame.top)), short(screen.left + (content.left - frame.left)),
                short(screen.bottom - (frame.bottom - content.bottom)),
                short(screen.right - (frame.right - content.right))};
    if (EqualRect(&fit, &content) || fit.right <= fit.left || fit.bottom <= fit.top) return;
    MoveWindow(mWindow, fit.left, fit.top, false);
    short width = fit.right - fit.left, height = fit.bottom - fit.top;
    SizeWindow(mWindow, width, height, true);
    handleResize(width, height);
#endif
}

Rect ClassicWindow::bounds() const {
    Rect result = {0, 0, 0, 0};
    if (mWindow) {
        // Return the window's content bounds in global coordinates.
        // This matches the `boundsRect` passed to `NewWindow`.
        Rect portRect = mWindow->portRect;
        GrafPtr oldPort;
        GetPort(&oldPort);
        SetPort(mWindow);

        Point topLeft = {portRect.top, portRect.left};
        Point botRight = {portRect.bottom, portRect.right};
        LocalToGlobal(&topLeft);
        LocalToGlobal(&botRight);

        result.top = topLeft.v;
        result.left = topLeft.h;
        result.bottom = botRight.v;
        result.right = botRight.h;

        SetPort(oldPort);
    }
    return result;
}

static unsigned long layoutSignature(const View* view) {
    Rect frame = view->absoluteFrame();
    unsigned long signature = (unsigned long)(frame.left + 1) * 31 + (unsigned long)frame.top * 131 +
                              (unsigned long)frame.right * 521 + (unsigned long)frame.bottom * 1031;
    for (const auto& child : view->children()) {
        signature = signature * 7 + layoutSignature(child.get());
    }
    return signature | 1;
}

void ClassicWindow::layoutContent() {
    if (mContent) {
        // Phase 1: Yoga calculates relative positions
        mContent->layout(mWidth, mHeight);

        // Phase 2: Convert to absolute screen coordinates
        Point origin = {0, 0};  // Window content starts at (0,0)
        mContent->resolveFrames(origin);

        // Phase 3: when anything moved (a view shown or hidden, text that
        // changed size), move the controls with it.
        unsigned long signature = layoutSignature(mContent.get());
        if (mLayoutSignature != 0 && signature != mLayoutSignature && mWindow) {
            Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
            mContent->updateControlBounds(contentBounds);
            mNeedsFullRedraw = true;
        }
        mLayoutSignature = signature;
    }
}

// Where views that moved were and are now. A view inside one that moved is
// covered by it.
static void invalidateMoved(View* view) {
    if (view->layoutChanged()) {
        Rect before = view->previousFrame();
        Rect after = view->absoluteFrame();
        if (before.right > before.left && before.bottom > before.top) InvalRect(&before);
        if (after.right > after.left && after.bottom > after.top) InvalRect(&after);
        return;
    }
    for (const auto& child : view->children()) {
        if (!child->isHidden()) invalidateMoved(child.get());
    }
}

void ClassicWindow::layoutIfNeeded() {
    if (!mContent || !mWindow || !mContent->needsLayout() || mLayoutSignature == 0) return;
    SetPort(mWindow);
    mContent->layout(mWidth, mHeight);
    Point origin = {0, 0};
    mContent->resolveFrames(origin);
    unsigned long signature = layoutSignature(mContent.get());
    if (signature == mLayoutSignature) return;
    mLayoutSignature = signature;
    Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
    mContent->updateControlBounds(contentBounds);
    // The views erase where they were when the update comes
    // (erasePreviousFrames).
    invalidateMoved(mContent.get());
}

void ClassicWindow::drawContent() {
    SetPort(mWindow);

    // Run Yoga layout before drawing. This ensures:
    // 1. Any dirty nodes get their layout recalculated
    // 2. Yoga sets hasNewLayout flag on affected nodes
    // 3. resolveFrames can detect layout changes and save previous bounds
    // This is key for proper incremental redraw - Yoga's dirty tracking tells us
    // exactly which views changed size/position.
    layoutContent();

    // Selective redraw strategy:
    // - Full redraw (mNeedsFullRedraw=true): Erase entire window. Used when
    //   content structure changes (navigation, rebuild).
    // - Partial redraw (mNeedsFullRedraw=false): Don't erase window. Individual
    //   views erase their own areas. Used for bound value updates where only
    //   specific views change (e.g., BoundText updating while TextField keeps
    //   its TextEdit content intact).
    bool fullRedraw = mNeedsFullRedraw;
    if (mNeedsFullRedraw) {
        Rect portRect = mWindow->portRect;
        EraseRect(&portRect);
        mNeedsFullRedraw = false;
    }
    if (mContent) {
        mContent->erasePreviousFrames(!fullRedraw);
    }

    // Draw content (text, rectangles, etc.)
    if (mContent) {
        Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
        mContent->draw(contentBounds);
    }

    // Draw all controls in the window (buttons, etc.)
    DrawControls(mWindow);

    // Draw the grow box only. DrawGrowIcon also outlines where scroll bars
    // would go, which cuts through content in windows that have none.
    if (isDialog() || isPlain()) return;
    RgnHandle oldClip = NewRgn();
    GetClip(oldClip);
    Rect growRect = mWindow->portRect;
    growRect.left = growRect.right - 15;
    growRect.top = growRect.bottom - 15;
    ClipRect(&growRect);
    DrawGrowIcon(mWindow);
    SetClip(oldClip);
    DisposeRgn(oldClip);
}

void ClassicWindow::invalidate() {
    if (mWindow) {
        SetPort(mWindow);
        Rect portRect = mWindow->portRect;
        InvalRect(&portRect);
    }
}

void ClassicWindow::handleMouseDown(Point globalPt) {
    // Convert to local coordinates
    SetPort(mWindow);
    Point localPt = globalPt;
    GlobalToLocal(&localPt);

    // Check if clicking in content area
    if (mContent) {
        mContent->handleClick(localPt);
    }
}

void ClassicWindow::resize(int width, int height) {
    if (width <= 0 || height <= 0 || (width == mWidth && height == mHeight)) return;
    if (mWindow) SizeWindow(mWindow, width, height, true);
    handleResize(width, height);
}

void ClassicWindow::handleResize(int newWidth, int newHeight) {
    mWidth = newWidth;
    mHeight = newHeight;

    // Re-layout content
    layoutContent();

    // Update control positions
    Rect contentBounds = {0, 0, static_cast<short>(mHeight), static_cast<short>(mWidth)};
    if (mContent) {
        mContent->updateControlBounds(contentBounds);
    }

    // Mark for full redraw since layout changed
    mNeedsFullRedraw = true;

    // Redraw
    invalidate();
}

#ifdef CLASSIC_PREVIEW
std::vector<ClassicWindow*>& ClassicWindow::previewWindows() {
    static std::vector<ClassicWindow*> open;
    return open;
}
#endif

bool ClassicWindow::processEvent() {
#ifdef CLASSIC_PREVIEW
    // In Code Beige's preview the engine draws the window and hands its views
    // the mouse and keys; the app's loop, on a thread of its own, gives it
    // the Mac here, as WaitNextEvent would give other apps the CPU.
    YieldToAnyThread();
    return !mShouldClose && !quitRequested() && !gProgrammaticQuit;
#endif
    EventRecord event;
    static int eventLogCount = 0;

    // Set current window so setNeedsRedraw() can call InvalRect correctly
    setCurrentWindow(mWindow);
#ifndef CLASSIC_PREVIEW
    installAppleEventHandlers();
#endif

    // Use run loop's sleep time, but reduce it if there are pending async ops
    RunLoop& runLoop = RunLoop::shared();
    int sleepTime = runLoop.hasPendingAsync() ? 1 : runLoop.sleepTime();

    // Before the update event this would cause: laying out during an update
    // can only redraw the whole window, as what moved may lie outside the
    // part being updated.
    for (auto& entry : registry()) entry.second->layoutIfNeeded();
    setCurrentWindow(mWindow);

    Boolean gotEvent = WaitNextEvent(everyEvent, &event, sleepTime, nullptr);

    if (gotEvent) {
        if (eventLogCount < 10) {
            char buf[128];
            std::sprintf(buf, "processEvent got event what=%d", event.what);
            DEBUG_LOG("%s", buf);
            eventLogCount++;
        }
        switch (event.what) {
#ifndef CLASSIC_PREVIEW
            case kHighLevelEvent:
                AEProcessAppleEvent(&event);
                break;
#endif
            case mouseDown: {
                WindowPtr whichWindow;
                short part = FindWindow(event.where, &whichWindow);

                // Handle menu bar clicks first (before window-specific handling)
                if (part == inMenuBar) {
                    long menuResult = MenuSelect(event.where);
                    MenuBarView* menuBar = getMenuBar();
                    if (menuBar) {
                        menuBar->handleSelection(menuResult);
                    }
                    break;
                }

                // Look up the target window in the registry
                ClassicWindow* target = lookup(whichWindow);
                // A movable modal dialog in front: the other windows wait.
                ClassicWindow* front = lookup(FrontWindow());
                if (target && front && front != target && front->isDialog()) {
                    SysBeep(1);
                    break;
                }
                if (target) {
                    switch (part) {
                        case inContent:
                            SelectWindow(whichWindow);
                            target->handleMouseDown(event.where);
                            break;

                        case inDrag: {
                            Rect dragBounds = qd.screenBits.bounds;
                            InsetRect(&dragBounds, 4, 4);
                            DragWindow(whichWindow, event.where, &dragBounds);
                            break;
                        }

                        case inGoAway:
                            if (TrackGoAway(whichWindow, event.where)) {
                                if (target == this) {
                                    // Main window close → exit event loop
                                    mShouldClose = true;
                                } else {
                                    // Secondary window close → fire onClose callback
                                    if (target->mOnClose) target->mOnClose();
                                    target->mShouldClose = true;
                                }
                            }
                            break;

                        case inGrow: {
                            Rect sizeRect = {100, 100, 2000, 2000}; // min/max size
                            long newSize = GrowWindow(whichWindow, event.where, &sizeRect);
                            if (newSize != 0) {
                                short newWidth = newSize & 0xFFFF;
                                short newHeight = (newSize >> 16) & 0xFFFF;
                                SizeWindow(whichWindow, newWidth, newHeight, true);
                                target->handleResize(newWidth, newHeight);
                            }
                            break;
                        }

                        case inZoomIn:
                        case inZoomOut:
                            if (TrackBox(whichWindow, event.where, part)) {
                                SetPort(whichWindow);
                                EraseRect(&whichWindow->portRect);
                                ZoomWindow(whichWindow, part, true);
                                Rect portRect = whichWindow->portRect;
                                short newWidth = portRect.right - portRect.left;
                                short newHeight = portRect.bottom - portRect.top;
                                target->handleResize(newWidth, newHeight);
                            }
                            break;
                    }
                }
                break;
            }

            case updateEvt: {
                WindowPtr updateWindow = (WindowPtr)event.message;
                ClassicWindow* updateTarget = lookup(updateWindow);
                if (updateTarget) {
                    BeginUpdate(updateWindow);
                    updateTarget->drawContent();
                    EndUpdate(updateWindow);
                }
                break;
            }

            case keyDown:
            case autoKey: {
                char key = event.message & charCodeMask;

                // Handle command-key shortcuts via the menu system
                if (event.modifiers & cmdKey) {
                    // Check for menu shortcuts
                    long menuResult = MenuKey(key);
                    if (menuResult != 0) {
                        MenuBarView* menuBar = getMenuBar();
                        if (menuBar) {
                            menuBar->handleSelection(menuResult);
                            break;
                        }
                        // No MenuBarView — fall through to key-based fallback
                    }

                    // Cmd-W: close the frontmost window
                    if (key == 'w' || key == 'W') {
                        WindowPtr frontWin = FrontWindow();
                        ClassicWindow* frontTarget = lookup(frontWin);
                        if (frontTarget && frontTarget != this) {
                            // Secondary window — fire its close callback
                            if (frontTarget->mOnClose) frontTarget->mOnClose();
                            frontTarget->mShouldClose = true;
                        } else {
                            // Main window — close the app
                            mShouldClose = true;
                        }
                        break;
                    }

                    // Fallback: Cmd-Q always quits (even without a menu)
                    if (key == 'q' || key == 'Q') {
                        mShouldClose = true;
                        break;
                    }
                }

                // handleKeyEvent returns true if the key was handled.
                // No invalidate() needed - TEKey draws characters directly,
                // avoiding the overhead of full window redraw on each keystroke.
                // Try ColumnListView first, then ListView, then TextField, then TextEditor
                bool handled = false;
#ifdef CLASSICUI_HAS_COLUMN_LIST_VIEW
                handled = ColumnListViewImpl::handleKeyEvent(event);
#endif
                if (!handled) handled = ListViewImpl::handleKeyEvent(event);
                if (!handled) handled = TextFieldView::handleKeyEvent(event);
                if (!handled) handled = BlockEditorView::handleKeyEvent(event);
                if (!handled) handled = TextEditorView::handleKeyEvent(event);
                // Return and Enter press the front window's default button,
                // Escape its Cancel button.
                if (!handled && (key == '\r' || key == 0x03 || key == 0x1B)) {
                    ClassicWindow* front = lookup(FrontWindow());
                    if (front && front->mContent) {
                        if (ButtonView* button = findButton(front->mContent.get(), key == 0x1B)) button->press();
                    }
                }
                break;
            }

            case activateEvt: {
                WindowPtr activateWindow = (WindowPtr)event.message;
                ClassicWindow* activateTarget = lookup(activateWindow);
                if (activateTarget) {
                    if (event.modifiers & activeFlag) {
                        TextFieldView::windowActivated(activateWindow);
                        TextEditorView::windowActivated(activateWindow);
                        BlockEditorView::windowActivated(activateWindow);
                    } else {
                        TextFieldView::windowDeactivated(activateWindow);
                        TextEditorView::windowDeactivated(activateWindow);
                        BlockEditorView::windowDeactivated(activateWindow);
                    }
                }
                break;
            }
        }
    } else {
        // Null event (idle time) - process idle tasks
        if (eventLogCount < 10) {
            DEBUG_LOG("processEvent null event");
            eventLogCount++;
        }
        runLoop.processIdleTasks();
#ifdef CLASSICUI_HAS_COLUMN_LIST_VIEW
        ColumnListViewImpl::idleTick();
#endif
        ListViewImpl::idleTick();
        TextFieldView::idleTick();
        TextEditorView::idleTick();
        BlockEditorView::idleTick();
    }

    return !mShouldClose && !quitRequested() && !gProgrammaticQuit;
}

void ClassicWindow::run() {
    while (processEvent()) {
        // Event loop continues until window should close
    }
}

} // namespace ClassicUI
