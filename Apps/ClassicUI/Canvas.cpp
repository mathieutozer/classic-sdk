/*
 * Canvas - Implementation
 */

#include "Canvas.h"

#include <Quickdraw.h>

namespace ClassicUI {

CanvasView::CanvasView() {
    YGNodeStyleSetFlexGrow(mYogaNode, 1.0f);
}

void CanvasView::draw(const Rect& parentBounds) {
    Rect frame = absoluteFrame();
    if (mDraw && frame.right > frame.left && frame.bottom > frame.top) {
        // Clip to the canvas, within whatever clip there already is (a
        // scroll view's, say).
        RgnHandle saved = NewRgn();
        RgnHandle clip = NewRgn();
        GetClip(saved);
        RectRgn(clip, &frame);
        SectRgn(clip, saved, clip);
        SetClip(clip);
        mDraw(frame);
        SetClip(saved);
        DisposeRgn(clip);
        DisposeRgn(saved);
    }
    clearNeedsRedraw();
}

bool CanvasView::handleClick(Point localPt) {
    Rect frame = absoluteFrame();
    if (!mClick || !PtInRect(localPt, &frame)) return false;
    return mClick(frame, localPt);
}

CanvasView& CanvasView::onDraw(DrawFunction draw) {
    mDraw = std::move(draw);
    setNeedsRedraw();
    return *this;
}

CanvasView& CanvasView::onClick(ClickFunction click) {
    mClick = std::move(click);
    return *this;
}

} // namespace ClassicUI
