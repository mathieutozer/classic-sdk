/*
 * Button - a Platinum push button
 *
 * Drawn from the pixels of Classic.pen's Push Button and Default Button,
 * which come from the Appearance Manager's own, as Basilisk II showed them.
 */

#include "Button.h"
#include "GAColorRamp.h"

#include <Quickdraw.h>

#include <cstring>

namespace ClassicUI {

namespace {

// Classic.pen's Platinum push buttons, pixel for pixel, as Basilisk II drew
// them under the Appearance Manager: a column of colours per row for each
// end and one for the middle, which stretches. '#' black, 'W' white, a hex
// digit the grey with that digit repeated (A: #AAAAAA), '.' left alone.
const char* const kPushLeft[] = {
    "..2#",
    ".#B.",
    "2BWW",
    "#DWW",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "#DW.",
    "2BDA",
    ".#B7",
    "..2#"};
const char* const kPushRight[] = {
    "#2..",
    ".B#.",
    "WDB2",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    ".A7#",
    "AA7#",
    "A772",
    "77#.",
    "#2.."};
const char kPushMiddle[] = "#.W..............A7#";
const char* const kPressedLeft[] = {
    "..2#",
    ".#44",
    "2445",
    "#455",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "#456",
    "2467",
    ".#78",
    "..2#"};
const char* const kPressedRight[] = {
    "#2..",
    "44#.",
    "5672",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "678#",
    "778#",
    "7882",
    "88#.",
    "#2.."};
const char kPressedMiddle[] = "#456666666666666678#";
// The default button: the push button inside a ring, 3 pixels out.
const char* const kDefaultLeft[] = {
    "...2###",
    "..#....",
    ".#..AAA",
    "2..A72#",
    "#.A7#B.",
    "#.A2BWW",
    "#.A#DWW",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A#DW.",
    "#.A2BDA",
    "#.A7#B7",
    "2CAA72#",
    ".#BAAAA",
    "..#8777",
    "...2###"};
const char* const kDefaultRight[] = {
    "###2...",
    "...C#..",
    "AAAAB#.",
    "#27AA82",
    ".B#7A7#",
    "WDB2A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    ".A7#A7#",
    "AA7#A7#",
    "A772A7#",
    "77#7A7#",
    "#27A872",
    "AAA87#.",
    "7777#..",
    "###2..."};
const char kDefaultMiddle[] = "#.A#.W..............A7#A7#";

void grey(char code) {
    if (code == '#') { ForeColor(blackColor); return; }
    if (code == 'W') { ForeColor(whiteColor); return; }
    unsigned short digit = code <= '9' ? code - '0' : code - 'A' + 10;
    RGBColor color = {static_cast<unsigned short>(digit * 0x1111), static_cast<unsigned short>(digit * 0x1111),
                      static_cast<unsigned short>(digit * 0x1111)};
    GA::ForeRGB(color);
}

void dot(short x, short y) {
    Rect r = {y, x, short(y + 1), short(x + 1)};
    PaintRect(&r);
}

// Both ends from their tables, and the middle column across the width between.
void drawPlatinum(const char* const* left, const char* const* right, const char* middle, short end, const Rect& frame) {
    for (short y = 0; middle[y]; y++) {
        for (short x = 0; x < end; x++) {
            if (left[y][x] != '.') { grey(left[y][x]); dot(frame.left + x, frame.top + y); }
            if (right[y][x] != '.') { grey(right[y][x]); dot(frame.right - end + x, frame.top + y); }
        }
        if (middle[y] != '.') {
            grey(middle[y]);
            Rect row = {short(frame.top + y), short(frame.left + end), short(frame.top + y + 1), short(frame.right - end)};
            PaintRect(&row);
        }
    }
}

}  // namespace


ButtonView::ButtonView(const std::string& title, ActionCallback action)
    : mTitle(title)
    , mAction(std::move(action))
{
    // The title in the system font with 15 pixels each side, at least 58
    // wide: the Platinum buttons in Classic.pen.
    short savedFont = qd.thePort->txFont, savedSize = qd.thePort->txSize, savedFace = qd.thePort->txFace;
    TextFont(0);
    TextSize(12);
    TextFace(0);
    int width = TextWidth(title.c_str(), 0, short(title.size())) + 30;
    TextFont(savedFont);
    TextSize(savedSize);
    TextFace(savedFace);
    if (width < 58) width = 58;

    YGNodeStyleSetWidth(mYogaNode, width);
    YGNodeStyleSetHeight(mYogaNode, kButtonHeight);
}

ButtonView::~ButtonView() {
}

void ButtonView::setDefault(bool isDefault) {
    if (isDefault == mIsDefault) return;
    mIsDefault = isDefault;
    // Grow the frame around the button rather than shrinking the button
    // inside its ring, so a default button matches the others beside it.
    float delta = (isDefault ? 2 : -2) * kDefaultRingInset;
    YGValue width = YGNodeStyleGetWidth(mYogaNode);
    if (width.unit == YGUnitPoint) YGNodeStyleSetWidth(mYogaNode, width.value + delta);
    YGValue height = YGNodeStyleGetHeight(mYogaNode);
    if (height.unit == YGUnitPoint) YGNodeStyleSetHeight(mYogaNode, height.value + delta);
    setNeedsLayout();
}

void ButtonView::draw(const Rect& parentBounds) {
    Rect bounds = absoluteFrame();

    PenNormal();

    if (layoutChanged()) {
        Rect prevFrame = previousFrame();
        if (prevFrame.right > prevFrame.left && prevFrame.bottom > prevFrame.top) {
            EraseRect(&prevFrame);
        }
        clearLayoutChanged();
    }
    EraseRect(&bounds);

    // The art is 20 pixels tall, 26 with the default ring, centred in the frame.
    short height = mIsDefault ? 26 : 20;
    short top = bounds.top + (bounds.bottom - bounds.top - height) / 2;
    Rect frame = {top, bounds.left, short(top + height), bounds.right};
    Rect button = frame;
    if (mIsDefault) InsetRect(&button, kDefaultRingInset, kDefaultRingInset);

    // The face, then the edges over it; the corners outside stay as they were.
    grey('D');
    Rect face = button;
    InsetRect(&face, 1, 1);
    PaintRect(&face);
    if (mIsDefault) drawPlatinum(kDefaultLeft, kDefaultRight, kDefaultMiddle, 7, frame);
    else drawPlatinum(kPushLeft, kPushRight, kPushMiddle, 4, frame);
    if (mHilited) drawPlatinum(kPressedLeft, kPressedRight, kPressedMiddle, 4, button);

    drawButtonTitle(button);

    ForeColor(blackColor);
    clearNeedsRedraw();
}

void ButtonView::drawButtonTitle(const Rect& frame) {
    if (mTitle.empty()) return;
    // Charcoal or Chicago 12, white while pressed, on the art's baseline;
    // centred as QuickDraw centres, rounding down.
    TextFont(0);
    TextSize(12);
    TextFace(0);
    if (mHilited) ForeColor(whiteColor);
    else ForeColor(blackColor);
    short textWidth = TextWidth(mTitle.c_str(), 0, mTitle.length());
    MoveTo(frame.left + (frame.right - frame.left - textWidth) / 2, frame.top + 14);
    DrawText(mTitle.c_str(), 0, mTitle.length());
}

// ---------------------------------------------------------------------------
// handleClick - Manual click tracking with hilite feedback
//
// Follows the same pattern as Checkbox but with visual press feedback:
// tracks the mouse, drawing hilited/normal states as the mouse moves
// in and out of the button bounds.
// ---------------------------------------------------------------------------

bool ButtonView::handleClick(Point localPt) {
    Rect bounds = absoluteFrame();
    if (!PtInRect(localPt, &bounds)) return false;

    // Show pressed state
    mHilited = true;
    setNeedsRedraw();
    draw(bounds);

    // Track the mouse while button is held
    bool wasInside = true;
    while (StillDown()) {
        Point mousePt;
        GetMouse(&mousePt);

        bool isInside = PtInRect(mousePt, &bounds);
        if (isInside != wasInside) {
            mHilited = isInside;
            setNeedsRedraw();
            draw(bounds);
            wasInside = isInside;
        }
    }

    // Mouse was released - check if still inside
    Point mousePt;
    GetMouse(&mousePt);
    bool released = PtInRect(mousePt, &bounds);

    // Restore normal state
    mHilited = false;
    setNeedsRedraw();
    draw(bounds);

    // Fire action if released inside the button
    if (released && mAction) {
        mAction();
    }

    return true;
}

void ButtonView::press() {
    Rect bounds = absoluteFrame();
    mHilited = true;
    draw(bounds);
    unsigned long until = TickCount() + 8;
    while (TickCount() < until) {
    }
    mHilited = false;
    draw(bounds);
    if (mAction) mAction();
}

} // namespace ClassicUI
