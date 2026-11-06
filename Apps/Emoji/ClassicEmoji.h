#pragma once

/*
 * ClassicEmoji - emoji as 16x16 colour icons, from the Classic Emoji
 * extension.
 *
 * The extension is a resource file named "Classic Emoji" holding an icon
 * family (ics8 and ics#) for each of Noto Emoji's 1,700 emoji. Install it
 * once, in the Extensions folder; every app linking ClassicSDK::Emoji then
 * shares it. A copy in the app's own folder works too, for trying it out.
 * Without it, lookups return 0 and nothing is drawn.
 *
 *   short id = ClassicEmoji::iconID("📝");
 *   if (id) ClassicEmoji::plot("📝", rect);
 */

#include <string>

#include <Quickdraw.h>

namespace ClassicEmoji {

// Whether the Classic Emoji file was found.
bool isAvailable();

// The open Classic Emoji resource file, or 0. Make it current (UseResFile)
// to draw its icons with the Icon Utilities, e.g. PlotIconID.
short resourceFile();

// The resource ID of the icon family for a UTF-8 emoji, or 0. Variation
// selectors and skin tones are ignored; a sequence the set doesn't have
// falls back to its first emoji.
short iconID(const std::string& utf8);

// Draws the emoji's 16x16 icon in rect. Returns false if there is none.
bool plot(const std::string& utf8, const Rect& rect);

}  // namespace ClassicEmoji
