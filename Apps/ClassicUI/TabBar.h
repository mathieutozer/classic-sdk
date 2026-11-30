/*
 * TabBar - Classic Mac folder tabs, drawn by the SDK
 *
 * A tab bar shows one of several panes at a time, with a tab strip above
 * a panel: the Platinum look in the SDK's grayscale, like GroupBox and
 * DatePickerView it draws its own pixels, so it is the same on every Mac
 * and in the native preview. The selected tab is white and joins the
 * panel's outline; the others are grey and sit on it.
 *
 * The children are TabItemViews, one per tab, each with a title and the
 * content it shows when selected:
 *
 *   auto tabs = TabBar({
 *       TabItem("Controls", VStack({ Button("OK", onOK) })),
 *       TabItem("Date", DatePicker(2026, 11, 28))
 *   }, 0);
 *   tabs->setOnTabChange([](int index, const std::string& title) { ... });
 *
 * Only the selected item is in the layout (the others are hidden, like
 * any View that setHidden() was called on), so the visible pane fills the
 * panel and clicks reach it. Views in a pane that was never shown get
 * their native controls when it first appears; the tab bar sees to that
 * itself, in draw(), once the pane has a frame.
 */

#pragma once

#include "View.h"

#include <functional>
#include <string>
#include <vector>

namespace ClassicUI {

// One tab: its title, and the content shown while it is selected.
class TabItemView : public ContainerView {
public:
    TabItemView(const std::string& title, ViewList children = {});

    const std::string& title() const { return mTitle; }
    void setTitle(const std::string& title);

    const char* viewTypeName() const override { return "TabItem"; }

private:
    std::string mTitle;
};

// The tab bar itself. Children are TabItemViews; see the file comment.
class TabBarView : public ContainerView {
public:
    // `selectedIndex` is the tab that starts out shown.
    TabBarView(ViewList tabItems, int selectedIndex = 0);

    // Show tab `index` (clamped). Fires onTabChange when it changes.
    void selectTab(int index);
    int selectedIndex() const { return mSelectedIndex; }

    // The title of tab `index`, or "" if there is no such tab.
    std::string tabTitle(int index) const;

    // Called with the new index and title when the user picks a tab.
    void setOnTabChange(std::function<void(int index, const std::string& title)> callback) {
        mOnTabChange = std::move(callback);
    }

    void addChild(ViewPtr child) override;
    void draw(const Rect& parentBounds) override;
    bool handleClick(Point localPt) override;

    const char* viewTypeName() const override { return "TabBar"; }

    // Chrome metrics, shared with Code Beige's layout engine.
    static constexpr short kTabStripHeight = 20;  // the tabs, above the panel
    static constexpr short kPanelPadding = 8;     // panel edge to content

private:
    int mSelectedIndex = 0;
    bool mSwitched = false;  // a tab switch is waiting to be drawn
    std::function<void(int, const std::string&)> mOnTabChange;
    std::vector<short> mTabWidths;  // measured at the last draw, for hit testing

    // Where tab `index` sits in the strip, measured with the current font.
    Rect tabRect(int index, const Rect& bounds) const;
    // The panel, below the strip.
    Rect panelRect(const Rect& bounds) const;
    // The tab at `localPt`, or -1 (the strip's tabs only, not the panes).
    int tabAt(Point localPt, const Rect& bounds) const;
};

// Factory functions, like VStack and Text.
inline ViewPtr TabBar(ViewList tabItems, int selectedIndex = 0) {
    return std::make_shared<TabBarView>(std::move(tabItems), selectedIndex);
}

inline ViewPtr TabItem(const std::string& title, ViewList children = {}) {
    return std::make_shared<TabItemView>(title, std::move(children));
}

} // namespace ClassicUI
