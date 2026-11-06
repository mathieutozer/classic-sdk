/*
 * PreferencesHost.cpp - Preferences.h for the native preview
 *
 * The same calls as on the Mac, kept on this one: an app's settings and its
 * files ("Cache", say) in ~/Library/Application Support/Code Beige/Preview/<app>/,
 * the settings one per line as key, tab, value.
 */

#include "Preferences.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <sys/stat.h>

namespace Preferences {
namespace {

std::string gFolder;
std::map<std::string, std::string> gValues;

std::string escaped(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

std::string unescaped(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] != '\\' || i + 1 == text.size()) {
            out += text[i];
            continue;
        }
        char c = text[++i];
        out += c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c;
    }
    return out;
}

void makeFolders(const std::string& path) {
    for (size_t at = 1; at <= path.size(); at++) {
        if (at == path.size() || path[at] == '/') mkdir(path.substr(0, at).c_str(), 0755);
    }
}

void save() {
    if (gFolder.empty()) return;
    std::ofstream out(gFolder + "/Prefs", std::ios::trunc);
    for (const auto& entry : gValues) out << escaped(entry.first) << '\t' << escaped(entry.second) << '\n';
}

}  // namespace

void open(const std::string& appName) {
    const char* home = std::getenv("HOME");
    gFolder = std::string(home ? home : "/tmp") + "/Library/Application Support/Code Beige/Preview/" + appName;
    makeFolders(gFolder);
    gValues.clear();
    std::ifstream in(gFolder + "/Prefs");
    std::string line;
    while (std::getline(in, line)) {
        size_t tab = line.find('\t');
        if (tab != std::string::npos) gValues[unescaped(line.substr(0, tab))] = unescaped(line.substr(tab + 1));
    }
}

std::string get(const std::string& key, const std::string& fallback) {
    auto it = gValues.find(key);
    return it == gValues.end() ? fallback : it->second;
}

bool has(const std::string& key) { return gValues.count(key) > 0; }

void set(const std::string& key, const std::string& value) {
    gValues[key] = value;
    save();
}

void remove(const std::string& key) {
    gValues.erase(key);
    save();
}

std::string readFile(const std::string& suffix, long limit) {
    if (gFolder.empty()) return "";
    std::ifstream in(gFolder + "/" + suffix, std::ios::binary);
    if (!in) return "";
    std::ostringstream text;
    text << in.rdbuf();
    std::string data = text.str();
    return long(data.size()) > limit ? "" : data;
}

bool writeFile(const std::string& suffix, const std::string& data, OSType, OSType) {
    if (gFolder.empty()) return false;
    std::ofstream out(gFolder + "/" + suffix, std::ios::binary | std::ios::trunc);
    out << data;
    return bool(out);
}

}  // namespace Preferences
