/*
 * IconView - an icon from the resource chain, drawn with the Icon Utilities
 *
 * The icon family with this ID, at the view's size (32x32 for the large
 * icon, 16x16 for the small), or else the cicn or ICON: the System's alert
 * icons (0 stop, 1 note, 2 caution) are those, and the generic document is
 * a family (-4000).
 *
 *   auto icon = std::make_shared<IconView>(kCautionIcon);
 */

#pragma once

#include "View.h"

namespace ClassicUI {

class IconView : public View {
public:
    explicit IconView(short iconID) : mIconID(iconID) {}

    const char* viewTypeName() const override { return "Icon"; }

    void setIconID(short iconID);
    short iconID() const { return mIconID; }

    void draw(const Rect& parentBounds) override;

private:
    short mIconID;
};

}  // namespace ClassicUI
