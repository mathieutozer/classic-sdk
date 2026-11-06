/*
 * BlockEditor - a page of blocks, each edited in its own TextEdit
 *
 * Shows a header (a title, a line under it and a detail on the right) and
 * then blocks: paragraphs, headings, to-dos with Platinum checkboxes,
 * toggles with disclosure triangles, bulleted and numbered items, quotes,
 * dividers and links to other pages, nested by depth. Headings are in the
 * system font, everything else in Geneva 10; done to-dos are grey.
 *
 * The editor edits text in place and reports everything else, so the app
 * decides what a change means:
 *
 *   editor->onTextChange([](const std::string& id, const std::string& text) { ... });
 *   editor->onReturn([](const std::string& id, const std::string& before, const std::string& after) {
 *       // Split the block: the app adds a block with `after` and focuses it.
 *   });
 *   editor->onJoin([](const std::string& id) { ... });  // Delete at the start
 *   editor->onToggleCheck(...); editor->onToggleOpen(...); editor->onOpenPage(...);
 *   editor->setBlocks(blocks);  // the block being edited keeps its text
 *
 * Like Notion Classic, which this follows, text is Mac OS Roman.
 */

#pragma once

#include "PlatinumScrollBar.h"
#include "View.h"

#include <Controls.h>
#include <TextEdit.h>

#include <functional>
#include <string>
#include <vector>

namespace ClassicUI {

struct EditorBlock {
    enum Kind { Text, Heading, Todo, Bullet, Numbered, Toggle, Quote, Divider, PageLink, Other };

    std::string id;
    Kind kind = Text;
    int depth = 0;
    std::string text;
    bool checked = false;      // a to-do
    bool open = false;         // a toggle
    bool hasChildren = false;  // a toggle with something inside
    int number = 0;            // a numbered item
    bool editable = true;
};

class BlockEditorView : public View {
public:
    using IdCallback = std::function<void(const std::string& id)>;
    using TextCallback = std::function<void(const std::string& id, const std::string& text)>;
    using SplitCallback = std::function<void(const std::string& id, const std::string& before, const std::string& after)>;
    using MoveCallback = std::function<void(const std::string& id, bool up)>;

    BlockEditorView();
    ~BlockEditorView() override;

    const char* viewTypeName() const override { return "BlockEditor"; }

    void setHeader(const std::string& title, const std::string& subtitle, const std::string& detail);
    // Replaces the blocks. Blocks keep their TextEdit by ID, and the one
    // being edited keeps the text typed in it.
    void setBlocks(const std::vector<EditorBlock>& blocks);
    const std::vector<EditorBlock>& blocks() const { return mBlocks; }

    // Puts the insertion point in a block, scrolling to it.
    void focus(const std::string& id, short offset);
    // The block being edited and its text as typed, or "".
    std::string editingId() const;
    std::string textOf(const std::string& id) const;
    // Back to the top, e.g. for another page.
    void scrollToTop();
    // The font and size of everything but headings: Geneva 10 at first.
    void setBodyFont(short fontID, short size);

    BlockEditorView& onTextChange(TextCallback callback) { mOnTextChange = std::move(callback); return *this; }
    BlockEditorView& onReturn(SplitCallback callback) { mOnReturn = std::move(callback); return *this; }
    BlockEditorView& onJoin(IdCallback callback) { mOnJoin = std::move(callback); return *this; }
    BlockEditorView& onToggleCheck(IdCallback callback) { mOnToggleCheck = std::move(callback); return *this; }
    BlockEditorView& onToggleOpen(IdCallback callback) { mOnToggleOpen = std::move(callback); return *this; }
    BlockEditorView& onOpenPage(IdCallback callback) { mOnOpenPage = std::move(callback); return *this; }
    // Shift-Command-Up or Down in a block.
    BlockEditorView& onMove(MoveCallback callback) { mOnMove = std::move(callback); return *this; }

    void draw(const Rect& parentBounds) override;
    bool handleClick(Point localPt) override;
    void createControls(WindowPtr window, const Rect& bounds) override;
    void destroyControls() override;
    void updateControlBounds(const Rect& bounds) override;

    // The window's event loop calls these.
    static bool handleKeyEvent(const EventRecord& event);
    static void idleTick();
    static void windowActivated(WindowPtr window);
    static void windowDeactivated(WindowPtr window);
    static void deactivateAll();
    static bool hasActiveEditor();
    // Edit menu commands for the block being edited.
    static void doCut();
    static void doCopy();
    static void doPaste();
    static void doClear();
    static void doSelectAll();

private:
    struct Laid {
        TEHandle te = nullptr;
        short top = 0;     // from the top of the content, unscrolled
        short height = 0;
        short textTop = 0;
        short textLeft = 0;
        short lineHeight = 13;
    };

    std::vector<EditorBlock> mBlocks;
    std::vector<Laid> mLaid;
    std::string mTitle, mSubtitle, mDetail;
    WindowPtr mWindow = nullptr;
    PlatinumScrollBar mBar;
    Rect mPlacedIn = {0, 0, 0, 0};  // the bounds the blocks were last laid out in
    short mBodyFont = 3;  // Geneva
    short mBodySize = 10;
    short mScroll = 0;
    short mContentHeight = 0;
    int mActive = -1;

    TextCallback mOnTextChange;
    SplitCallback mOnReturn;
    IdCallback mOnJoin, mOnToggleCheck, mOnToggleOpen, mOnOpenPage;
    MoveCallback mOnMove;

    static BlockEditorView* sActive;

    Rect contentRect() const;
    short headerHeight() const;
    void layOut();
    void place();
    TEHandle makeTE(const EditorBlock& block);
    void useFont(EditorBlock::Kind kind) const;
    short lineHeightOf(EditorBlock::Kind kind) const;
    void disposeTEs();
    void setScroll(short scroll, bool drawNow);
    void placeBar(const Rect& bounds);
    void trackScrollBar(Point pt);
    void activate(int index);
    void deactivate();
    void showCaret();
    void drawNow();
    void textChanged(int index);
    int blockAt(short v) const;
    std::string teText(TEHandle te) const;
};

}  // namespace ClassicUI
