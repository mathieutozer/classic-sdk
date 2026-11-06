/*
 * RadioButton - Custom-drawn Platinum radio button
 *
 * Drawn by the SDK, like Checkbox, rather than by the Control Manager: it
 * looks the same next to the checkbox on any Mac, and the native preview
 * draws it with the same code as the Mac.
 */

#include "RadioButton.h"
#include "GAColorRamp.h"

#include <Quickdraw.h>

namespace ClassicUI {

namespace {

// The 12x12 Platinum radio button, as Mac OS draws it, by GA ramp index:
// '.' leaves the background, W is white, 1-9 and A-C are kGray1-kGray12,
// and # is black.
const char* const kRadioOn[12] = {
    "....C##C....",
    "..C#BAAAB#..",
    ".CBA888776#.",
    ".#A8####66B.",
    "CB8######64B",
    "#A8######44#",
    "#A8######42#",
    "CA7######2WB",
    ".C76####2WB.",
    ".C666442WW#.",
    "..CB442WB#..",
    "....B##B....",
};

const char* const kRadioOff[12] = {
    "....B##B....",
    "..#A2224B#..",
    ".#421WWW27#.",
    ".A21WW1124B.",
    "B21WW112247B",
    "#2WW1122447#",
    "#2W11224457#",
    "B4W12244557B",
    ".A22244557B.",
    ".#74445577#.",
    "..#A7777B#..",
    "....B##B....",
};

short rampIndex(char c) {
    if (c == 'W') return GA::kWhite;
    if (c == '#') return GA::kBlack;
    if (c >= '1' && c <= '9') return static_cast<short>(c - '0');
    return static_cast<short>(c - 'A' + 10);
}

void drawCircle(short left, short top, bool on) {
    if (GA::IsMonochrome()) {
        // The black and white radio button of System 7.
        Rect circle = {top, left, static_cast<short>(top + 12), static_cast<short>(left + 12)};
        EraseOval(&circle);
        ForeColor(blackColor);
        FrameOval(&circle);
        if (on) {
            InsetRect(&circle, 3, 3);
            PaintOval(&circle);
        }
        return;
    }
    const char* const* rows = on ? kRadioOn : kRadioOff;
    for (short y = 0; y < 12; ++y) {
        short x = 0;
        while (x < 12) {
            char c = rows[y][x];
            short run = 1;
            while (x + run < 12 && rows[y][x + run] == c) ++run;
            if (c != '.') {
                GA::SetForeColor(rampIndex(c));
                MoveTo(left + x, top + y);
                LineTo(left + x + run - 1, top + y);
            }
            x += run;
        }
    }
    ForeColor(blackColor);
}

}  // namespace

RadioButtonView::RadioButtonView(const std::string& label, bool initialValue,
                                 RadioCallback onChange)
    : mLabel(label)
    , mSelected(initialValue)
    , mOnChange(std::move(onChange))
{
    // Radio button has a 12px circle + gap + text
    int width = label.length() * 7 + 20;
    if (width < 60) width = 60;

    YGNodeStyleSetWidth(mYogaNode, width);
    YGNodeStyleSetHeight(mYogaNode, kRadioHeight);
}

void RadioButtonView::draw(const Rect& parentBounds) {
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

    // Where the Control Manager put them: the circle 2 pixels in and
    // centred, the title after it with the checkbox's baseline.
    short circleTop = bounds.top + (bounds.bottom - bounds.top - kCircleSize) / 2;
    short circleLeft = bounds.left + 2;
    drawCircle(circleLeft, circleTop, mSelected);

    if (!mLabel.empty()) {
        ForeColor(blackColor);
        TextFont(0);
        TextSize(0);
        TextFace(0);
        MoveTo(circleLeft + kCircleSize + kCircleTextGap, circleTop + kCircleSize - 2);
        DrawText(mLabel.c_str(), 0, mLabel.length());
    }

    ForeColor(blackColor);
    clearNeedsRedraw();
}

bool RadioButtonView::handleClick(Point localPt) {
    Rect bounds = absoluteFrame();
    if (!PtInRect(localPt, &bounds)) return false;

    // Clicking a radio button selects it; only choosing another one in the
    // same group turns it off.
    if (!mSelected) {
        setSelected(true);
        deselectSiblings();

        if (mOnChange) {
            mOnChange(mSelected);
        }
    }
    return true;
}

// Radio buttons that share a parent form a group.
void RadioButtonView::deselectSiblings() {
    if (!mParent) return;
    for (auto& child : mParent->children()) {
        if (child.get() == this) continue;
        auto* radio = viewAs<RadioButtonView>(child.get(), "RadioButton");
        if (radio && radio->isSelected()) {
            radio->setSelected(false);
            if (radio->mOnChange) radio->mOnChange(false);
        }
    }
}

void RadioButtonView::setSelected(bool selected) {
    if (mSelected != selected) {
        mSelected = selected;
        setNeedsRedraw();
    }
}

} // namespace ClassicUI
