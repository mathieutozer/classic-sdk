/*
 * ClassicEmojiHost.cpp - ClassicEmoji.h for the native preview
 *
 * The Classic Emoji extension is a Mac's; the preview hasn't got it, so apps
 * fall back to what they show without it, as on a Mac that hasn't.
 */

#include "ClassicEmoji.h"

namespace ClassicEmoji {

bool isAvailable() { return false; }
short resourceFile() { return -1; }
short iconID(const std::string&) { return 0; }
bool plot(const std::string&, const Rect&) { return false; }

}  // namespace ClassicEmoji
