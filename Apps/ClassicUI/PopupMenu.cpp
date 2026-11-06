/*
 * PopupMenu - Implementation with GA appearance
 *
 * Uses manual drawing and PopUpMenuSelect for reliable popup behavior
 * across different Classic Mac OS versions.
 */

#include "PopupMenu.h"
#include "GAColorRamp.h"
#include "GADrawUtils.h"
#include "SerialDebug.h"

#include <Controls.h>
#include <Menus.h>
#include <Quickdraw.h>

#include <cstring>

namespace ClassicUI {

// Start at 200 to avoid collision with menu bar menus (which start at 128)
short PopupMenuView::sNextMenuID = 200;

PopupMenuView::PopupMenuView(std::vector<MenuItemConfig> items)
    : mItems(std::move(items))
    , mMenuID(sNextMenuID++)
{
    // Set default size
    YGNodeStyleSetWidth(mYogaNode, kDefaultWidth);
    YGNodeStyleSetHeight(mYogaNode, kPopupHeight);
}

PopupMenuView::~PopupMenuView() {
    destroyControls();
}

void PopupMenuView::buildMenu() {
    if (mMenu) {
        DeleteMenu(mMenuID);
        DisposeMenu(mMenu);
        mMenu = nullptr;
    }

    // Create an empty menu - we'll populate it with items
    Str255 menuTitle = "\p";  // Empty title for popup menus
    mMenu = NewMenu(mMenuID, menuTitle);

    if (!mMenu) {
        DEBUG_LOG("PopupMenu: Failed to create menu");
        return;
    }

    // Add items to the menu
    for (size_t i = 0; i < mItems.size(); i++) {
        const MenuItemConfig& item = mItems[i];

        if (item.isSeparator) {
            // Add separator line
            AppendMenu(mMenu, "\p(-");
        } else {
            // Convert title to Pascal string
            Str255 pItem;
            size_t len = item.title.length();
            if (len > 255) len = 255;
            pItem[0] = static_cast<unsigned char>(len);
            std::memcpy(&pItem[1], item.title.c_str(), len);

            AppendMenu(mMenu, pItem);

            // Apply initial state
            short itemNum = static_cast<short>(i + 1);  // 1-indexed

            if (item.checked) {
                CheckItem(mMenu, itemNum, true);
            }

            if (!item.enabled) {
                DisableItem(mMenu, itemNum);
            }
        }
    }

    // Insert the menu into the hierarchical menu list
    InsertMenu(mMenu, -1);
}

void PopupMenuView::createControls(WindowPtr window, const Rect& bounds) {
    mWindow = window;
    buildMenu();
}

void PopupMenuView::destroyControls() {
    if (mMenu) {
        DeleteMenu(mMenuID);
        DisposeMenu(mMenu);
        mMenu = nullptr;
    }
    mWindow = nullptr;
}

void PopupMenuView::updateControlBounds(const Rect& bounds) {
    // No control to update - we draw manually
}

void PopupMenuView::draw(const Rect& parentBounds) {
    if (!mWindow) {
        clearNeedsRedraw();
        return;
    }

    Rect bounds = absoluteFrame();

    GrafPtr savedPort;
    GetPort(&savedPort);
    SetPort(mWindow);

    // Inflate bounds to include drop shadow (1 pixel right and bottom)
    Rect eraseRect = bounds;
    eraseRect.right += 1;
    eraseRect.bottom += 1;

    // Use Yoga's layout change tracking for proper erase
    if (layoutChanged()) {
        Rect prevFrame = previousFrame();
        if (prevFrame.right > prevFrame.left && prevFrame.bottom > prevFrame.top) {
            // Inflate previous frame for its shadow too
            Rect prevEraseRect = prevFrame;
            prevEraseRect.right += 1;
            prevEraseRect.bottom += 1;

            // Create union of previous and current erase rects (both with shadow)
            Rect unionRect;
            unionRect.left = (prevEraseRect.left < eraseRect.left) ? prevEraseRect.left : eraseRect.left;
            unionRect.top = (prevEraseRect.top < eraseRect.top) ? prevEraseRect.top : eraseRect.top;
            unionRect.right = (prevEraseRect.right > eraseRect.right) ? prevEraseRect.right : eraseRect.right;
            unionRect.bottom = (prevEraseRect.bottom > eraseRect.bottom) ? prevEraseRect.bottom : eraseRect.bottom;
            EraseRect(&unionRect);
        } else {
            EraseRect(&eraseRect);
        }
        clearLayoutChanged();
    } else {
        // No layout change - just erase current bounds (with shadow)
        EraseRect(&eraseRect);
    }

    useSystemFont();

    // Draw the label if present
    if (!mLabel.empty()) {
        MoveTo(bounds.left, bounds.top + 14);
        DrawText(mLabel.c_str(), 0, mLabel.length());
    }

    drawButton(popupRect(bounds), mPressed);

    SetPort(savedPort);
    clearNeedsRedraw();
}

bool PopupMenuView::handleClick(Point localPt) {
    if (!mMenu || !mWindow) return false;

    Rect bounds = absoluteFrame();

    Rect popupRect = this->popupRect(bounds);
    if (!PtInRect(localPt, &popupRect)) return false;

    // Convert to global coordinates for PopUpMenuSelect
    GrafPtr savedPort;
    GetPort(&savedPort);
    SetPort(mWindow);

    Point globalPt;
    globalPt.h = popupRect.left;
    globalPt.v = popupRect.top;
    LocalToGlobal(&globalPt);

    // Show the button pressed while the menu is up, with the current
    // choice checked the way System 7 pop-up menus mark it.
    mPressed = true;
    drawButton(popupRect, true);
    for (short item = 1; item <= static_cast<short>(mItems.size()); item++) {
        CheckItem(mMenu, item, item == mSelection);
    }

    // Show the popup menu
    // PopUpMenuSelect returns (menuID << 16) | itemNum, or 0 if no selection
    long result = PopUpMenuSelect(
        mMenu,
        globalPt.v,           // top
        globalPt.h,           // left
        mSelection            // currently selected item
    );

    mPressed = false;
    drawButton(popupRect, false);

    SetPort(savedPort);

    if (result != 0) {
        short selectedItem = result & 0xFFFF;

        if (selectedItem > 0 && selectedItem != mSelection) {
            mSelection = selectedItem;

            // Get the selected item's title
            std::string title = selectedTitle();

            // Redraw to show new selection
            setNeedsRedraw();

            // Invoke callback
            if (mChangeHandler) {
                mChangeHandler(mSelection, title);
            }

            // Execute the item's action if it has one
            if (mSelection > 0 && static_cast<size_t>(mSelection) <= mItems.size()) {
                const MenuItemConfig& item = mItems[mSelection - 1];
                if (item.action) {
                    item.action();
                }
            }
        }
    }

    return true;
}

void PopupMenuView::useSystemFont() {
    TextFont(systemFont);
    TextSize(0);
    TextFace(normal);
}

// The button sits to the right of the label, if there is one.
Rect PopupMenuView::popupRect(const Rect& bounds) {
    Rect rect = bounds;
    if (!mLabel.empty()) {
        useSystemFont();
        rect.left += TextWidth(mLabel.c_str(), 0, mLabel.length()) + 8;
    }
    return rect;
}

// ---------------------------------------------------------------------------
// drawButton - GA pop-up button, after PowerPlant's LGAPopupButtonImp
//
// A bevelled face like the push button's, with the current choice on the
// left and an arrow box holding a filled down-pointing triangle on the right.
// ---------------------------------------------------------------------------

void PopupMenuView::drawButton(Rect frame, bool pressed) {
    ForeColor(blackColor);
    FrameRoundRect(&frame, 6, 6);

    Rect face = frame;
    InsetRect(&face, 1, 1);
    GA::SetForeColor(pressed ? GA::kGray5 : GA::kGray2);
    PaintRect(&face);

    // Raised bevel, or sunken while pressed.
    GA::SetForeColor(pressed ? GA::kGray8 : GA::kWhite);
    GA::TopLeftSide(face, 0, 0, 1, 1);
    GA::SetForeColor(pressed ? GA::kGray4 : GA::kGray5);
    GA::BottomRightSide(face, 1, 1, 0, 0);

    // Arrow box, divided from the text by a groove.
    short dividerX = frame.right - kArrowBoxWidth;
    GA::SetForeColor(pressed ? GA::kGray8 : GA::kGray5);
    MoveTo(dividerX, face.top + 1);
    LineTo(dividerX, face.bottom - 2);
    GA::SetForeColor(pressed ? GA::kGray4 : GA::kWhite);
    MoveTo(dividerX + 1, face.top + 1);
    LineTo(dividerX + 1, face.bottom - 2);

    short arrowLeft = dividerX + (frame.right - dividerX - 7) / 2 + 1;
    short arrowTop = frame.top + (frame.bottom - frame.top - 4) / 2;
    ForeColor(pressed ? whiteColor : blackColor);
    for (short row = 0; row < 4; row++) {
        MoveTo(arrowLeft + row, arrowTop + row);
        LineTo(arrowLeft + 6 - row, arrowTop + row);
    }

    // The current choice, clipped to the text area.
    std::string title = selectedTitle();
    if (!title.empty()) {
        useSystemFont();
        Rect textArea = face;
        textArea.left += 5;
        textArea.right = dividerX - 2;
        RgnHandle savedClip = NewRgn();
        GetClip(savedClip);
        ClipRect(&textArea);
        FontInfo info;
        GetFontInfo(&info);
        short baseline = frame.top + (frame.bottom - frame.top + info.ascent - info.descent) / 2;
        ForeColor(pressed ? whiteColor : blackColor);
        MoveTo(textArea.left, baseline);
        DrawText(title.c_str(), 0, title.length());
        SetClip(savedClip);
        DisposeRgn(savedClip);
    }
    ForeColor(blackColor);
}

PopupMenuView& PopupMenuView::selection(int index) {
    if (index >= 1 && static_cast<size_t>(index) <= mItems.size()) {
        mSelection = index;
        setNeedsRedraw();
    }
    return *this;
}

std::string PopupMenuView::selectedTitle() const {
    if (mSelection > 0 && static_cast<size_t>(mSelection) <= mItems.size()) {
        return mItems[mSelection - 1].title;
    }
    return "";
}

PopupMenuView& PopupMenuView::label(const std::string& text) {
    mLabel = text;
    return *this;
}

PopupMenuView& PopupMenuView::onChange(ChangeHandler handler) {
    mChangeHandler = std::move(handler);
    return *this;
}

PopupMenuView& PopupMenuView::width(float w) {
    // Like SwiftUI's .frame(width:) - sets a fixed width
    YGNodeStyleSetWidth(mYogaNode, w);
    YGNodeStyleSetMinWidth(mYogaNode, w);
    YGNodeStyleSetMaxWidth(mYogaNode, w);
    return *this;
}

void PopupMenuView::syncSelectionToControl() {
    setNeedsRedraw();
}

} // namespace ClassicUI
