/*
 * Text - Static text label view
 *
 * Displays non-editable text with configurable font size and style.
 */

#pragma once

#include "View.h"

#include <string>
#include <vector>

namespace ClassicUI {

class TextView : public View {
public:
    TextView(const std::string& text);

    void draw(const Rect& parentBounds) override;

    // Update text content (triggers layout recalculation)
    void setText(const std::string& text);

    // Update text without triggering layout - for bound views with fixed size
    void setTextContent(const std::string& text);

    const std::string& getText() const { return mText; }

    // Modifiers
    TextView& fontSize(int size);
    TextView& bold();
    // Text in a colour (0xRRGGBB), e.g. a grey label; black and white on a
    // 1-bit screen by its lightness.
    TextView& color(unsigned long rgb);
    // Long text breaks into lines at spaces to fit the width the layout
    // gives it, and grows as tall as it needs; otherwise it's one line.
    TextView& wraps(bool wrap = true);
    // The lines it shows at this width, in its font.
    std::vector<std::string> linesFor(short width) const;
    short lineHeight() const;
    YGSize measure(float width, YGMeasureMode widthMode) const;

    const char* viewTypeName() const override { return "Text"; }

private:
    std::string mText;
    int mFontSize = 12;
    bool mBold = false;
    bool mWraps = false;
    bool mHasColor = false;
    unsigned long mColor = 0;
    void useFont() const;
};

// Factory function
inline std::shared_ptr<TextView> Text(const std::string& text) {
    return std::make_shared<TextView>(text);
}

} // namespace ClassicUI
