/*
 * PlatinumScrollBar - a vertical scroll bar drawn and tracked by ClassicUI
 *
 * Looks as the Appearance Manager draws one: arrow boxes with a white top
 * and left, a recessed channel, and the lavender thumb with its four grips.
 * The Control Manager's own scroll bar can't be relied on: with the
 * Appearance Extension on System 7 it ignores SetControlValue, so its thumb
 * stays at the top and dragging it gives 0.
 *
 * The owner gives it a rect in window coordinates (16 wide, its outline on
 * the window's frame or a neighbour's, as on a Mac), the largest value and
 * the value, draws it after its content, and passes clicks to track():
 *
 *   mBar.setBounds(r); mBar.setRange(contentHeight - visibleHeight);
 *   mBar.draw();
 *   mBar.track(pt, 16, page, [this](short value) { scrollTo(value); });
 */

#pragma once

#include <Quickdraw.h>

#include <functional>

namespace ClassicUI {

class PlatinumScrollBar {
public:
    enum Part { None, UpArrow, DownArrow, PageUp, PageDown, Thumb };

    static const short kWidth = 16;

    void setBounds(const Rect& bounds) { mBounds = bounds; }
    const Rect& bounds() const { return mBounds; }
    // The largest value; 0 when everything fits, which draws no thumb.
    void setRange(short maximum);
    short maximum() const { return mMaximum; }
    void setValue(short value);
    short value() const { return mValue; }

    // Draws it in the current port.
    void draw() const;
    Part partAt(Point pt) const;

    // Follows a press until the button comes up. The arrows and page areas
    // move by a line or a page at once, then again every few ticks after a
    // pause, as long as the pointer stays on them; the thumb follows the
    // pointer. Each change calls onScroll with the new value, after which
    // the owner scrolls and redraws (the bar draws itself).
    void track(Point pt, short line, short page, const std::function<void(short)>& onScroll);

private:
    Rect mBounds = {0, 0, 0, 0};
    short mMaximum = 0;
    short mValue = 0;
    Part mPressed = None;

    short channelTop() const { return mBounds.top + 16; }
    short channelBottom() const { return mBounds.bottom - 16; }  // the down arrow's top line
    short thumbTravel() const;
    // The black line above the thumb.
    short thumbLine() const;
    void drawArrow(short top, bool up, bool pressed) const;
    void drawChannel() const;
    void drawThumb(short line) const;
};

}  // namespace ClassicUI
