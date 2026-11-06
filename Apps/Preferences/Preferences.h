#pragma once

/*
 * Preferences - an app's settings, in a file in the Preferences folder.
 *
 * A small key/value store, read once and written on every change, so a
 * crash never loses a setting. The file is "<app name> Prefs" in the System
 * Folder's Preferences folder, as Mac apps keep theirs, in plain text: a
 * line per setting, "key=value". Keys and values are Mac OS Roman, values
 * without line breaks. Fine for tokens, server addresses and window
 * positions; not for anything large.
 *
 *   Preferences::open("Notion SE");
 *   std::string token = Preferences::get("notionToken");
 *   Preferences::set("notionToken", token);
 *
 * Link ClassicSDK::Preferences: add "Preferences" to the document's
 * "libraries".
 */

#include <MacTypes.h>

#include <string>

namespace Preferences {

// Reads "<appName> Prefs". Call once at launch; later calls do nothing.
void open(const std::string& appName);

std::string get(const std::string& key, const std::string& fallback = "");
bool has(const std::string& key);

// Changes a setting and saves the file. An empty value removes it.
void set(const std::string& key, const std::string& value);
void remove(const std::string& key);

// The app's other files in the Preferences folder, "<app name> <suffix>",
// such as a cache: Preferences::writeFile("Cache", cache.toJSON()). Read
// returns "" when there's no such file, or it's over limit bytes.
std::string readFile(const std::string& suffix, long limit = 1024L * 1024L);
bool writeFile(const std::string& suffix, const std::string& data,
               OSType creator = 'ttxt', OSType type = 'TEXT');

}  // namespace Preferences
