/*
 * TextEditStandIn.cpp - TextEdit for the native preview
 *
 * Enough of the Mac's TextEdit for the SDK's text views and the apps' own
 * TextEdit code to run in the preview as they do on a Mac: a TERec whose
 * fields they read, line breaks as TECalText makes them, drawing, the caret
 * and the selection, keys, clicks (with drag-selection and double-click word
 * selection, as the mouse is tracked), cut, copy and paste through the
 * scrap, and scrolling. Single-style text in the port's font, as TENew
 * takes it; no styled TextEdit.
 */

#include <Quickdraw.h>
#include <TextEdit.h>
#include <Events.h>
#include <Memory.h>
#include <Scrap.h>

#include "FrameBuffer.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <algorithm>
#include <utility>

#undef TEGetPoint  // ToolboxCompat.h's Point wrapper; the LONGINT one is defined here

namespace {

constexpr int kMaxLines = 16000;      // TERec's lineStarts, as allocated
constexpr long kCaretTicks = 32;      // the caret's blink, as the General Controls default
constexpr long kDoubleClickTicks = 30;

std::string gTEScrap;  // TextEdit's private scrap (TECut, TECopy, TEPaste)

TEPtr rec(TEHandle te) { return te ? *te : nullptr; }
char* chars(TEPtr t) { return t->hText ? reinterpret_cast<char*>(*t->hText) : nullptr; }

// Draws and measures in the record's font, and puts the port's back after.
struct InFont {
  INTEGER font, size;
  Style face;
  explicit InFont(TEPtr t) {
    GrafPtr port;
    GetPort(&port);
    auto& s = QDRaster::state();
    font = s.textFont;
    size = s.textSize;
    face = s.textFace;
    TextFont(t->txFont);
    TextSize(t->txSize);
    TextFace(t->txFace);
  }
  ~InFont() {
    TextFont(font);
    TextSize(size);
    TextFace(face);
  }
};

short charWidth(const char* text, long at) { return TextWidth(const_cast<char*>(text), at, 1); }

void setLength(TEPtr t, long length) {
  SetHandleSize(t->hText, length);
  t->teLength = static_cast<INTEGER>(length);
}

void recalc(TEHandle te) {
  TEPtr t = rec(te);
  InFont inFont(t);
  const char* text = chars(t);
  long length = t->teLength;
  short width = t->destRect.right - t->destRect.left;
  int line = 0;
  t->lineStarts[0] = 0;
  long at = 0;
  while (at < length && line < kMaxLines) {
    long start = at, lastBreak = -1, end = at;
    short x = 0;
    while (end < length) {
      char c = text[end];
      if (c == '\r') {
        ++end;  // the return belongs to the line it ends
        break;
      }
      short w = charWidth(text, end);
      // Spaces may hang past the edge; anything else wraps there.
      if (t->crOnly >= 0 && c != ' ' && x + w > width) {
        if (lastBreak > start) end = lastBreak;
        else if (end == start) ++end;  // a line holds at least a character
        break;
      }
      x += w;
      if (c == ' ') lastBreak = end + 1;
      ++end;
    }
    t->lineStarts[++line] = static_cast<INTEGER>(end);
    at = end;
  }
  t->nLines = static_cast<INTEGER>(line);
  t->lineStarts[line] = static_cast<INTEGER>(length);
}

// The line an offset is on, counting the empty one after a final return.
int lineOf(TEPtr t, long offset) {
  if (t->nLines == 0) return 0;
  if (offset >= t->teLength) {
    const char* text = chars(t);
    if (t->teLength > 0 && text[t->teLength - 1] == '\r') return t->nLines;
    return t->nLines - 1;
  }
  int line = 0;
  while (line + 1 < t->nLines && t->lineStarts[line + 1] <= offset) ++line;
  return line;
}

// Where a line's text starts: a pixel in from the destination rectangle,
// where the Mac's TextEdit draws it (measured against the emulator).
short lineLeft(TEPtr t) { return t->destRect.left + 1; }

short xAt(TEPtr t, int line, long offset) {
  InFont inFont(t);
  long start = line < t->nLines ? t->lineStarts[line] : t->teLength;
  if (offset <= start) return lineLeft(t);
  return lineLeft(t) + TextWidth(chars(t), start, static_cast<INTEGER>(offset - start));
}

void changed() { QDRaster::noteOffscreenDrawing(); }

void showCaretNow(TEPtr t) {
  t->caretState = 0xFF;  // visible
  t->caretTime = TickCount();
}

// Scrolls the text so the selection is in view, when auto-view is on.
void selView(TEHandle te) {
  TEPtr t = rec(te);
  if (!(t->clikStuff & 1)) return;  // TEAutoView's flag, kept here
  int line = lineOf(t, t->selStart);
  short top = t->destRect.top + line * t->lineHeight;
  short bottom = top + t->lineHeight;
  short dv = 0;
  if (top < t->viewRect.top) dv = t->viewRect.top - top;
  else if (bottom > t->viewRect.bottom) dv = t->viewRect.bottom - bottom;
  if (dv) OffsetRect(&t->destRect, 0, dv);
}

void replaceSelection(TEHandle te, const char* text, long count) {
  TEPtr t = rec(te);
  long start = t->selStart, end = t->selEnd;
  long length = t->teLength;
  long newLength = length - (end - start) + count;
  if (newLength > 32767) return;
  std::string all(chars(t) ? chars(t) : "", length);
  all.replace(start, end - start, text, count);
  setLength(t, newLength);
  if (newLength) std::memcpy(*t->hText, all.data(), newLength);
  t->selStart = t->selEnd = static_cast<INTEGER>(start + count);
  recalc(te);
  showCaretNow(t);
  selView(te);
  changed();
}

Rect intersect(const Rect& a, const Rect& b) {
  Rect r = {std::max(a.top, b.top), std::max(a.left, b.left), std::min(a.bottom, b.bottom), std::min(a.right, b.right)};
  if (r.bottom < r.top) r.bottom = r.top;
  if (r.right < r.left) r.right = r.left;
  return r;
}

bool isWordChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
         static_cast<unsigned char>(c) >= 0x80;
}

}  // namespace

namespace QDRaster {
// The desk scrap: one item per type, as the Scrap Manager keeps them.
std::string& deskScrapText();
}  // namespace QDRaster

void TEInit() {}

TEHandle TENew(const Rect* dest, const Rect* view) {
  size_t size = sizeof(TERec) + kMaxLines * sizeof(INTEGER);
  TEPtr t = static_cast<TEPtr>(std::calloc(1, size));
  if (!t) return nullptr;
  if (dest) t->destRect = *dest;
  if (view) t->viewRect = *view;
  t->hText = NewHandle(1);
  setLength(t, 0);
  auto& s = QDRaster::state();
  t->txFont = s.textFont;
  t->txSize = s.textSize;
  t->txFace = s.textFace;
  t->txMode = srcOr;
  FontInfo info;
  GetFontInfo(&info);
  t->fontAscent = info.ascent;
  t->lineHeight = info.ascent + info.descent + info.leading;
  GetPort(&t->inPort);
  auto* handle = static_cast<TEPtr*>(std::malloc(sizeof(TEPtr)));
  *handle = t;
  recalc(handle);
  return handle;
}

void TEDispose(TEHandle te) {
  if (!te) return;
  if ((*te)->hText) DisposeHandle((*te)->hText);
  std::free(*te);
  std::free(te);
}

CharsHandle TEGetText(TEHandle te) { return te ? reinterpret_cast<CharsHandle>((*te)->hText) : nullptr; }

void TESetText(Ptr text, LONGINT length, TEHandle te) {
  if (!te || length < 0 || length > 32767) return;
  TEPtr t = rec(te);
  setLength(t, length);
  if (length && text) std::memcpy(*t->hText, text, length);
  t->selStart = t->selEnd = static_cast<INTEGER>(length);
  recalc(te);
  changed();
}

void TECalText(TEHandle te) {
  if (te) recalc(te);
}

void TEUpdate(const Rect* area, TEHandle te) {
  if (!te) return;
  TEPtr t = rec(te);
  InFont inFont(t);
  RgnHandle saved = NewRgn();
  GetClip(saved);
  Rect clip = t->viewRect;
  if (area) clip = intersect(clip, *area);
  clip = intersect(clip, (**saved).rgnBBox);
  ClipRect(&clip);
  const char* text = chars(t);
  bool selection = t->active && t->selStart != t->selEnd;
  Rect hilites[64];
  int hiliteCount = 0;
  int lines = t->nLines;
  if (t->teLength > 0 && text[t->teLength - 1] == '\r') ++lines;  // the empty last line
  for (int line = 0; line < lines; ++line) {
    short top = t->destRect.top + line * t->lineHeight;
    if (top >= clip.bottom) break;
    if (top + t->lineHeight <= clip.top) continue;
    long start = line < t->nLines ? t->lineStarts[line] : t->teLength;
    long end = line < t->nLines ? t->lineStarts[line + 1] : t->teLength;
    if (selection && t->selEnd > start && t->selStart < end + (line == lines - 1 ? 1 : 0)) {
      // The highlight runs to the right edge where it goes on to the next line.
      long from = t->selStart > start ? t->selStart : start;
      long to = t->selEnd < end ? t->selEnd : end;
      Rect hilite = {top, xAt(t, line, from), static_cast<short>(top + t->lineHeight), xAt(t, line, to)};
      if (t->selEnd > end || (end > start && text[end - 1] == '\r' && t->selEnd >= end)) hilite.right = t->destRect.right;
      hilites[hiliteCount++ % 64] = hilite;
    }
    long drawn = end;
    while (drawn > start && text[drawn - 1] == '\r') --drawn;
    if (drawn > start) {
      MoveTo(lineLeft(t), top + t->fontAscent);
      DrawText(const_cast<char*>(text), static_cast<INTEGER>(start), static_cast<INTEGER>(drawn - start));
    }
  }
  // The selection, inverted over the text as this Mac highlights it (its
  // highlight colour is black and white).
  for (int i = 0; i < hiliteCount && i < 64; ++i) InvertRect(&hilites[i]);
  if (t->active && t->selStart == t->selEnd && t->caretState) {
    int line = lineOf(t, t->selStart);
    short top = t->destRect.top + line * t->lineHeight;
    short x = xAt(t, line, t->selStart) - 1;
    MoveTo(x, top);
    LineTo(x, top + t->lineHeight - 1);
  }
  SetClip(saved);
  DisposeRgn(saved);
}

void TESetSelect(LONGINT start, LONGINT end, TEHandle te) {
  if (!te) return;
  TEPtr t = rec(te);
  if (start < 0) start = 0;
  if (end < 0) end = 0;
  if (start > t->teLength) start = t->teLength;
  if (end > t->teLength) end = t->teLength;
  if (start > end) std::swap(start, end);
  t->selStart = static_cast<INTEGER>(start);
  t->selEnd = static_cast<INTEGER>(end);
  showCaretNow(t);
  changed();
}

void TEActivate(TEHandle te) {
  if (!te) return;
  (*te)->active = 1;
  showCaretNow(*te);
  changed();
}

void TEDeactivate(TEHandle te) {
  if (!te) return;
  (*te)->active = 0;
  changed();
}

void TEIdle(TEHandle te) {
  if (!te) return;
  TEPtr t = rec(te);
  if (!t->active || t->selStart != t->selEnd) return;
  if (static_cast<long>(TickCount()) - t->caretTime >= kCaretTicks) {
    t->caretState = t->caretState ? 0 : 0xFF;
    t->caretTime = TickCount();
    changed();
  }
}

void TEDelete(TEHandle te) {
  if (!te || (*te)->selStart == (*te)->selEnd) return;
  replaceSelection(te, "", 0);
}

void TEInsert(Ptr text, LONGINT length, TEHandle te) {
  if (!te || !text || length <= 0) return;
  TEPtr t = rec(te);
  INTEGER start = t->selStart, end = t->selEnd;
  t->selEnd = t->selStart;
  replaceSelection(te, text, length);
  // The text goes in before the selection, which stays on what it was.
  t->selStart = static_cast<INTEGER>(start + length);
  t->selEnd = static_cast<INTEGER>(end + length);
}

void TEKey(CharParameter key, TEHandle te) {
  if (!te) return;
  TEPtr t = rec(te);
  unsigned char c = static_cast<unsigned char>(key);
  switch (c) {
    case 0x08:  // delete: the selection, or the character before
      if (t->selStart == t->selEnd && t->selStart > 0) --t->selStart;
      if (t->selStart != t->selEnd) replaceSelection(te, "", 0);
      return;
    case 0x7F:  // forward delete
      if (t->selStart == t->selEnd && t->selEnd < t->teLength) ++t->selEnd;
      if (t->selStart != t->selEnd) replaceSelection(te, "", 0);
      return;
    case 0x1C:  // left
      if (t->selStart != t->selEnd) t->selEnd = t->selStart;
      else if (t->selStart > 0) t->selStart = t->selEnd = t->selStart - 1;
      break;
    case 0x1D:  // right
      if (t->selStart != t->selEnd) t->selStart = t->selEnd;
      else if (t->selEnd < t->teLength) t->selStart = t->selEnd = t->selEnd + 1;
      break;
    case 0x1E:    // up
    case 0x1F: {  // down
      int line = lineOf(t, t->selStart) + (c == 0x1E ? -1 : 1);
      if (line < 0) {
        t->selStart = t->selEnd = 0;
      } else {
        Point pt;
        pt.h = xAt(t, lineOf(t, t->selStart), t->selStart);
        pt.v = t->destRect.top + line * t->lineHeight + 1;
        INTEGER offset = TEGetOffset(pt, te);
        t->selStart = t->selEnd = offset;
      }
      break;
    }
    default: {
      char ch = static_cast<char>(c);
      replaceSelection(te, &ch, 1);
      return;
    }
  }
  showCaretNow(t);
  selView(te);
  changed();
}

INTEGER TEGetOffset(Point pt, TEHandle te) {
  if (!te) return 0;
  TEPtr t = rec(te);
  if (t->nLines == 0) return 0;
  const char* text = chars(t);
  int line = (pt.v - t->destRect.top) / (t->lineHeight > 0 ? t->lineHeight : 1);
  if (pt.v < t->destRect.top) line = 0;
  if (line >= t->nLines) {
    if (text[t->teLength - 1] == '\r') return t->teLength;  // the empty last line
    line = t->nLines - 1;
  }
  InFont inFont(t);
  long start = t->lineStarts[line], end = t->lineStarts[line + 1];
  short x = lineLeft(t);
  for (long at = start; at < end; ++at) {
    if (text[at] == '\r') return static_cast<INTEGER>(at);
    short w = charWidth(text, at);
    if (pt.h < x + w / 2) return static_cast<INTEGER>(at);
    x += w;
  }
  return static_cast<INTEGER>(end);
}

LONGINT TEGetPoint(INTEGER offset, TEHandle te) {
  if (!te) return 0;
  TEPtr t = rec(te);
  int line = lineOf(t, offset);
  short h = xAt(t, line, offset);
  short v = t->destRect.top + (line + 1) * t->lineHeight;  // the line's bottom
  return (static_cast<LONGINT>(static_cast<unsigned short>(v)) << 16) | static_cast<unsigned short>(h);
}

void TEClick(Point pt, Boolean extend, TEHandle te) {
  if (!te) return;
  TEPtr t = rec(te);
  INTEGER offset = TEGetOffset(pt, te);
  long now = TickCount();
  bool doubleClick = !extend && now - t->clickTime <= kDoubleClickTicks && offset == t->clickLoc;
  t->clickTime = now;
  t->clickLoc = offset;
  INTEGER anchorStart = offset, anchorEnd = offset;
  if (extend) {
    anchorStart = anchorEnd = (offset < t->selStart) ? t->selEnd : t->selStart;
  } else if (doubleClick) {
    const char* text = chars(t);
    while (anchorStart > 0 && isWordChar(text[anchorStart - 1])) --anchorStart;
    while (anchorEnd < t->teLength && isWordChar(text[anchorEnd])) ++anchorEnd;
  }
  auto select = [&](INTEGER at) {
    INTEGER start = at < anchorStart ? at : anchorStart;
    INTEGER end = at > anchorEnd ? at : anchorEnd;
    if (start != t->selStart || end != t->selEnd) {
      t->selStart = start;
      t->selEnd = end;
      showCaretNow(t);
      changed();
    }
  };
  select(offset);
  // Follows the mouse while the button is down, as TextEdit does.
  while (StillDown()) {
    Point mouse;
    GetMouse(&mouse);
    select(TEGetOffset(mouse, te));
  }
}

void TECopy(TEHandle te) {
  if (!te) return;
  TEPtr t = rec(te);
  gTEScrap.assign(chars(t) + t->selStart, t->selEnd - t->selStart);
}

void TECut(TEHandle te) {
  TECopy(te);
  TEDelete(te);
}

void TEPaste(TEHandle te) {
  if (!te) return;
  replaceSelection(te, gTEScrap.data(), static_cast<long>(gTEScrap.size()));
}

void TEScroll(INTEGER dh, INTEGER dv, TEHandle te) {
  if (!te) return;
  OffsetRect(&(*te)->destRect, dh, dv);
  changed();
}

void TEAutoView(Boolean on, TEHandle te) {
  if (!te) return;
  if (on) (*te)->clikStuff |= 1;
  else (*te)->clikStuff &= ~1;
}

void TESelView(TEHandle te) {
  if (te) selView(te);
}

// The desk scrap's text and TextEdit's private scrap pass between them.
OSErr TEFromScrap() {
  gTEScrap = QDRaster::deskScrapText();
  return noErr;
}

OSErr TEToScrap() {
  QDRaster::deskScrapText() = gTEScrap;
  return noErr;
}
