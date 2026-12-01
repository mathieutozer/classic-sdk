/*
 * ClassicWindow - Window that hosts a View hierarchy
 *
 * Provides a Classic Mac window with event handling, resizing,
 * and view management.
 */

#pragma once

#include "View.h"

#include <Windows.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ClassicUI {

// Whether a Quit Apple event arrived, from the Finder's Shut Down or from
// Beige Link. ClassicWindow::processEvent returns false once it has.
bool quitRequested();

// Ask the app to quit from its own code, as its File > Quit would:
// ClassicWindow::processEvent returns false from its next pass, so the app's
// event loop ends and the app exits to the shell.
void quit();

class ClassicWindow {
public:
    // Create window with specified size (centered on screen). procID is the
    // window definition's, as WindowInfo gives it: movableDBoxProc makes a
    // movable modal dialog (grey, no close or grow box, and the app's other
    // windows ignore clicks while it's open); anything else a document.
    ClassicWindow(const std::string& title, int width, int height, ViewPtr content,
                  bool hasZoomBox = false, short procID = documentProc);

    // Create window with explicit bounds (for restoring saved position)
    ClassicWindow(const std::string& title, const Rect& bounds, ViewPtr content,
                  bool hasZoomBox = false, short procID = documentProc);

    bool isDialog() const { return mProcID == movableDBoxProc; }
    // A window with no frame, title bar or grow box: an app that fills the
    // screen below the menu bar (procID plainDBox, bounds screenBelowMenuBar()).
    bool isPlain() const { return mProcID == plainDBox; }

    // A screen smaller than the classic 640 x 480 (like the Chonky kit's
    // 480 x 270): where an app goes full screen or maximized, rather than
    // opening an ordinary window.
    static bool screenIsSmall();
    // The whole screen less the menu bar: a full-screen window's bounds.
    static Rect screenBelowMenuBar();
#ifdef CLASSIC_PREVIEW
    // Code Beige's preview: the app's open windows, first opened first, for the
    // engine to draw while the app's own loop runs on a thread of its own
    // (previewRunningMain in PreviewApp.h).
    static std::vector<ClassicWindow*>& previewWindows();
    ViewPtr content() const { return mContent; }
    const std::string& previewTitle() const { return mPreviewTitle; }
#endif

    // The biggest document window the screen holds, its frame and title bar
    // just inside the screen below the menu bar: a window opened "zoomed".
    static Rect largestDocumentBounds();
    // Moves and sizes the window so its frame, whatever draws it (System 7,
    // or the Appearance Manager's wider Platinum one), just fits the screen
    // below the menu bar. For a window opened at largestDocumentBounds().
    void fitFrameToScreen();

    ~ClassicWindow();

    // Run the event loop (blocking)
    void run();

    // Non-blocking: process one event, returns false when window should close
    bool processEvent();

    // Force redraw
    void invalidate();

    // Replace content view (for navigation between screens)
    void setContent(ViewPtr newContent);
    // Lays out the content again and recreates its native controls, e.g.
    // after hiding or showing a view.
    void rebuildContent();

    // Get window dimensions
    int width() const { return mWidth; }
    int height() const { return mHeight; }
    // Resizes the window's content as dragging its grow box would, laying
    // the content out again. (The preview sizes its window this way.)
    void resize(int width, int height);

    // Get current window bounds (global coordinates, for saving position)
    Rect bounds() const;

    // Access the native window
    WindowPtr nativeWindow() const { return mWindow; }

    // Set a callback for when this window's close box is clicked.
    // For secondary windows, this fires instead of quitting.
    ClassicWindow& onClose(std::function<void()> handler) {
        mOnClose = std::move(handler);
        return *this;
    }

    // Whether this window has been marked for closing
    bool shouldClose() const { return mShouldClose; }

    // Close the window, as its close box would: fire its onClose handler
    // (if any) and mark it shouldClose(). For the window the app's event loop
    // is running, processEvent then returns false, the loop ends, and the
    // window is disposed of on destruction. For a secondary window, onClose
    // is where the app disposes of it (the existing contract). Idempotent: a
    // second close is a no-op.
    void close();

    // Window registry: maps native WindowPtrs to ClassicWindow instances
    // so multi-window event dispatch can find the right target.
    static std::map<WindowPtr, ClassicWindow*>& registry() {
        static std::map<WindowPtr, ClassicWindow*> sRegistry;
        return sRegistry;
    }

    static ClassicWindow* lookup(WindowPtr wp) {
        auto& reg = registry();
        auto it = reg.find(wp);
        return it != reg.end() ? it->second : nullptr;
    }

#ifdef CLASSIC_PREVIEW
    std::string mPreviewTitle;
#endif
private:
    WindowPtr mWindow = nullptr;
    ViewPtr mContent;
    int mWidth;
    int mHeight;
    bool mHasZoomBox = false;
    short mProcID = documentProc;
    bool mShouldClose = false;
    bool mUseExplicitBounds = false;
    Rect mExplicitBounds = {0, 0, 0, 0};
    std::function<void()> mOnClose;

    // Full redraw flag - set when content structure changes (not just bound values)
    // When true, drawContent() erases the entire window before drawing.
    // When false, only individual views that need redraw erase their own areas.
    bool mNeedsFullRedraw = true;  // Start true for initial draw

    // Every view's frame, folded into one number, so a layout that moves
    // anything also moves the Toolbox controls and TextEdit records
    // (updateControlBounds). Zero until the content's first layout.
    unsigned long mLayoutSignature = 0;

    void createWindow(const std::string& title);
    void layoutContent();
    // Lays out a window whose views asked for it, between events, and
    // invalidates just what moved, so the update that follows redraws those
    // views rather than the whole window.
    void layoutIfNeeded();
    void drawContent();
    void handleMouseDown(Point globalPt);
    void handleResize(int newWidth, int newHeight);
};

} // namespace ClassicUI
