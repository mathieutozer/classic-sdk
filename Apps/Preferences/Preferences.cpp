#include "Preferences.h"

#include <Files.h>
#include <Folders.h>

#include <map>

namespace Preferences {
namespace {

struct Store {
    bool opened = false;
    bool hasFolder = false;
    short vRefNum = 0;
    long dirID = 0;
    std::string appName;
    unsigned char fileName[64] = {0};
    std::map<std::string, std::string> values;
};

Store& store() {
    static Store shared;
    return shared;
}

void parse(const std::string& text, std::map<std::string, std::string>& values) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find_first_of("\r\n", start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        size_t equals = line.find('=');
        if (equals != std::string::npos && equals > 0) values[line.substr(0, equals)] = line.substr(equals + 1);
        start = end + 1;
    }
}

// "<app name> <suffix>" as a Pascal string, at most 31 characters.
void fileNameFor(const std::string& suffix, unsigned char* out) {
    std::string name = store().appName.substr(0, 30 - suffix.size()) + " " + suffix;
    out[0] = static_cast<unsigned char>(name.size());
    for (size_t i = 0; i < name.size(); ++i) out[i + 1] = static_cast<unsigned char>(name[i]);
}

bool writeData(const unsigned char* fileName, const std::string& data, OSType creator, OSType type) {
    Store& s = store();
    if (!s.hasFolder) return false;
    HCreate(s.vRefNum, s.dirID, fileName, creator, type);
    short refNum = 0;
    if (HOpenDF(s.vRefNum, s.dirID, fileName, fsRdWrPerm, &refNum) != noErr) return false;
    long count = static_cast<long>(data.size());
    OSErr err = FSWrite(refNum, &count, data.data());
    SetEOF(refNum, count);
    FSClose(refNum);
    FlushVol(nullptr, s.vRefNum);
    return err == noErr && count == static_cast<long>(data.size());
}

bool readData(const unsigned char* fileName, std::string& data, long limit) {
    Store& s = store();
    if (!s.hasFolder) return false;
    short refNum = 0;
    if (HOpenDF(s.vRefNum, s.dirID, fileName, fsRdPerm, &refNum) != noErr) return false;
    long size = 0;
    GetEOF(refNum, &size);
    bool ok = false;
    if (size > 0 && size <= limit) {
        data.assign(static_cast<size_t>(size), '\0');
        long count = size;
        OSErr err = FSRead(refNum, &count, &data[0]);
        data.resize(static_cast<size_t>(count));
        ok = (err == noErr || err == eofErr) && count > 0;
    }
    FSClose(refNum);
    return ok;
}

void save() {
    Store& s = store();
    if (!s.opened) return;
    std::string text;
    for (const auto& entry : s.values) text += entry.first + "=" + entry.second + "\r";
    // 'TEXT' by 'ttxt', so SimpleText opens it.
    writeData(s.fileName, text, 'ttxt', 'TEXT');
}

}  // namespace

void open(const std::string& appName) {
    Store& s = store();
    if (s.opened) return;
    s.opened = true;
    s.appName = appName;
    fileNameFor("Prefs", s.fileName);
    // No Preferences folder: settings last for this run only.
    s.hasFolder = FindFolder(kOnSystemDisk, kPreferencesFolderType, true, &s.vRefNum, &s.dirID) == noErr;
    std::string text;
    if (readData(s.fileName, text, 32767)) parse(text, s.values);
}

std::string readFile(const std::string& suffix, long limit) {
    unsigned char fileName[64];
    fileNameFor(suffix, fileName);
    std::string data;
    if (!readData(fileName, data, limit)) data.clear();
    return data;
}

bool writeFile(const std::string& suffix, const std::string& data, OSType creator, OSType type) {
    unsigned char fileName[64];
    fileNameFor(suffix, fileName);
    return writeData(fileName, data, creator, type);
}

std::string get(const std::string& key, const std::string& fallback) {
    auto it = store().values.find(key);
    return it == store().values.end() ? fallback : it->second;
}

bool has(const std::string& key) { return store().values.count(key) > 0; }

void set(const std::string& key, const std::string& value) {
    if (value.empty()) {
        remove(key);
        return;
    }
    std::string clean = value;
    for (char& c : clean)
        if (c == '\r' || c == '\n') c = ' ';
    store().values[key] = clean;
    save();
}

void remove(const std::string& key) {
    if (store().values.erase(key)) save();
}

}  // namespace Preferences
