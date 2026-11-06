/*
 * Text - Implementation
 */

#include "Text.h"
#include "GAColorRamp.h"

#include <Quickdraw.h>
#include <Fonts.h>

#include <cstring>

namespace ClassicUI {

/// As a Mac's dialogs set text: 12 points and up in the system font,
/// anything smaller in Geneva.
static short fontFor(int size) { return size >= 12 ? 0 : 1; }

/// Measure text width using QuickDraw's StringWidth after setting the font.
/// This gives the exact rendered width rather than a rough estimate.
static int measureTextWidth(const std::string& text, int fontSize, bool bold) {
    // Save current font state so we don't pollute the GrafPort
    // (e.g., the Window Manager uses port state to draw title bars)
    short savedFont = qd.thePort->txFont;
    short savedSize = qd.thePort->txSize;
    short savedFace = qd.thePort->txFace;

    TextFont(fontFor(fontSize));
    TextSize(fontSize);
    TextFace(bold ? 1 : 0);

    Str255 pstr;
    size_t len = text.length();
    if (len > 255) len = 255;
    pstr[0] = len;
    std::memcpy(&pstr[1], text.c_str(), len);

    int width = StringWidth(pstr);

    // Restore font state
    TextFont(savedFont);
    TextSize(savedSize);
    TextFace(savedFace);

    return width;
}

TextView::TextView(const std::string& text)
    : mText(text)
{
    // Use QuickDraw measurement for accurate Yoga sizing
    int measuredWidth = measureTextWidth(mText, mFontSize, mBold);
    int estimatedHeight = mFontSize + 4;

    YGNodeStyleSetWidth(mYogaNode, measuredWidth);
    YGNodeStyleSetHeight(mYogaNode, estimatedHeight);
}

void TextView::draw(const Rect& parentBounds) {
    // Use pre-computed absolute frame from resolveFrames phase
    Rect bounds = absoluteFrame();

    // Set font
    TextFont(fontFor(mFontSize));
    TextSize(mFontSize);
    if (mBold) {
        TextFace(1); // bold style = 1
    } else {
        TextFace(0);
    }

    // Convert to Pascal string for drawing
    Str255 pstr;
    size_t len = mText.length();
    if (len > 255) len = 255;
    pstr[0] = len;
    std::memcpy(&pstr[1], mText.c_str(), len);

    // Erase: if layout changed, Yoga gave us a new frame — erase the old
    // frame too so stale pixels from the previous position are cleared.
    if (layoutChanged()) {
        Rect prevFrame = previousFrame();
        if (prevFrame.right > prevFrame.left && prevFrame.bottom > prevFrame.top) {
            EraseRect(&prevFrame);
        }
        clearLayoutChanged();
    }
    EraseRect(&bounds);
    if (mHasColor) {
        RGBColor color = {static_cast<unsigned short>(((mColor >> 16) & 0xFF) * 257),
                          static_cast<unsigned short>(((mColor >> 8) & 0xFF) * 257),
                          static_cast<unsigned short>((mColor & 0xFF) * 257)};
        GA::ForeRGB(color);
    }

    if (mWraps) {
        short line = lineHeight();
        short y = bounds.top;
        FontInfo info;
        GetFontInfo(&info);
        for (const std::string& text : linesFor(short(bounds.right - bounds.left))) {
            MoveTo(bounds.left, y + info.ascent);
            DrawText(text.data(), 0, short(text.size()));
            y += line;
        }
        if (mHasColor) ForeColor(blackColor);
        clearNeedsRedraw();
        return;
    }

    // Draw text at baseline
    MoveTo(bounds.left, bounds.bottom - 3);
    DrawString(pstr);
    if (mHasColor) ForeColor(blackColor);

    clearNeedsRedraw();
}

void TextView::setText(const std::string& text) {
    if (mText == text) return;
    mText = text;
    // Use QuickDraw for accurate width; wrapping text measures itself.
    if (mWraps) YGNodeMarkDirty(mYogaNode);
    else YGNodeStyleSetWidth(mYogaNode, measureTextWidth(mText, mFontSize, mBold));
    setNeedsLayout();
    // Schedule an update; with layout pending this covers the parent, so
    // both the old and the new text are redrawn.
    setNeedsRedraw();
}

void TextView::setTextContent(const std::string& text) {
    // Delegate to setText so the full Yoga layout pipeline runs:
    // setNeedsLayout → layoutContent → resolveFrames (saves previousFrame)
    // → draw (erases old + new frames).
    setText(text);
}

TextView& TextView::color(unsigned long rgb) {
    mColor = rgb;
    mHasColor = true;
    setNeedsRedraw();
    return *this;
}

TextView& TextView::fontSize(int size) {
    mFontSize = size;
    if (mWraps) {
        YGNodeMarkDirty(mYogaNode);
        return *this;
    }
    // Re-measure width with updated font size
    int measuredWidth = measureTextWidth(mText, mFontSize, mBold);
    YGNodeStyleSetWidth(mYogaNode, measuredWidth);
    YGNodeStyleSetHeight(mYogaNode, size + 4);
    return *this;
}

void TextView::useFont() const {
    TextFont(fontFor(mFontSize));
    TextSize(mFontSize);
    TextFace(mBold ? 1 : 0);
}

short TextView::lineHeight() const {
    short savedFont = qd.thePort->txFont, savedSize = qd.thePort->txSize, savedFace = qd.thePort->txFace;
    useFont();
    FontInfo info;
    GetFontInfo(&info);
    TextFont(savedFont);
    TextSize(savedSize);
    TextFace(savedFace);
    return info.ascent + info.descent + info.leading;
}

std::vector<std::string> TextView::linesFor(short width) const {
    short savedFont = qd.thePort->txFont, savedSize = qd.thePort->txSize, savedFace = qd.thePort->txFace;
    useFont();
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < mText.size()) {
        // As many words as fit; a word wider than the line goes on its own.
        size_t end = start, fits = start;
        while (end <= mText.size()) {
            size_t space = mText.find(' ', end);
            size_t wordEnd = space == std::string::npos ? mText.size() : space;
            short w = TextWidth(const_cast<char*>(mText.data()), short(start), short(wordEnd - start));
            if (w > width && fits > start) break;
            fits = wordEnd;
            if (space == std::string::npos) break;
            end = space + 1;
        }
        lines.push_back(mText.substr(start, fits - start));
        start = fits;
        while (start < mText.size() && mText[start] == ' ') start++;
    }
    TextFont(savedFont);
    TextSize(savedSize);
    TextFace(savedFace);
    return lines;
}

static YGSize measureWrapped(YGNodeConstRef node, float width, YGMeasureMode widthMode, float, YGMeasureMode) {
    const TextView* view = static_cast<const TextView*>(YGNodeGetContext(node));
    return view->measure(width, widthMode);
}

YGSize TextView::measure(float width, YGMeasureMode widthMode) const {
    int natural = measureTextWidth(mText, mFontSize, mBold);
    short limit = widthMode == YGMeasureModeUndefined ? 32767 : short(width);
    std::vector<std::string> lines = linesFor(limit);
    YGSize size;
    size.width = widthMode == YGMeasureModeExactly ? width : float(natural < limit ? natural : limit);
    size.height = float((lines.empty() ? 1 : lines.size()) * lineHeight());
    return size;
}

TextView& TextView::wraps(bool wrap) {
    if (wrap == mWraps) return *this;
    mWraps = wrap;
    if (wrap) {
        YGNodeStyleSetWidthAuto(mYogaNode);
        YGNodeStyleSetHeightAuto(mYogaNode);
        YGNodeSetContext(mYogaNode, this);
        YGNodeSetMeasureFunc(mYogaNode, measureWrapped);
        // As wide as its parent allows.
        YGNodeStyleSetAlignSelf(mYogaNode, YGAlignStretch);
    } else {
        YGNodeSetMeasureFunc(mYogaNode, nullptr);
        YGNodeStyleSetWidth(mYogaNode, measureTextWidth(mText, mFontSize, mBold));
        YGNodeStyleSetHeight(mYogaNode, mFontSize + 4);
    }
    setNeedsLayout();
    return *this;
}

TextView& TextView::bold() {
    mBold = true;
    if (mWraps) {
        YGNodeMarkDirty(mYogaNode);
        return *this;
    }
    // Re-measure width with bold style
    int measuredWidth = measureTextWidth(mText, mFontSize, mBold);
    YGNodeStyleSetWidth(mYogaNode, measuredWidth);
    return *this;
}

} // namespace ClassicUI
