#include "Icon.h"

#include <Icons.h>
#include <Quickdraw.h>
#include <ToolUtils.h>

namespace ClassicUI {

void IconView::setIconID(short iconID) {
    if (iconID == mIconID) return;
    mIconID = iconID;
    setNeedsRedraw();
}

void IconView::draw(const Rect&) {
    // At its own size, 32 or 16 pixels square, in the middle of the frame:
    // the Icon Utilities would stretch it to fill.
    Rect frame = absoluteFrame();
    short size = (frame.right - frame.left >= 32 && frame.bottom - frame.top >= 32) ? 32 : 16;
    short left = (frame.left + frame.right - size) / 2, top = (frame.top + frame.bottom - size) / 2;
    Rect bounds = {top, left, short(top + size), short(left + size)};
    // An icon family; else a colour or black-and-white icon, as the System's
    // alert icons are.
    if (PlotIconID(&bounds, kAlignAbsoluteCenter, kTransformNone, mIconID) != noErr) {
        if (CIconHandle color = GetCIcon(mIconID)) {
            PlotCIcon(&bounds, color);
            DisposeCIcon(color);
        } else if (Handle plain = GetIcon(mIconID)) {
            PlotIcon(&bounds, plain);
        }
    }
    clearNeedsRedraw();
}

}  // namespace ClassicUI
