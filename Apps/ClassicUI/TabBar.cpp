/*
 * TabBar - Classic Mac folder tabs, drawn by the SDK
 *
 * The Platinum tab look in the SDK's grayscale: grey tabs on the panel's
 * top line, the selected one white and joined to the panel, its outline
 * running into the panel's. See TabBar.h for the API.
 */

#include "TabBar.h"
#include "GAColorRamp.h"

#include <Quickdraw.h>

namespace ClassicUI {

namespace {

// Tab metrics, in pixels.
const short kTabHPad = 14;    // text to tab edge, each side
const short kTabSpacing = 6;  // between tabs
const short kTabInset = 2;    // panel edge to the first tab
const short kChamfer = 3;     // the tab's rounded top corners
const short kTabTextSize = 12;

// Width of a tab title with the font the tabs draw in (restores the port's
// font state, as every view must leave it as it found it).
short measureTitle(const std::string& title) {
    if (!qd.thePort) return static_cast<short>(title.length() * 7);
    short savedFont = qd.thePort->txFont;
    short savedSize = qd.thePort->txSize;
    short savedFace = qd.thePort->txFace;
    TextFont(systemFont);
    TextSize(kTabTextSize);
    TextFace(0);
    short width = TextWidth(title.c_str(), 0, static_cast<short>(title.length()));
    TextFont(savedFont);
    TextSize(savedSize);
    TextFace(savedFace);
    return width;
}

// One tab: the fill it starts as, the chamfered corners, its outline. The
// bottom is the panel's top line (the selected tab leaves it out).
void drawTabShape(const Rect& tab, bool selected) {
    if (selected) {
        GA::SetForeColor(GA::kWhite);
    } else {
        GA::SetForeColor(GA::kGray3);
    }
    PaintRect(&tab);

    // Round the top corners back to what shows behind the strip.
    Rect corner;
    corner.top = tab.top;
    corner.bottom = static_cast<short>(tab.top + kChamfer);
    corner.left = tab.left;
    corner.right = static_cast<short>(tab.left + kChamfer);
    EraseRect(&corner);
    corner.left = static_cast<short>(tab.right - kChamfer);
    corner.right = tab.right;
    EraseRect(&corner);

    ForeColor(blackColor);
    PenNormal();
    const short l = tab.left;
    const short r = static_cast<short>(tab.right - 1);
    const short t = tab.top;
    MoveTo(static_cast<short>(l + kChamfer), t);
    LineTo(static_cast<short>(r - kChamfer), t);  // top
    LineTo(r, static_cast<short>(t + kChamfer));  // top-right corner
    MoveTo(static_cast<short>(l + kChamfer), t);
    LineTo(l, static_cast<short>(t + kChamfer));  // top-left corner
    MoveTo(l, static_cast<short>(t + kChamfer));
    LineTo(l, static_cast<short>(tab.bottom - 1));  // left side
    MoveTo(r, static_cast<short>(t + kChamfer));
    LineTo(r, static_cast<short>(tab.bottom - 1));  // right side
}

} // namespace

// ============================================================================
// TabItemView
// ============================================================================

TabItemView::TabItemView(const std::string& title, ViewList children)
    : ContainerView(std::move(children))
    , mTitle(title)
{
    YGNodeStyleSetFlexDirection(mYogaNode, YGFlexDirectionColumn);
}

void TabItemView::setTitle(const std::string& title) {
    if (mTitle == title) return;
    mTitle = title;
    if (mParent) mParent->setNeedsRedraw();
}

// ============================================================================
// TabBarView
// ============================================================================

TabBarView::TabBarView(ViewList tabItems, int selectedIndex)
    : ContainerView(std::move(tabItems))
{
    YGNodeStyleSetFlexDirection(mYogaNode, YGFlexDirectionColumn);
    // The strip above, and the panel's edge, around the panes.
    YGNodeStyleSetPadding(mYogaNode, YGEdgeTop, kTabStripHeight + kPanelPadding);
    YGNodeStyleSetPadding(mYogaNode, YGEdgeLeft, kPanelPadding);
    YGNodeStyleSetPadding(mYogaNode, YGEdgeRight, kPanelPadding);
    YGNodeStyleSetPadding(mYogaNode, YGEdgeBottom, kPanelPadding);
    // Each pane fills the panel; only the selected one is in the layout.
    for (const auto& item : mChildren) {
        YGNodeStyleSetFlexGrow(item->yogaNode(), 1.0f);
        YGNodeStyleSetFlexShrink(item->yogaNode(), 1.0f);
    }
    mSelectedIndex = 0;
    if (selectedIndex > 0 && selectedIndex < static_cast<int>(mChildren.size())) {
        mSelectedIndex = selectedIndex;
    }
    for (int i = 0; i < static_cast<int>(mChildren.size()); ++i) {
        if (i != mSelectedIndex) mChildren[i]->setHidden(true);
    }
}

void TabBarView::addChild(ViewPtr child) {
    ContainerView::addChild(std::move(child));
    YGNodeStyleSetFlexGrow(child->yogaNode(), 1.0f);
    YGNodeStyleSetFlexShrink(child->yogaNode(), 1.0f);
    const int index = static_cast<int>(mChildren.size()) - 1;
    if (index != mSelectedIndex) {
        child->setHidden(true);
    } else {
        mSwitched = true;  // a pane that has never been drawn: it needs its controls
    }
    setNeedsRedraw();
}

std::string TabBarView::tabTitle(int index) const {
    if (index < 0 || index >= static_cast<int>(mChildren.size())) return "";
    const TabItemView* item = viewAs<TabItemView>(mChildren[index].get(), "TabItem");
    return item ? item->title() : std::string();
}

void TabBarView::selectTab(int index) {
    if (mChildren.empty()) return;
    if (index < 0) index = 0;
    if (index >= static_cast<int>(mChildren.size())) index = static_cast<int>(mChildren.size()) - 1;
    if (index == mSelectedIndex) return;

    mChildren[mSelectedIndex]->setHidden(true);
    mSelectedIndex = index;
    mChildren[mSelectedIndex]->setHidden(false);
    mSwitched = true;
    setNeedsRedraw();
    if (mOnTabChange) mOnTabChange(mSelectedIndex, tabTitle(mSelectedIndex));
}

Rect TabBarView::panelRect(const Rect& bounds) const {
    Rect panel;
    panel.top = static_cast<short>(bounds.top + kTabStripHeight);
    panel.left = bounds.left;
    panel.right = bounds.right;
    panel.bottom = bounds.bottom;
    return panel;
}

// Where tab `index` sits in the strip. The widths are the ones the last
// draw measured; before the first draw there are none, and nothing can be
// clicked anyway.
Rect TabBarView::tabRect(int index, const Rect& bounds) const {
    Rect tab;
    tab.top = bounds.top;
    tab.bottom = static_cast<short>(bounds.top + kTabStripHeight);
    short x = static_cast<short>(bounds.left + kTabInset);
    for (int i = 0; i < index && i < static_cast<int>(mTabWidths.size()); ++i) {
        // Each tab before this one: its padding, its title, and the gap.
        x = static_cast<short>(x + 2 * kTabHPad + mTabWidths[i] + kTabSpacing);
    }
    short width = 2 * kTabHPad;
    if (index < static_cast<int>(mTabWidths.size())) {
        width = static_cast<short>(width + mTabWidths[index]);
    }
    tab.left = x;
    tab.right = static_cast<short>(x + width);
    if (index != mSelectedIndex) {
        tab.top = static_cast<short>(bounds.top + 4);  // the selected tab is taller
    }
    return tab;
}

int TabBarView::tabAt(Point localPt, const Rect& bounds) const {
    if (localPt.v < bounds.top || localPt.v >= bounds.top + kTabStripHeight) return -1;
    const int count = static_cast<int>(mChildren.size());
    for (int i = 0; i < count; ++i) {
        Rect tab = tabRect(i, bounds);
        if (localPt.h >= tab.left && localPt.h < tab.right) return i;
    }
    return -1;
}

void TabBarView::draw(const Rect& parentBounds) {
    Rect bounds = absoluteFrame();
    PenNormal();

    // The strip, so the taller shape of the tab that was selected vanishes.
    Rect strip = bounds;
    strip.bottom = static_cast<short>(bounds.top + kTabStripHeight);
    EraseRect(&strip);

    // Measure the tabs before drawing them, so hit testing matches.
    mTabWidths.clear();
    for (const auto& item : mChildren) {
        mTabWidths.push_back(measureTitle(tabTitle(static_cast<int>(mTabWidths.size()))));
    }

    // The panel's outline, its top line opening at the selected tab.
    Rect panel = panelRect(bounds);
    const short y = panel.top;
    const short l = panel.left;
    const short r = static_cast<short>(panel.right - 1);
    const short b = static_cast<short>(panel.bottom - 1);
    ForeColor(blackColor);
    MoveTo(l, y);
    LineTo(l, b);
    LineTo(r, b);
    LineTo(r, y);
    Rect selTab = tabRect(mSelectedIndex, bounds);
    if (mChildren.empty()) {
        MoveTo(l, y);
        LineTo(r, y);
    } else {
        MoveTo(l, y);
        LineTo(selTab.left, y);
        MoveTo(static_cast<short>(selTab.right - 1), y);
        LineTo(r, y);
    }

    // The tabs, the selected one last so it owns the panel line's ends.
    const int count = static_cast<int>(mChildren.size());
    for (int i = 0; i < count; ++i) {
        if (i == mSelectedIndex) continue;
        drawTabShape(tabRect(i, bounds), false);
    }
    if (!mChildren.empty()) drawTabShape(selTab, true);

    // The titles, centred in their tabs.
    if (!mChildren.empty()) {
        TextFont(systemFont);
        TextSize(kTabTextSize);
        TextFace(0);
        ForeColor(blackColor);
        for (int i = 0; i < count; ++i) {
            Rect tab = tabRect(i, bounds);
            if (i >= static_cast<int>(mTabWidths.size())) break;
            std::string title = tabTitle(i);
            short tw = static_cast<short>(mTabWidths[i]);
            MoveTo(static_cast<short>(tab.left + (tab.right - tab.left - tw) / 2),
                   static_cast<short>(tab.top + (i == mSelectedIndex ? 14 : 12)));
            DrawText(title.c_str(), 0, static_cast<short>(title.length()));
        }
    }

    // A pane that just appeared gets its native controls, now that the
    // layout has given it a frame to put them in. (Controls are only ever
    // created for views that are showing; a pane starts out hidden.)
    if (mSwitched) {
        mSwitched = false;
        if (WindowPtr window = windowForView(this)) {
            if (mSelectedIndex < static_cast<int>(mChildren.size())) {
                View* item = mChildren[mSelectedIndex].get();
                Rect itemBounds = childAbsoluteFrame(item, bounds);
                item->createControls(window, itemBounds);
                bool ancestorsShown = true;
                for (const View* p = item->parent(); p; p = p->parent()) {
                    if (p->isHidden()) ancestorsShown = false;
                }
                item->applyControlVisibility(ancestorsShown);
            }
        }
    }

    // The selected pane, culled to what is being redrawn, as ContainerView
    // draws (the hidden ones take no part).
    GrafPtr port = qd.thePort;
    for (auto& child : mChildren) {
        if (YGNodeStyleGetDisplay(child->yogaNode()) == YGDisplayNone) continue;
        Rect childBounds = childAbsoluteFrame(child.get(), bounds);
        child->setAbsoluteFrame(childBounds);
        if (port && port->visRgn && port->clipRgn &&
            !(RectInRgn(&childBounds, port->visRgn) && RectInRgn(&childBounds, port->clipRgn)))
            continue;
        child->draw(bounds);
    }

    clearNeedsRedraw();
}

bool TabBarView::handleClick(Point localPt) {
    Rect bounds = absoluteFrame();
    int index = tabAt(localPt, bounds);
    if (index >= 0) {
        selectTab(index);
        return true;
    }
    return ContainerView::handleClick(localPt);
}

} // namespace ClassicUI
