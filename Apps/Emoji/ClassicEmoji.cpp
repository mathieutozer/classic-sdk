#include "ClassicEmoji.h"
#include "SerialDebug.h"

#include <Folders.h>
#include <Icons.h>
#include <Resources.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ClassicEmoji {
namespace {

// The extension's icons start at this ID, in the order of its 'EMJI' index.
const short kFirstID = 1000;

// A name's place in the index, and its icon.
struct Entry {
  long start;
  short id;
};

struct EmojiSet {
  bool searched = false;
  short file = 0;
  // The 'EMJI' index itself, searched in place and unlocked between
  // lookups: a map of its 1,700 names took about 100 KB of a small heap.
  Handle index = nullptr;
  std::vector<Entry> entries;  // by name
};

EmojiSet& shared() {
  static EmojiSet set;
  return set;
}

short open(short vRefNum, long dirID) {
  static const unsigned char kName[] = "\pClassic Emoji";
  short file = HOpenResFile(vRefNum, dirID, kName, fsRdPerm);
  return file > 0 ? file : 0;
}

// Extensions, then the System Folder, then the app's own folder.
short findFile() {
  short vRefNum;
  long dirID;
  if (FindFolder(kOnSystemDisk, kExtensionFolderType, false, &vRefNum, &dirID) == noErr) {
    if (short file = open(vRefNum, dirID)) return file;
  }
  if (FindFolder(kOnSystemDisk, kSystemFolderType, false, &vRefNum, &dirID) == noErr) {
    if (short file = open(vRefNum, dirID)) return file;
  }
  return open(0, 0);
}

long lineEnd(const char* text, long size, long start) {
  while (start < size && text[start] != '\n') ++start;
  return start;
}

int compare(const char* a, long aLength, const char* b, long bLength) {
  int result = std::memcmp(a, b, size_t(std::min(aLength, bLength)));
  if (result) return result;
  return aLength < bLength ? -1 : aLength > bLength ? 1 : 0;
}

void load(EmojiSet& set) {
  set.searched = true;
  short current = CurResFile();
  set.file = findFile();
  if (!set.file) {
    DEBUG_LOG("ClassicEmoji: no Classic Emoji file in Extensions, the System Folder or the app's folder");
    UseResFile(current);
    return;
  }
  UseResFile(set.file);
  Handle index = Get1Resource('EMJI', 128);
  if (index) {
    DetachResource(index);
    HLock(index);
    const char* text = *index;
    long size = GetHandleSize(index);
    size_t count = size_t(std::count(text, text + size, '\n'));
    set.entries.reserve(count);
    short id = kFirstID;
    long start = 0;
    for (long i = 0; i < size; ++i) {
      if (text[i] == '\n') {
        set.entries.push_back(Entry{start, id++});
        start = i + 1;
      }
    }
    std::sort(set.entries.begin(), set.entries.end(), [text, size](const Entry& a, const Entry& b) {
      return compare(text + a.start, lineEnd(text, size, a.start) - a.start, text + b.start,
                     lineEnd(text, size, b.start) - b.start) < 0;
    });
    HUnlock(index);
    set.index = index;
  }
  DEBUG_LOG("ClassicEmoji: %lu emoji in file %d", (unsigned long)set.entries.size(), set.file);
  UseResFile(current);
}

EmojiSet& loaded() {
  EmojiSet& set = shared();
  if (!set.searched) load(set);
  return set;
}

// UTF-8 to the set's names: lowercase hex code points joined with "-",
// at least four digits, without variation selectors or skin tones.
std::vector<std::string> codePoints(const std::string& utf8) {
  std::vector<std::string> points;
  size_t i = 0;
  while (i < utf8.size()) {
    unsigned char c = static_cast<unsigned char>(utf8[i]);
    unsigned long cp;
    int extra;
    if (c < 0x80) { cp = c; extra = 0; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
    else { ++i; continue; }
    ++i;
    for (int k = 0; k < extra && i < utf8.size(); ++k, ++i) {
      cp = (cp << 6) | (static_cast<unsigned char>(utf8[i]) & 0x3F);
    }
    if (cp == 0xFE0F || (cp >= 0x1F3FB && cp <= 0x1F3FF)) continue;
    char hex[12];
    std::snprintf(hex, sizeof hex, "%04lx", cp);
    points.push_back(hex);
  }
  return points;
}

// The icon for a name, or 0.
short find(const EmojiSet& set, const std::string& name) {
  if (!set.index) return 0;
  HLock(set.index);
  const char* text = *set.index;
  long size = GetHandleSize(set.index);
  auto it = std::lower_bound(set.entries.begin(), set.entries.end(), name, [text, size](const Entry& e, const std::string& n) {
    return compare(text + e.start, lineEnd(text, size, e.start) - e.start, n.data(), long(n.size())) < 0;
  });
  short id = 0;
  if (it != set.entries.end() &&
      compare(text + it->start, lineEnd(text, size, it->start) - it->start, name.data(), long(name.size())) == 0)
    id = it->id;
  HUnlock(set.index);
  return id;
}

}  // namespace

bool isAvailable() { return loaded().file != 0; }

short resourceFile() { return loaded().file; }

short iconID(const std::string& utf8) {
  EmojiSet& set = loaded();
  if (!set.file) return 0;
  std::vector<std::string> points = codePoints(utf8);
  if (points.empty()) return 0;
  std::string name;
  for (size_t i = 0; i < points.size(); ++i) {
    if (i) name += "-";
    name += points[i];
  }
  short id = find(set, name);
  if (!id) id = find(set, points[0]);
  if (!id) DEBUG_LOG("ClassicEmoji: no icon for %s", name.c_str());
  return id;
}

bool plot(const std::string& utf8, const Rect& rect) {
  short id = iconID(utf8);
  if (!id) return false;
  short current = CurResFile();
  UseResFile(resourceFile());
  OSErr err = PlotIconID(&rect, kAlignAbsoluteCenter, kTransformNone, id);
  UseResFile(current);
  return err == noErr;
}

}  // namespace ClassicEmoji
