/*
 * LinkFiles - the Mac's disks and folders, for Code Beige to look through and
 * tidy: list, make folders, rename, move, copy, put in the Trash and read.
 * Items are named by full path, "Macintosh HD:System Folder:Extensions",
 * as Mac OS writes them. See PROTOCOL.md (version 12).
 *
 * Nothing here deletes: the Trash is as far as an item goes, and emptying it
 * is left to whoever uses the Mac. The System Folder, this app and its
 * Beige Builds folder can't be renamed, moved or put in the Trash.
 */

#include "LinkHost.h"
#include "Checksum.h"

#include <Folders.h>
#include <Memory.h>
#include <TextUtils.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

const uint16_t kHasBeenInited = 0x0100;
const unsigned char kDirectoryBit = 0x10;
const unsigned char kLockedBit = 0x01;
// The parent ID of a disk's root folder.
const long kRootParentID = 1;
// Copies go through a buffer this big; folders nest at most this deep.
const long kCopyChunk = 16 * 1024;
const int kCopyDepth = 12;
// The most a READ sends at once.
const uint32_t kMaxRead = 4 * 1024;

uint16_t read16(const std::vector<char>& p, size_t at) {
    if (at + 2 > p.size()) return 0;
    return uint16_t((uint8_t(p[at]) << 8) | uint8_t(p[at + 1]));
}

uint32_t read32(const std::vector<char>& p, size_t at) {
    if (at + 4 > p.size()) return 0;
    return (uint32_t(read16(p, at)) << 16) | read16(p, at + 2);
}

void put32(std::string& out, uint32_t v) {
    out += char(v >> 24);
    out += char(v >> 16);
    out += char(v >> 8);
    out += char(v);
}

std::string fromPascal(const unsigned char* s) { return std::string(reinterpret_cast<const char*>(s) + 1, s[0]); }

std::string fourChars(uint32_t code) {
    char text[5] = {char(code >> 24), char(code >> 16), char(code >> 8), char(code), 0};
    return text;
}

std::string failure(const char* what, OSErr err) {
    const char* why = "";
    switch (err) {
    case fnfErr: why = ": it isn't there"; break;
    case dirNFErr: why = ": no such folder"; break;
    case nsvErr: why = ": no such disk"; break;
    case dupFNErr: why = ": something there already has that name"; break;
    case fBsyErr: why = ": it's in use"; break;
    case wPrErr: why = ": the disk is locked"; break;
    case vLckdErr: why = ": the disk is locked"; break;
    case fLckdErr: why = ": it's locked"; break;
    case permErr: why = ": it's locked or in use"; break;
    case dskFulErr: why = ": the disk is full"; break;
    case badMovErr: why = ": it can't go inside itself"; break;
    case bdNamErr: why = ": that isn't a usable name"; break;
    case diffVolErr: why = ": they're on different disks"; break;
    }
    char text[160];
    std::snprintf(text, sizeof text, "%s failed (error %d%s).", what, err, why);
    return text;
}

// "Disk:Folder:Item" as an FSSpec. A bare disk name gets its colon, since
// without one Mac OS takes it as a name in the current folder. The item
// needn't exist (fnfErr), for making folders.
OSErr specFor(std::string path, FSSpec& spec) {
    if (path.empty() || path[0] == ':') return bdNamErr;
    if (path.find(':') == std::string::npos) path += ':';
    if (path.size() > 255) return bdNamErr;
    Str255 name;
    name[0] = static_cast<unsigned char>(path.size());
    std::memcpy(name + 1, path.data(), path.size());
    return FSMakeFSSpec(0, 0, name, &spec);
}

OSErr catInfo(const FSSpec& spec, CInfoPBRec& pb, Str255 name) {
    std::memset(&pb, 0, sizeof pb);
    std::memcpy(name, spec.name, spec.name[0] + 1);
    pb.hFileInfo.ioNamePtr = name;
    pb.hFileInfo.ioVRefNum = spec.vRefNum;
    pb.hFileInfo.ioDirID = spec.parID;
    return PBGetCatInfoSync(&pb);
}

// The folder's own ID, or dirNFErr for a file.
OSErr folderID(const FSSpec& spec, long& dirID) {
    CInfoPBRec pb;
    Str255 name;
    OSErr err = catInfo(spec, pb, name);
    if (err != noErr) return err;
    if (!(pb.hFileInfo.ioFlAttrib & kDirectoryBit)) return dirNFErr;
    dirID = pb.dirInfo.ioDrDirID;
    return noErr;
}

// Splits "first path" from what follows it: u16 length, then the path.
bool splitPaths(const std::vector<char>& p, std::string& first, std::string& rest) {
    uint16_t length = read16(p, 0);
    if (p.size() < 2u + length) return false;
    first.assign(p.data() + 2, length);
    rest.assign(p.data() + 2 + length, p.size() - 2 - length);
    return true;
}

// One LIST line: kind, name, type, creator, data size (or a folder's item
// count), resource size, modified, Finder flags, attributes.
void listLine(std::string& out, const CInfoPBRec& pb, const unsigned char* name) {
    char line[200];
    bool folder = pb.hFileInfo.ioFlAttrib & kDirectoryBit;
    if (folder) {
        std::snprintf(line, sizeof line, "D\t%s\t\t\t%u\t\t%lu\t%04X\t%s\n", fromPascal(name).c_str(),
                      unsigned(pb.dirInfo.ioDrNmFls), (unsigned long)pb.dirInfo.ioDrMdDat,
                      unsigned(pb.dirInfo.ioDrUsrWds.frFlags), pb.dirInfo.ioFlAttrib & kLockedBit ? "locked" : "");
    } else {
        const FInfo& info = pb.hFileInfo.ioFlFndrInfo;
        std::snprintf(line, sizeof line, "F\t%s\t%s\t%s\t%ld\t%ld\t%lu\t%04X\t%s\n", fromPascal(name).c_str(),
                      fourChars(info.fdType).c_str(), fourChars(info.fdCreator).c_str(), pb.hFileInfo.ioFlLgLen,
                      pb.hFileInfo.ioFlRLgLen, (unsigned long)pb.hFileInfo.ioFlMdDat, unsigned(info.fdFlags),
                      pb.hFileInfo.ioFlAttrib & kLockedBit ? "locked" : "");
    }
    out += line;
}

OSErr copyFork(short from, short to, Ptr buffer) {
    OSErr err = noErr;
    for (;;) {
        long count = kCopyChunk;
        err = FSRead(from, &count, buffer);
        if (count > 0) {
            long wrote = count;
            OSErr writeErr = FSWrite(to, &wrote, buffer);
            if (writeErr != noErr) return writeErr;
        }
        if (err == eofErr) return noErr;
        if (err != noErr) return err;
    }
}

OSErr copyFile(FSSpec from, short vRefNum, long dirID, Ptr buffer) {
    FInfo info;
    OSErr err = FSpGetFInfo(&from, &info);
    if (err != noErr) return err;
    FSSpec to;
    err = FSMakeFSSpec(vRefNum, dirID, from.name, &to);
    if (err == noErr) return dupFNErr;
    if (err != fnfErr) return err;
    err = FSpCreate(&to, info.fdCreator, info.fdType, smSystemScript);
    if (err != noErr) return err;
    short in = 0, out = 0;
    if ((err = FSpOpenDF(&from, fsRdPerm, &in)) == noErr) {
        if ((err = FSpOpenDF(&to, fsWrPerm, &out)) == noErr) {
            err = copyFork(in, out, buffer);
            FSClose(out);
        }
        FSClose(in);
    }
    if (err == noErr && (err = FSpOpenRF(&from, fsRdPerm, &in)) == noErr) {
        if ((err = FSpOpenRF(&to, fsWrPerm, &out)) == noErr) {
            err = copyFork(in, out, buffer);
            FSClose(out);
        }
        FSClose(in);
    }
    if (err != noErr) {
        FSpDelete(&to);
        return err;
    }
    // A new icon position, so the copy doesn't land on top of the original.
    info.fdFlags &= ~kHasBeenInited;
    info.fdLocation.h = info.fdLocation.v = 0;
    return FSpSetFInfo(&to, &info);
}

OSErr copyItem(FSSpec from, short vRefNum, long dirID, Ptr buffer, int depth) {
    long sourceID = 0;
    if (folderID(from, sourceID) != noErr) return copyFile(from, vRefNum, dirID, buffer);
    if (depth > kCopyDepth) return dirNFErr;
    FSSpec to;
    OSErr err = FSMakeFSSpec(vRefNum, dirID, from.name, &to);
    if (err == noErr) return dupFNErr;
    if (err != fnfErr) return err;
    long newID = 0;
    if ((err = FSpDirCreate(&to, smSystemScript, &newID)) != noErr) return err;
    for (short index = 1;; ++index) {
        CInfoPBRec pb;
        Str255 name;
        std::memset(&pb, 0, sizeof pb);
        pb.hFileInfo.ioNamePtr = name;
        pb.hFileInfo.ioVRefNum = from.vRefNum;
        pb.hFileInfo.ioDirID = sourceID;
        pb.hFileInfo.ioFDirIndex = index;
        if (PBGetCatInfoSync(&pb) != noErr) break;
        FSSpec child;
        if ((err = FSMakeFSSpec(from.vRefNum, sourceID, name, &child)) != noErr) return err;
        if ((err = copyItem(child, vRefNum, newID, buffer, depth + 1)) != noErr) return err;
    }
    return noErr;
}

}  // namespace

// MARK: - Guards

bool LinkHost::isProtected(const FSSpec& spec) {
    long dirID = 0;
    if (folderID(spec, dirID) == noErr) {
        short systemVRef = 0;
        long systemDir = 0;
        if (FindFolder(kOnSystemDisk, kSystemFolderType, false, &systemVRef, &systemDir) == noErr &&
            spec.vRefNum == systemVRef && dirID == systemDir)
            return true;
        if (spec.vRefNum == mVRefNum && dirID == mDirID) return true;
    }
    return spec.vRefNum == mSelf.vRefNum && spec.parID == mSelf.parID && EqualString(spec.name, mSelf.name, false, true);
}

// An item named in a request that exists and may be changed, or a FAIL sent.
bool LinkHost::changeableItem(const std::string& path, const char* what, FSSpec& spec) {
    OSErr err = specFor(path, spec);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure(what, err));
        return false;
    }
    if (spec.parID == kRootParentID) {
        reply(fourCC("FAIL"), std::string(what) + " can't be done to a whole disk.");
        return false;
    }
    if (isProtected(spec)) {
        reply(fourCC("FAIL"), fromPascal(spec.name) + " is the System Folder or Beige Link's own, so it stays put.");
        return false;
    }
    return true;
}

// MARK: - Requests

void LinkHost::listFolder(const std::vector<char>& p) {
    std::string path(p.begin(), p.end());
    std::string out;
    if (path.empty()) {
        // The disks: kind V, name, free bytes, size, created, and whether
        // it's the startup disk or locked.
        short systemVRef = 0;
        long systemDir = 0;
        FindFolder(kOnSystemDisk, kSystemFolderType, false, &systemVRef, &systemDir);
        for (short index = 1;; ++index) {
            HParamBlockRec pb;
            Str255 name;
            std::memset(&pb, 0, sizeof pb);
            pb.volumeParam.ioNamePtr = name;
            pb.volumeParam.ioVolIndex = index;
            if (PBHGetVInfoSync(&pb) != noErr) break;
            unsigned long block = pb.volumeParam.ioVAlBlkSiz;
            std::string attributes = pb.volumeParam.ioVRefNum == systemVRef ? "startup" : "";
            if (pb.volumeParam.ioVAtrb & 0x8080) attributes += attributes.empty() ? "locked" : ",locked";
            char line[200];
            std::snprintf(line, sizeof line, "V\t%s\t\t\t%lu\t%lu\t%lu\t\t%s\n", fromPascal(name).c_str(),
                          block * pb.volumeParam.ioVFrBlk, block * pb.volumeParam.ioVNmAlBlks,
                          (unsigned long)pb.volumeParam.ioVCrDate, attributes.c_str());
            out += line;
        }
        reply(fourCC("LIST"), out);
        return;
    }
    FSSpec spec;
    long dirID = 0;
    OSErr err = specFor(path, spec);
    if (err == noErr) err = folderID(spec, dirID);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Listing it", err));
        return;
    }
    for (short index = 1;; ++index) {
        CInfoPBRec pb;
        Str255 name;
        std::memset(&pb, 0, sizeof pb);
        pb.hFileInfo.ioNamePtr = name;
        pb.hFileInfo.ioVRefNum = spec.vRefNum;
        pb.hFileInfo.ioDirID = dirID;
        pb.hFileInfo.ioFDirIndex = index;
        if (PBGetCatInfoSync(&pb) != noErr) break;
        listLine(out, pb, name);
    }
    reply(fourCC("LIST"), out);
}

void LinkHost::makeFolder(const std::vector<char>& p) {
    FSSpec spec;
    OSErr err = specFor(std::string(p.begin(), p.end()), spec);
    if (err == noErr) err = dupFNErr;
    long dirID = 0;
    if (err == fnfErr) err = FSpDirCreate(&spec, smSystemScript, &dirID);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Making the folder", err));
        return;
    }
    mNote(("Made the folder " + fromPascal(spec.name) + ".").c_str());
    reply(fourCC("OKAY"), "");
}

void LinkHost::renameItem(const std::vector<char>& p) {
    std::string path, newName;
    FSSpec spec;
    if (!splitPaths(p, path, newName) || newName.empty() || newName.size() > 31 || newName.find(':') != std::string::npos) {
        reply(fourCC("FAIL"), "Rename needs the item's path and a new name of 1 to 31 characters, with no colons.");
        return;
    }
    if (!changeableItem(path, "Renaming", spec)) return;
    Str255 name;
    name[0] = static_cast<unsigned char>(newName.size());
    std::memcpy(name + 1, newName.data(), newName.size());
    OSErr err = FSpRename(&spec, name);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Renaming", err));
        return;
    }
    mNote(("Renamed " + fromPascal(spec.name) + " to " + newName + ".").c_str());
    reply(fourCC("OKAY"), "");
}

void LinkHost::moveItem(const std::vector<char>& p) {
    std::string path, destination;
    FSSpec spec, folder;
    if (!splitPaths(p, path, destination)) {
        reply(fourCC("FAIL"), "Move needs the item's path and the folder it goes in.");
        return;
    }
    if (!changeableItem(path, "Moving", spec)) return;
    long dirID = 0;
    OSErr err = specFor(destination, folder);
    if (err == noErr) err = folderID(folder, dirID);
    if (err == noErr && folder.vRefNum != spec.vRefNum) err = diffVolErr;
    if (err == noErr) {
        CMovePBRec move;
        std::memset(&move, 0, sizeof move);
        move.ioNamePtr = spec.name;
        move.ioVRefNum = spec.vRefNum;
        move.ioDirID = spec.parID;
        move.ioNewDirID = dirID;
        err = PBCatMoveSync(&move);
    }
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Moving", err) + (err == diffVolErr ? " Copy it, then put the original in the Trash." : ""));
        return;
    }
    mNote(("Moved " + fromPascal(spec.name) + ".").c_str());
    reply(fourCC("OKAY"), "");
}

void LinkHost::copyItemTo(const std::vector<char>& p) {
    std::string path, destination;
    FSSpec spec, folder;
    if (!splitPaths(p, path, destination)) {
        reply(fourCC("FAIL"), "Copy needs the item's path and the folder the copy goes in.");
        return;
    }
    long dirID = 0;
    OSErr err = specFor(path, spec);
    if (err == noErr && spec.parID == kRootParentID) err = bdNamErr;
    if (err == noErr) err = specFor(destination, folder);
    if (err == noErr) err = folderID(folder, dirID);
    Ptr buffer = err == noErr ? NewPtr(kCopyChunk) : nullptr;
    if (err == noErr && !buffer) err = memFullErr;
    if (err == noErr) err = copyItem(spec, folder.vRefNum, dirID, buffer, 0);
    if (buffer) DisposePtr(buffer);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Copying", err));
        return;
    }
    FlushVol(nullptr, folder.vRefNum);
    mNote(("Copied " + fromPascal(spec.name) + ".").c_str());
    reply(fourCC("OKAY"), "");
}

void LinkHost::trashItem(const std::vector<char>& p) {
    FSSpec spec;
    if (!changeableItem(std::string(p.begin(), p.end()), "Putting it in the Trash", spec)) return;
    short trashVRef = 0;
    long trashDir = 0;
    OSErr err = FindFolder(spec.vRefNum, kTrashFolderType, kCreateFolder, &trashVRef, &trashDir);
    if (err == noErr && spec.parID == trashDir) {
        reply(fourCC("FAIL"), fromPascal(spec.name) + " is in the Trash already.");
        return;
    }
    // Something of the same name in the Trash: this one becomes "name 2".
    unsigned char name[64];
    std::memcpy(name, spec.name, spec.name[0] + 1);
    for (int n = 2; err == noErr && n < 100; ++n) {
        FSSpec existing;
        if (FSMakeFSSpec(trashVRef, trashDir, name, &existing) == fnfErr) break;
        char suffix[8];
        std::snprintf(suffix, sizeof suffix, " %d", n);
        size_t keep = std::min<size_t>(spec.name[0], 31 - std::strlen(suffix));
        std::memcpy(name + 1, spec.name + 1, keep);
        std::memcpy(name + 1 + keep, suffix, std::strlen(suffix));
        name[0] = static_cast<unsigned char>(keep + std::strlen(suffix));
    }
    if (err == noErr && !EqualString(name, spec.name, true, true)) {
        err = FSpRename(&spec, name);
        if (err == noErr) std::memcpy(spec.name, name, name[0] + 1);
    }
    if (err == noErr) {
        CMovePBRec move;
        std::memset(&move, 0, sizeof move);
        move.ioNamePtr = spec.name;
        move.ioVRefNum = spec.vRefNum;
        move.ioDirID = spec.parID;
        move.ioNewDirID = trashDir;
        err = PBCatMoveSync(&move);
    }
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Putting it in the Trash", err));
        return;
    }
    mNote(("Put " + fromPascal(spec.name) + " in the Trash.").c_str());
    reply(fourCC("OKAY"), fromPascal(spec.name));
}

void LinkHost::readItem(const std::vector<char>& p) {
    // u8 fork (0 data, 1 resource), u32 offset, u32 count, then the path.
    if (p.size() < 10) {
        reply(fourCC("FAIL"), "Read needs a fork, an offset, a length and the file's path.");
        return;
    }
    bool resource = p[0] != 0;
    uint32_t offset = read32(p, 1);
    uint32_t count = read32(p, 5);
    if (count > kMaxRead) count = kMaxRead;
    FSSpec spec;
    short refNum = 0;
    OSErr err = specFor(std::string(p.begin() + 9, p.end()), spec);
    if (err == noErr) err = resource ? FSpOpenRF(&spec, fsRdPerm, &refNum) : FSpOpenDF(&spec, fsRdPerm, &refNum);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Reading it", err));
        return;
    }
    long length = 0;
    GetEOF(refNum, &length);
    std::string out;
    put32(out, uint32_t(length));
    if (offset < uint32_t(length) && count > 0) {
        long wanted = std::min<long>(count, length - long(offset));
        size_t start = out.size();
        out.resize(start + size_t(wanted));
        err = SetFPos(refNum, fsFromStart, long(offset));
        if (err == noErr) err = FSRead(refNum, &wanted, &out[start]);
        out.resize(start + size_t(wanted > 0 ? wanted : 0));
    }
    FSClose(refNum);
    if (err != noErr && err != eofErr) {
        reply(fourCC("FAIL"), failure("Reading it", err));
        return;
    }
    reply(fourCC("BYTE"), out);
}

// Checksums stay on the Mac; verification sends only eight bytes back.
void LinkHost::checksumItem(const std::vector<char>& p) {
    if(p.size()<2){reply(fourCC("FAIL"),"Checksum needs a fork and a file path.");return;}
    FSSpec spec;short ref=0;
    OSErr err=specFor(std::string(p.begin()+1,p.end()),spec);
    if(err==noErr)err=p[0] ? FSpOpenRF(&spec,fsRdPerm,&ref):FSpOpenDF(&spec,fsRdPerm,&ref);
    if(err!=noErr){reply(fourCC("FAIL"),failure("Opening it",err));return;}
    long length=0;err=GetEOF(ref,&length);
    if(err==noErr&&(length<0||length>16L*1024*1024))err=paramErr;
    LinkCRC32 crc;char buffer[1024];long remaining=length;
    while(err==noErr&&remaining>0){
        long count=std::min<long>(sizeof buffer,remaining);const long wanted=count;
        err=FSRead(ref,&count,buffer);
        if(err==eofErr&&count==wanted&&remaining==wanted)err=noErr;
        if(err==noErr&&count!=wanted)err=eofErr;
        if(err==noErr){crc.update(buffer,size_t(count));remaining-=count;}
    }
    const OSErr closed=FSClose(ref);if(err==noErr)err=closed;
    if(err!=noErr){reply(fourCC("FAIL"),failure("Checksumming it",err));return;}
    std::string out;put32(out,uint32_t(length));put32(out,crc.value());reply(fourCC("CSUM"),out);
}

// For FILE with destination 3: the folder named after the destination byte.
bool LinkHost::uploadFolder(const std::vector<char>& p, size_t at) {
    std::string path(p.begin() + std::min(at, p.size()), p.end());
    FSSpec folder;
    long dirID = 0;
    OSErr err = specFor(path, folder);
    if (err == noErr) err = folderID(folder, dirID);
    if (err != noErr) {
        reply(fourCC("FAIL"), failure("Finding the folder", err));
        return false;
    }
    FSSpec existing;
    if (FSMakeFSSpec(folder.vRefNum, dirID, mFileName, &existing) == noErr) {
        reply(fourCC("FAIL"), "There's already something called " + fromPascal(mFileName) +
                                  " there. Put it in the Trash or rename it first.");
        return false;
    }
    mFileVRefNum = folder.vRefNum;
    mFileDirID = dirID;
    mFileFolder = path;
    return true;
}
