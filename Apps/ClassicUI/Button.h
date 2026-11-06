/*
 * Button - GA-style push button control
 *
 * Custom-drawn push button matching PowerPlant's LGAPushButtonImp.
 * Uses QuickDraw rounded rects and GA bevel drawing for authentic
 * Grayscale Appearance look.
 */

#pragma once

#include "View.h"

#include <string>

namespace ClassicUI {

class ButtonView : public View {
public:
    ButtonView(const std::string& title, ActionCallback action);
    ~ButtonView() override;

    void draw(const Rect& parentBounds) override;
    bool handleClick(Point localPt) override;

    const char* viewTypeName() const override { return "Button"; }

    // Changes the title; the button keeps its size.
    void setTitle(const std::string& title) {
        if (title == mTitle) return;
        mTitle = title;
        setNeedsRedraw();
    }
    const std::string& title() const { return mTitle; }

    // Set or replace the action callback (for resource binding)
    void setAction(ActionCallback action) { mAction = std::move(action); }

    // Default button draws with a bold outline ring
    void setDefault(bool isDefault);
    bool isDefault() const { return mIsDefault; }

    // As if clicked: it flashes, then its action runs. For Return on the
    // default button, and Escape on Cancel.
    void press();

private:
    std::string mTitle;
    ActionCallback mAction;
    bool mIsDefault = false;
    bool mHilited = false;

    void drawButtonTitle(const Rect& frame);

    // Default button height for standard Mac GA buttons
    static constexpr int kButtonHeight = 20;
    /// The default ring sits outside a full-size button, this far on each side.
    static constexpr int kDefaultRingInset = 3;
};

// Factory function
inline ViewPtr Button(const std::string& title, ActionCallback action) {
    return std::make_shared<ButtonView>(title, std::move(action));
}

} // namespace ClassicUI
