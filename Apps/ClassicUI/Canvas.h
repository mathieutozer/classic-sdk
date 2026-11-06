/*
 * Canvas - A view the app draws itself
 *
 * For what no control covers, like a calendar's grid: the app's draw
 * function gets the canvas's frame, in window coordinates, with drawing
 * clipped to it; its click function gets where the click landed.
 */

#pragma once

#include "View.h"

#include <functional>

namespace ClassicUI {

class CanvasView : public View {
public:
    using DrawFunction = std::function<void(const Rect& frame)>;
    // Returns whether it took the click.
    using ClickFunction = std::function<bool(const Rect& frame, Point where)>;

    CanvasView();

    void draw(const Rect& parentBounds) override;
    bool handleClick(Point localPt) override;

    CanvasView& onDraw(DrawFunction draw);
    CanvasView& onClick(ClickFunction click);

    const char* viewTypeName() const override { return "Canvas"; }

private:
    DrawFunction mDraw;
    ClickFunction mClick;
};

inline std::shared_ptr<CanvasView> Canvas() {
    return std::make_shared<CanvasView>();
}

} // namespace ClassicUI
