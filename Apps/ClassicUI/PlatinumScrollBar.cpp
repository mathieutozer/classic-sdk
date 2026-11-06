#include "PlatinumScrollBar.h"
#include "GAColorRamp.h"

#include <Events.h>
#include <OSUtils.h>

namespace ClassicUI {

namespace {

// Ticks before a held arrow or page area starts repeating, and between repeats.
const unsigned long kRepeatDelay = 18;
const unsigned long kRepeatInterval = 3;

void grey(unsigned short value) {
    RGBColor color = {value, value, value};
    GA::ForeRGB(color);
}

void rgb(unsigned short red, unsigned short green, unsigned short blue) {
    RGBColor color = {red, green, blue};
    GA::ForeRGB(color);
}

// Right and bottom exclusive, as for a Rect.
void fill(short left, short top, short right, short bottom) {
    if (right <= left || bottom <= top) return;
    Rect r = {top, left, bottom, right};
    PaintRect(&r);
}

void pixel(short x, short y) { fill(x, y, x + 1, y + 1); }

// Lavenders of the default highlight colour.
void lavenderLight() { rgb(0xCCCC, 0xCCCC, 0xFFFF); }
void lavender() { rgb(0x9999, 0x9999, 0xFFFF); }
void lavenderDark() { rgb(0x6666, 0x6666, 0xCCCC); }
void lavenderGrip() { rgb(0x3333, 0x3333, 0x9999); }

}  // namespace

void PlatinumScrollBar::setRange(short maximum) {
    mMaximum = maximum > 0 ? maximum : 0;
    if (mValue > mMaximum) mValue = mMaximum;
}

void PlatinumScrollBar::setValue(short value) {
    mValue = value < 0 ? 0 : value > mMaximum ? mMaximum : value;
}

short PlatinumScrollBar::thumbTravel() const {
    short travel = channelBottom() - channelTop() - 16;
    return travel > 0 ? travel : 0;
}

short PlatinumScrollBar::thumbLine() const {
    short travel = thumbTravel();
    long offset = mMaximum > 0 ? (long(mValue) * travel + mMaximum / 2) / mMaximum : 0;
    return short(channelTop() - 1 + offset);
}

PlatinumScrollBar::Part PlatinumScrollBar::partAt(Point pt) const {
    if (!PtInRect(pt, &mBounds)) return None;
    if (pt.v < mBounds.top + 16) return UpArrow;
    if (pt.v >= mBounds.bottom - 16) return DownArrow;
    if (mMaximum <= 0) return None;
    short line = thumbLine();
    if (pt.v < line) return PageUp;
    if (pt.v <= line + 16) return Thumb;
    return PageDown;
}

// An arrow box from its top line: 14 rows inside, white along the top and
// left, light grey along the bottom and right, and the triangle.
void PlatinumScrollBar::drawArrow(short top, bool up, bool pressed) const {
    short l = mBounds.left;
    grey(0);
    fill(l, top, l + 16, top + 1);
    fill(l, top + 15, l + 16, top + 16);
    if (pressed) {
        grey(0x8888);
        fill(l + 1, top + 1, l + 15, top + 15);
        grey(0x5555);
        fill(l + 1, top + 1, l + 14, top + 2);
        fill(l + 1, top + 2, l + 2, top + 14);
        grey(0xAAAA);
        fill(l + 14, top + 2, l + 15, top + 15);
        fill(l + 2, top + 14, l + 14, top + 15);
    } else {
        grey(0xDDDD);
        fill(l + 2, top + 2, l + 14, top + 14);
        pixel(l + 14, top + 1);
        pixel(l + 1, top + 14);
        grey(0xFFFF);
        fill(l + 1, top + 1, l + 14, top + 2);
        fill(l + 1, top + 2, l + 2, top + 14);
        grey(0xBBBB);
        fill(l + 14, top + 2, l + 15, top + 15);
        fill(l + 2, top + 14, l + 14, top + 15);
    }
    // 2, 4, 6 and 8 pixels wide, pointing up or down; grey with nothing to scroll.
    grey(mMaximum > 0 ? 0 : 0x9999);
    for (short i = 0; i < 4; i++) {
        short row = up ? top + 6 + i : top + 9 - i;
        fill(l + 7 - i, row, l + 9 + i, row + 1);
    }
}

// The recessed channel: shaded along its left, lit along its right, and a
// shadow under the up arrow (the thumb casts one too).
void PlatinumScrollBar::drawChannel() const {
    short l = mBounds.left;
    short top = channelTop(), bottom = channelBottom();
    if (GA::IsMonochrome()) {
        // As System 7 draws it in black and white: a 50% grey track, or a
        // white one with nothing to scroll.
        Rect track = {top, short(l + 1), bottom, short(l + 15)};
        grey(0);
        if (mMaximum > 0) FillRect(&track, &qd.gray);
        else EraseRect(&track);
        return;
    }
    grey(0x7777);
    fill(l + 1, top, l + 2, bottom);
    grey(0x8888);
    fill(l + 2, top, l + 3, bottom);
    grey(0xAAAA);
    fill(l + 3, top, l + 13, bottom);
    grey(0xBBBB);
    fill(l + 13, top, l + 14, bottom);
    grey(0xCCCC);
    fill(l + 14, top, l + 15, bottom);
    grey(0x7777);
    fill(l + 1, top, l + 14, top + 1);
    grey(0x8888);
    fill(l + 2, top + 1, l + 13, top + 2);
    grey(0xBBBB);
    pixel(l + 13, top + 1);
}

// The thumb from the black line above it: 15 rows of lavender with four
// grips, and a black line under it.
void PlatinumScrollBar::drawThumb(short line) const {
    short l = mBounds.left;
    short top = line + 1;
    grey(0);
    fill(l + 1, line, l + 15, line + 1);
    fill(l + 1, line + 16, l + 15, line + 17);
    lavender();
    fill(l + 2, top + 1, l + 14, top + 14);
    lavenderLight();
    fill(l + 2, top, l + 14, top + 1);
    fill(l + 1, top + 1, l + 2, top + 14);
    grey(0xEEEE);
    pixel(l + 1, top);
    lavenderDark();
    fill(l + 14, top + 1, l + 15, top + 15);
    fill(l + 2, top + 14, l + 14, top + 15);
    rgb(0x9999, 0x9999, 0xFFFF);
    pixel(l + 14, top);
    pixel(l + 1, top + 14);
    for (short grip = 0; grip < 4; grip++) {
        short y = top + 3 + grip * 2;
        grey(0xEEEE);
        pixel(l + 4, y);
        lavenderLight();
        fill(l + 5, y, l + 11, y + 1);
        lavenderGrip();
        fill(l + 5, y + 1, l + 12, y + 2);
    }
    // Its shadow on the channel below.
    short shadow = line + 17;
    if (shadow < channelBottom()) {
        grey(0x7777);
        fill(l + 1, shadow, l + 14, shadow + 1);
    }
    if (shadow + 1 < channelBottom()) {
        grey(0x8888);
        fill(l + 2, shadow + 1, l + 13, shadow + 2);
        grey(0xBBBB);
        pixel(l + 13, shadow + 1);
    }
}

void PlatinumScrollBar::draw() const {
    if (mBounds.bottom - mBounds.top < 48 || mBounds.right - mBounds.left < kWidth) return;
    PenState pen;
    GetPenState(&pen);
    RGBColor fore, back;
    GetForeColor(&fore);
    GetBackColor(&back);
    PenNormal();
    GA::BackRGB(GA::GetColor(GA::kWhite));
    grey(0);
    FrameRect(&mBounds);
    drawArrow(mBounds.top, true, mPressed == UpArrow);
    drawArrow(mBounds.bottom - 16, false, mPressed == DownArrow);
    drawChannel();
    if (mMaximum > 0) drawThumb(thumbLine());
    RGBForeColor(&fore);
    RGBBackColor(&back);
    SetPenState(&pen);
}

void PlatinumScrollBar::track(Point pt, short line, short page, const std::function<void(short)>& onScroll) {
    Part part = partAt(pt);
    if (part == None) return;
    auto scrollTo = [&](short value) {
        short before = mValue;
        setValue(value);
        if (mValue != before && onScroll) onScroll(mValue);
    };
    if (part == Thumb) {
        short grab = pt.v - thumbLine();
        while (StillDown()) {
            Point now;
            GetMouse(&now);
            short travel = thumbTravel();
            long offset = now.v - grab - (channelTop() - 1);
            if (offset < 0) offset = 0;
            if (offset > travel) offset = travel;
            scrollTo(travel > 0 ? short((offset * mMaximum + travel / 2) / travel) : 0);
        }
        return;
    }
    bool arrow = part == UpArrow || part == DownArrow;
    short step = part == UpArrow ? -line : part == DownArrow ? line : part == PageUp ? -page : page;
    unsigned long next = 0;
    bool first = true;
    do {
        Point now;
        GetMouse(&now);
        // A page area shrinks as the thumb comes towards the pointer.
        bool inside = partAt(now) == part;
        if (arrow && (inside ? part : None) != mPressed) {
            mPressed = inside ? part : None;
            draw();
        }
        if (inside && TickCount() >= next) {
            scrollTo(mValue + step);
            next = TickCount() + (first ? kRepeatDelay : kRepeatInterval);
            first = false;
        }
    } while (StillDown());
    if (mPressed != None) {
        mPressed = None;
        draw();
    }
}

}  // namespace ClassicUI
