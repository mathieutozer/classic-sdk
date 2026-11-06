#include "BlockEditor.h"
#include "GAColorRamp.h"

#include "Checkbox.h"
#include "DisclosureTriangle.h"
#include "TextEditor.h"
#include "TextField.h"

#include <Events.h>
#include <Fonts.h>
#include <Quickdraw.h>
#include <Scrap.h>
#include <ToolUtils.h>

#include <algorithm>
#include <cstring>

namespace ClassicUI {

BlockEditorView* BlockEditorView::sActive = nullptr;

static const short kGeneva = 3;
static const short kSystemFont = 0;
static const short kScrollBarWidth = 16;
static const short kMargin = 8;
static const short kIndent = 20;
static const short kMarkerWidth = 20;
static const short kLongLine = 10000;

static short markerWidth(EditorBlock::Kind kind) {
    switch (kind) {
    case EditorBlock::Todo:
    case EditorBlock::Toggle:
    case EditorBlock::Bullet:
    case EditorBlock::Numbered:
    case EditorBlock::Quote:
    case EditorBlock::PageLink:
        return kMarkerWidth;
    default:
        return 0;
    }
}

// Headings in the system font; everything else in the body font.
void BlockEditorView::useFont(EditorBlock::Kind kind) const {
    TextFont(kind == EditorBlock::Heading ? kSystemFont : mBodyFont);
    TextSize(kind == EditorBlock::Heading ? 12 : mBodySize);
    TextFace(0);
}

short BlockEditorView::lineHeightOf(EditorBlock::Kind kind) const {
    useFont(kind);
    FontInfo info;
    GetFontInfo(&info);
    return info.ascent + info.descent + info.leading;
}

static void grey(unsigned short level) {
    RGBColor color = {level, level, level};
    GA::ForeRGB(color);
}

BlockEditorView::BlockEditorView() {}

BlockEditorView::~BlockEditorView() { destroyControls(); }

// MARK: - Content

void BlockEditorView::setHeader(const std::string& title, const std::string& subtitle, const std::string& detail) {
    if (title == mTitle && subtitle == mSubtitle && detail == mDetail) return;
    bool moves = (title.empty() != mTitle.empty()) || (subtitle.empty() != mSubtitle.empty());
    mTitle = title;
    mSubtitle = subtitle;
    mDetail = detail;
    if (moves) layOut();
    setNeedsRedraw();
}

void BlockEditorView::setBlocks(const std::vector<EditorBlock>& blocks) {
    std::string activeId = mActive >= 0 && mActive < int(mBlocks.size()) ? mBlocks[mActive].id : "";
    std::vector<Laid> laid(blocks.size());
    // Keep each block's TextEdit by ID; the one being edited keeps its text.
    for (size_t i = 0; i < blocks.size(); i++) {
        for (size_t j = 0; j < mBlocks.size(); j++) {
            if (!mLaid[j].te || mBlocks[j].id != blocks[i].id || mBlocks[j].kind != blocks[i].kind) continue;
            laid[i].te = mLaid[j].te;
            mLaid[j].te = nullptr;
            if (blocks[i].id != activeId && teText(laid[i].te) != blocks[i].text) {
                if (mWindow) SetPort(mWindow);
                TESetText(blocks[i].text.data(), long(blocks[i].text.size()), laid[i].te);
            }
            break;
        }
    }
    disposeTEs();
    mBlocks = blocks;
    mLaid = laid;
    mActive = -1;
    for (size_t i = 0; i < mBlocks.size(); i++) {
        if (!mLaid[i].te && mWindow) mLaid[i].te = makeTE(mBlocks[i]);
        if (!activeId.empty() && mBlocks[i].id == activeId) mActive = int(i);
    }
    if (mActive < 0 && sActive == this) sActive = nullptr;
    layOut();
    setNeedsRedraw();
}

std::string BlockEditorView::editingId() const {
    return sActive == this && mActive >= 0 && mActive < int(mBlocks.size()) ? mBlocks[mActive].id : "";
}

std::string BlockEditorView::textOf(const std::string& id) const {
    for (size_t i = 0; i < mBlocks.size(); i++) {
        if (mBlocks[i].id == id) return mLaid[i].te ? teText(mLaid[i].te) : mBlocks[i].text;
    }
    return "";
}

std::string BlockEditorView::teText(TEHandle te) const {
    if (!te) return "";
    CharsHandle chars = TEGetText(te);
    long length = (*te)->teLength;
    return chars ? std::string(reinterpret_cast<const char*>(*chars), size_t(length)) : std::string();
}

TEHandle BlockEditorView::makeTE(const EditorBlock& block) {
    if (block.kind == EditorBlock::Divider) return nullptr;
    SetPort(mWindow);
    useFont(block.kind);
    Rect dest = {0, 0, kLongLine, 100};
    Rect view = dest;
    TEHandle te = TENew(&dest, &view);
    if (!te) return nullptr;
    (*te)->txFont = block.kind == EditorBlock::Heading ? kSystemFont : mBodyFont;
    (*te)->txSize = block.kind == EditorBlock::Heading ? 12 : mBodySize;
    std::string text = block.kind == EditorBlock::PageLink && block.text.empty() ? "Untitled" : block.text;
    TESetText(text.data(), long(text.size()), te);
    return te;
}

void BlockEditorView::setBodyFont(short fontID, short size) {
    if (fontID == mBodyFont && size == mBodySize) return;
    mBodyFont = fontID;
    mBodySize = size;
    if (!mWindow) return;
    // TextEdit keeps a record's font, so each block gets a new one.
    if (sActive == this) deactivate();
    disposeTEs();
    for (size_t i = 0; i < mBlocks.size(); i++) mLaid[i].te = makeTE(mBlocks[i]);
    layOut();
    setNeedsRedraw();
}

void BlockEditorView::disposeTEs() {
    for (auto& laid : mLaid) {
        if (laid.te) TEDispose(laid.te);
        laid.te = nullptr;
    }
}

// MARK: - Layout

Rect BlockEditorView::contentRect() const {
    Rect r = absoluteFrame();
    InsetRect(&r, 1, 1);
    r.right -= kScrollBarWidth - 1;
    return r;
}

short BlockEditorView::headerHeight() const {
    short height = 0;
    if (!mTitle.empty()) height += 8 + 16;
    if (!mSubtitle.empty()) height += 13;
    return height ? height + 6 : 4;
}

void BlockEditorView::layOut() {
    Rect content = contentRect();
    short y = headerHeight();
    for (size_t i = 0; i < mBlocks.size(); i++) {
        const EditorBlock& block = mBlocks[i];
        Laid& laid = mLaid[i];
        laid.lineHeight = lineHeightOf(block.kind);
        short topPad = block.kind == EditorBlock::Heading ? 8 : 2;
        short bottomPad = block.kind == EditorBlock::Heading ? 3 : 2;
        laid.top = y;
        laid.textTop = y + topPad;
        laid.textLeft = content.left + kMargin + block.depth * kIndent + markerWidth(block.kind);
        short textHeight = laid.lineHeight;
        if (block.kind == EditorBlock::Divider) {
            textHeight = 5;
        } else if (laid.te) {
            Rect dest = {0, laid.textLeft, kLongLine, short(content.right - kMargin)};
            (*laid.te)->destRect = dest;
            TECalText(laid.te);
            short lines = std::max<short>(1, (*laid.te)->nLines);
            textHeight = lines * (*laid.te)->lineHeight;
        }
        laid.height = topPad + textHeight + bottomPad;
        y += laid.height;
    }
    mContentHeight = y + kMargin;
    short visible = content.bottom - content.top;
    short maxScroll = std::max<short>(0, mContentHeight - visible);
    if (mScroll > maxScroll) mScroll = maxScroll;
    mBar.setRange(maxScroll);
    mBar.setValue(mScroll);
    place();
}

// Moves each TextEdit to where its block is with the scroll as it is.
void BlockEditorView::place() {
    Rect content = contentRect();
    for (size_t i = 0; i < mBlocks.size(); i++) {
        Laid& laid = mLaid[i];
        if (!laid.te) continue;
        short top = content.top + laid.textTop - mScroll;
        Rect dest = (*laid.te)->destRect;
        OffsetRect(&dest, 0, top - dest.top);
        (*laid.te)->destRect = dest;
        (*laid.te)->viewRect = content;
    }
}

int BlockEditorView::blockAt(short v) const {
    short y = v - contentRect().top + mScroll;
    for (size_t i = 0; i < mBlocks.size(); i++) {
        if (y >= mLaid[i].top && y < mLaid[i].top + mLaid[i].height) return int(i);
    }
    return -1;
}

void BlockEditorView::setScroll(short scroll, bool now) {
    Rect content = contentRect();
    short maxScroll = std::max<short>(0, mContentHeight - (content.bottom - content.top));
    scroll = std::max<short>(0, std::min(scroll, maxScroll));
    if (scroll == mScroll) return;
    mScroll = scroll;
    mBar.setValue(mScroll);
    place();
    if (now) drawNow();
    else setNeedsRedraw();
}

void BlockEditorView::scrollToTop() { setScroll(0, false); }

// MARK: - Drawing

void BlockEditorView::drawNow() {
    if (!mWindow) return;
    SetPort(mWindow);
    draw(absoluteFrame());
}

void BlockEditorView::draw(const Rect&) {
    Rect bounds = absoluteFrame();
    Rect content = contentRect();
    PenNormal();
    ForeColor(blackColor);
    BackColor(whiteColor);
    FrameRect(&bounds);
    EraseRect(&content);

    RgnHandle saved = NewRgn();
    GetClip(saved);
    ClipRect(&content);

    // The header: the title, a line under it, and the detail on the right.
    short y = content.top - mScroll;
    if (!mTitle.empty()) {
        y += 8 + 12;
        TextFont(kSystemFont); TextSize(12); TextFace(0);
        MoveTo(content.left + kMargin, y);
        DrawText(mTitle.data(), 0, short(mTitle.size()));
        if (!mDetail.empty()) {
            TextFont(kGeneva); TextSize(10);
            grey(0x7777);
            MoveTo(content.right - kMargin - TextWidth(mDetail.data(), 0, short(mDetail.size())), y);
            DrawText(mDetail.data(), 0, short(mDetail.size()));
            ForeColor(blackColor);
        }
        y += 4;
    }
    if (!mSubtitle.empty()) {
        y += 11;
        TextFont(kGeneva); TextSize(10); TextFace(0);
        grey(0x7777);
        MoveTo(content.left + kMargin, y);
        DrawText(mSubtitle.data(), 0, short(mSubtitle.size()));
        ForeColor(blackColor);
    }

    for (size_t i = 0; i < mBlocks.size(); i++) {
        const EditorBlock& block = mBlocks[i];
        const Laid& laid = mLaid[i];
        short top = content.top + laid.top - mScroll;
        if (top > content.bottom) break;
        if (top + laid.height < content.top) continue;
        short textTop = content.top + laid.textTop - mScroll;
        short markerLeft = laid.textLeft - kMarkerWidth;
        short middle = textTop + laid.lineHeight / 2;
        bool done = block.kind == EditorBlock::Todo && block.checked;
        if (done) grey(0x7777);
        if (laid.te) {
            TEUpdate(&content, laid.te);
        } else if (block.kind != EditorBlock::Divider) {
            // The native preview has no TextEdit: the first line will do.
            MoveTo(laid.textLeft, textTop + laid.lineHeight - 3);
            DrawText(block.text.data(), 0, short(std::min<size_t>(block.text.size(), 200)));
        }
        if (done) ForeColor(blackColor);
        // Markers after the text: TextEdit erases the lines it draws.
        useFont(block.kind);
        switch (block.kind) {
        case EditorBlock::Todo: {
            Rect box = {short(middle - 6), short(markerLeft + 2), short(middle + 6), short(markerLeft + 14)};
            CheckboxView::drawBox(box, block.checked);
            break;
        }
        case EditorBlock::Toggle:
            drawGADisclosureTriangle(markerLeft + 2, middle - 6, block.open ? kTriEnabledDown : kTriEnabledRight);
            break;
        case EditorBlock::Bullet: {
            Rect dot = {short(middle - 2), short(markerLeft + 6), short(middle + 2), short(markerLeft + 10)};
            PaintOval(&dot);
            break;
        }
        case EditorBlock::Numbered: {
            std::string number = std::to_string(block.number) + ".";
            MoveTo(laid.textLeft - 4 - TextWidth(number.data(), 0, short(number.size())), textTop + laid.lineHeight - 3);
            DrawText(number.data(), 0, short(number.size()));
            break;
        }
        case EditorBlock::Quote: {
            Rect bar = {textTop, short(markerLeft + 6), short(textTop + laid.height - 4), short(markerLeft + 8)};
            PaintRect(&bar);
            break;
        }
        case EditorBlock::PageLink: {
            // A small page: a sheet with its corner folded.
            short l = markerLeft + 3, t = middle - 6;
            MoveTo(l, t); LineTo(l + 6, t); LineTo(l + 9, t + 3); LineTo(l + 9, t + 11);
            LineTo(l, t + 11); LineTo(l, t);
            MoveTo(l + 6, t); LineTo(l + 6, t + 3); LineTo(l + 9, t + 3);
            break;
        }
        case EditorBlock::Divider: {
            grey(0xAAAA);
            MoveTo(laid.textLeft, textTop + 2);
            LineTo(content.right - kMargin, textTop + 2);
            ForeColor(blackColor);
            break;
        }
        default:
            break;
        }
    }

    SetClip(saved);
    DisposeRgn(saved);
    if (mWindow) mBar.draw();
    clearNeedsRedraw();
}

// MARK: - Controls

void BlockEditorView::createControls(WindowPtr window, const Rect& bounds) {
    destroyControls();
    mWindow = window;
    SetPort(window);
    mPlacedIn = bounds;
    placeBar(bounds);
    for (size_t i = 0; i < mBlocks.size(); i++) {
        if (!mLaid[i].te) mLaid[i].te = makeTE(mBlocks[i]);
    }
    layOut();
}

void BlockEditorView::destroyControls() {
    if (sActive == this) deactivate();
    disposeTEs();
    mWindow = nullptr;
}

void BlockEditorView::updateControlBounds(const Rect& bounds) {
    // Laying the blocks out again recalculates every TextEdit record.
    if (EqualRect(&bounds, &mPlacedIn)) return;
    mPlacedIn = bounds;
    placeBar(bounds);
    layOut();
    setNeedsRedraw();
}

// Along the right, short of the grow box when the editor runs into the
// window's corner.
void BlockEditorView::placeBar(const Rect& bounds) {
    Rect bar = {short(bounds.top), short(bounds.right - kScrollBarWidth), short(bounds.bottom - growBoxInset(mWindow, bounds)),
                short(bounds.right)};
    mBar.setBounds(bar);
}

void BlockEditorView::trackScrollBar(Point pt) {
    Rect content = contentRect();
    short page = std::max<short>(16, content.bottom - content.top - 16);
    SetPort(mWindow);
    mBar.track(pt, 16, page, [this](short value) { setScroll(value, true); });
}

// MARK: - Clicks and keys

bool BlockEditorView::handleClick(Point pt) {
    Rect bounds = absoluteFrame();
    if (!PtInRect(pt, &bounds)) return false;
    if (mWindow && pt.h >= bounds.right - kScrollBarWidth) {
        trackScrollBar(pt);
        return true;
    }
    int index = blockAt(pt.v);
    if (index < 0) {
        // Below the last block: the end of it, as in a document.
        short last = int(mBlocks.size()) - 1;
        if (last >= 0 && pt.v > contentRect().top + mLaid[last].top - mScroll && mBlocks[last].editable) {
            focus(mBlocks[last].id, short(textOf(mBlocks[last].id).size()));
        }
        return true;
    }
    const EditorBlock& block = mBlocks[index];
    if (pt.h < mLaid[index].textLeft && pt.h >= mLaid[index].textLeft - kMarkerWidth) {
        std::string id = block.id;
        if (block.kind == EditorBlock::Todo && mOnToggleCheck) mOnToggleCheck(id);
        else if (block.kind == EditorBlock::Toggle && mOnToggleOpen) mOnToggleOpen(id);
        else if (block.kind == EditorBlock::PageLink && mOnOpenPage) mOnOpenPage(id);
        return true;
    }
    if (block.kind == EditorBlock::PageLink) {
        if (mOnOpenPage) mOnOpenPage(block.id);
        return true;
    }
    if (!block.editable || !mLaid[index].te) return true;
    activate(index);
    EventRecord event;
    bool shift = EventAvail(0, &event) && (event.modifiers & shiftKey);
    TEClick(pt, shift, mLaid[index].te);
    return true;
}

void BlockEditorView::activate(int index) {
    if (sActive && (sActive != this || sActive->mActive != index)) sActive->deactivate();
    TextEditorView::deactivateAll();
    TextFieldView::deactivateAll();
    mActive = index;
    sActive = this;
    if (mWindow) SetPort(mWindow);
    if (mLaid[index].te) TEActivate(mLaid[index].te);
}

void BlockEditorView::deactivate() {
    if (mActive >= 0 && mActive < int(mLaid.size()) && mLaid[mActive].te) {
        if (mWindow) SetPort(mWindow);
        TEDeactivate(mLaid[mActive].te);
    }
    if (sActive == this) sActive = nullptr;
}

void BlockEditorView::focus(const std::string& id, short offset) {
    for (size_t i = 0; i < mBlocks.size(); i++) {
        if (mBlocks[i].id != id || !mLaid[i].te) continue;
        activate(int(i));
        TESetSelect(offset, offset, mLaid[i].te);
        showCaret();
        return;
    }
}

// Scrolls so the insertion point shows.
void BlockEditorView::showCaret() {
    if (mActive < 0 || !mLaid[mActive].te) return;
    Rect content = contentRect();
    TEHandle te = mLaid[mActive].te;
    Point caret = TEGetPoint((*te)->selStart, te);
    short height = (*te)->lineHeight;
    if (caret.v > content.bottom - 2) setScroll(mScroll + caret.v - content.bottom + 4, true);
    else if (caret.v - height < content.top + 2) setScroll(mScroll - (content.top + 4 - (caret.v - height)), true);
}

void BlockEditorView::textChanged(int index) {
    Laid& laid = mLaid[index];
    short lines = (*laid.te)->nLines;
    TECalText(laid.te);
    if ((*laid.te)->nLines != lines) {
        layOut();
        drawNow();
    }
    if (mOnTextChange) mOnTextChange(mBlocks[index].id, teText(laid.te));
}

bool BlockEditorView::handleKeyEvent(const EventRecord& event) {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0 || editor->mActive >= int(editor->mBlocks.size())) return false;
    int index = editor->mActive;
    TEHandle te = editor->mLaid[index].te;
    char key = event.message & charCodeMask;
    // Shift-Command-Up and Down move the block.
    if ((event.modifiers & cmdKey) && (event.modifiers & shiftKey) && (key == 0x1E || key == 0x1F)) {
        if (editor->mOnMove) editor->mOnMove(editor->mBlocks[index].id, key == 0x1E);
        return true;
    }
    if (!te || (event.modifiers & cmdKey)) return false;
    SetPort(editor->mWindow);
    short start = (*te)->selStart, end = (*te)->selEnd;
    short length = (*te)->teLength;
    const char kEnter = 0x03, kBackspace = 0x08, kReturn = 0x0D;
    const char kLeft = 0x1C, kRight = 0x1D, kUp = 0x1E, kDown = 0x1F;
    auto neighbour = [editor](int from, int step) {
        for (int i = from + step; i >= 0 && i < int(editor->mBlocks.size()); i += step) {
            if (editor->mBlocks[i].editable && editor->mLaid[i].te) return i;
        }
        return -1;
    };
    auto moveTo = [editor](int to, bool atEnd) {
        short offset = atEnd ? (*editor->mLaid[to].te)->teLength : 0;
        editor->focus(editor->mBlocks[to].id, offset);
    };

    if (key == kReturn || key == kEnter) {
        if (start != end) TEDelete(te);
        std::string text = editor->teText(te);
        short at = (*te)->selStart;
        if (editor->mOnReturn) editor->mOnReturn(editor->mBlocks[index].id, text.substr(0, at), text.substr(at));
        return true;
    }
    if (key == kBackspace && start == 0 && end == 0) {
        if (index > 0 && editor->mOnJoin) editor->mOnJoin(editor->mBlocks[index].id);
        return true;
    }
    if (start == end) {
        short lines = (*te)->nLines;
        bool firstLine = lines <= 1 || start < (*te)->lineStarts[1];
        bool lastLine = lines <= 1 || start >= (*te)->lineStarts[lines - 1];
        int to = -1;
        bool atEnd = false;
        if ((key == kLeft && start == 0) || (key == kUp && firstLine)) { to = neighbour(index, -1); atEnd = true; }
        else if ((key == kRight && start == length) || (key == kDown && lastLine)) to = neighbour(index, 1);
        if (to >= 0) {
            moveTo(to, atEnd);
            return true;
        }
        if ((key == kUp && firstLine) || (key == kDown && lastLine)) return true;
    }
    // TextEdit would put Escape, Tab and the like in the text.
    unsigned char code = static_cast<unsigned char>(key);
    if (code < 0x20 && key != kBackspace && !(key >= kLeft && key <= kDown)) return true;

    TEKey(key, te);
    if (key < kLeft || key > kDown) editor->textChanged(index);
    editor->showCaret();
    return true;
}

void BlockEditorView::idleTick() {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0 || !editor->mWindow) return;
    TEHandle te = editor->mLaid[editor->mActive].te;
    if (!te) return;
    SetPort(editor->mWindow);
    TEIdle(te);
}

void BlockEditorView::windowActivated(WindowPtr window) {
    BlockEditorView* editor = sActive;
    if (editor && editor->mWindow == window && editor->mActive >= 0 && editor->mLaid[editor->mActive].te) {
        SetPort(window);
        TEActivate(editor->mLaid[editor->mActive].te);
    }
}

void BlockEditorView::windowDeactivated(WindowPtr window) {
    BlockEditorView* editor = sActive;
    if (editor && editor->mWindow == window && editor->mActive >= 0 && editor->mLaid[editor->mActive].te) {
        SetPort(window);
        TEDeactivate(editor->mLaid[editor->mActive].te);
    }
}

void BlockEditorView::deactivateAll() {
    if (sActive) sActive->deactivate();
}

bool BlockEditorView::hasActiveEditor() { return sActive != nullptr; }

// MARK: - Edit menu

void BlockEditorView::doCut() {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0) return;
    TEHandle te = editor->mLaid[editor->mActive].te;
    if (!te) return;
    SetPort(editor->mWindow);
    TECut(te);
    ZeroScrap();
    TEToScrap();
    editor->textChanged(editor->mActive);
}

void BlockEditorView::doCopy() {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0 || !editor->mLaid[editor->mActive].te) return;
    TECopy(editor->mLaid[editor->mActive].te);
    ZeroScrap();
    TEToScrap();
}

void BlockEditorView::doPaste() {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0) return;
    TEHandle te = editor->mLaid[editor->mActive].te;
    if (!te) return;
    SetPort(editor->mWindow);
    TEFromScrap();
    TEPaste(te);
    // A paste with returns in it is one block's text for now.
    editor->textChanged(editor->mActive);
    editor->showCaret();
}

// Edit › Clear: the selection goes, without touching the Clipboard.
void BlockEditorView::doClear() {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0) return;
    TEHandle te = editor->mLaid[editor->mActive].te;
    if (!te) return;
    SetPort(editor->mWindow);
    TEDelete(te);
    editor->textChanged(editor->mActive);
}

void BlockEditorView::doSelectAll() {
    BlockEditorView* editor = sActive;
    if (!editor || editor->mActive < 0 || !editor->mLaid[editor->mActive].te) return;
    SetPort(editor->mWindow);
    TESetSelect(0, 32767, editor->mLaid[editor->mActive].te);
}

}  // namespace ClassicUI
