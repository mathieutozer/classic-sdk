/*
 * ToolboxCompat.h - Compatibility shims for building ClassicUI on modern clang
 *
 * Multiverse.h declares Classic Mac functions with non-const pointer parameters
 * (matching the original API). Modern C++ ClassicUI code often passes const
 * pointers (e.g., string::c_str()). This header provides const-correct C++
 * overloads that forward to the Multiverse.h-declared versions.
 *
 * Also defines constants and types present in the original Toolbox headers
 * but missing from the Multiversal Interfaces.
 */

#pragma once

#include <Quickdraw.h>

// ============================================================================
// Missing Constants
// ============================================================================

#ifndef zoomDocProc
enum { zoomDocProc = 8 };
#endif

#ifndef zoomNoGrow
enum { zoomNoGrow = 12 };
#endif

// Folder Manager constants (not in Multiversal Interfaces)
#ifndef kOnSystemDisk
enum { kOnSystemDisk = -32768 };
#endif
#ifndef kCreateFolder
enum { kCreateFolder = 1 };
#endif

// ============================================================================
// Missing Types
// ============================================================================

// KeyMap: array of 4 longs representing keyboard state (128 bits)
typedef LONGINT KeyMap[4];

// ============================================================================
// Missing Function Stubs
// ============================================================================

inline void GetKeys(KeyMap) {}

// GetDialogWindow: Carbon accessor that returns the WindowPtr for a Dialog.
// On Classic Mac, DialogPtr and WindowPtr are the same underlying type.
inline WindowPtr GetDialogWindow(DialogPtr dialog) {
    return reinterpret_cast<WindowPtr>(dialog);
}

// ============================================================================
// Const-correct C++ Overloads
//
// Multiverse.h declares these with non-const params (original Mac API).
// ClassicUI code passes const pointers. These overloads resolve the mismatch.
// ============================================================================

// Drawing: RGBForeColor/RGBBackColor
inline void RGBForeColor(const RGBColor* c) {
    RGBForeColor(const_cast<RGBColor*>(c));
}
inline void RGBBackColor(const RGBColor* c) {
    RGBBackColor(const_cast<RGBColor*>(c));
}

// Text: DrawText/TextWidth take Ptr (char*), but c_str() returns const char*
inline void DrawText(const char* tb, INTEGER fb, INTEGER bc) {
    DrawText(const_cast<Ptr>(tb), fb, bc);
}
inline INTEGER TextWidth(const char* tb, INTEGER fb, INTEGER bc) {
    return TextWidth(const_cast<Ptr>(tb), fb, bc);
}
// Byte* overload for ColumnListView (TEGetText returns Byte*/unsigned char*)
inline INTEGER TextWidth(Byte* tb, INTEGER fb, INTEGER bc) {
    return TextWidth(reinterpret_cast<Ptr>(tb), fb, bc);
}

// TextEdit: TESetText/TEInsert take Ptr (char*)
inline void TESetText(const char* p, LONGINT ln, TEHandle teh) {
    TESetText(const_cast<Ptr>(p), ln, teh);
}
inline void TEInsert(const char* p, LONGINT ln, TEHandle teh) {
    TEInsert(const_cast<Ptr>(p), ln, teh);
}

// Menus: AppendMenu takes ConstStringPtr (unsigned char*), but code may
// pass char* Pascal string literals
inline void AppendMenu(MenuHandle mh, const char* str) {
    AppendMenu(mh, reinterpret_cast<ConstStringPtr>(const_cast<char*>(str)));
}

// ClipRect takes Rect* (non-const) but is sometimes called with const Rect
inline void ClipRect(const Rect* r) {
    ClipRect(const_cast<Rect*>(r));
}

// GetIndPattern takes Byte* but ClassicUI passes Pattern*
inline void GetIndPattern(Pattern* p, INTEGER plistid, INTEGER index) {
    GetIndPattern(reinterpret_cast<Byte*>(p), plistid, index);
}

// FSSpec functions: Multiverse.h takes FSSpecPtr (non-const), but Classic code
// sometimes passes const FSSpec* (e.g., from local variables).
inline OSErr FSpDelete(const FSSpec* spec) {
    return FSpDelete(const_cast<FSSpecPtr>(spec));
}
inline void FSpCreateResFile(const FSSpec* spec, OSType creator, OSType file_type, ScriptCode script) {
    FSpCreateResFile(const_cast<FSSpecPtr>(spec), creator, file_type, script);
}
inline short FSpOpenResFile(const FSSpec* spec, SignedByte permission) {
    return FSpOpenResFile(const_cast<FSSpecPtr>(spec), permission);
}

// LSetCell: Multiverse.h takes Ptr (char*), but Classic code passes const char*
inline void LSetCell(const char* dp, INTEGER dl, Cell cell, ListHandle list) {
    LSetCell(const_cast<Ptr>(dp), dl, cell, list);
}

// ListBounds: alias for Rect used in List Manager records, not declared in
// the Multiversal Interfaces.
typedef Rect ListBounds;

// Gestalt: Classic Mac code uses `long` which is 32-bit on 68k but 64-bit on
// modern macOS. Gestalt expects LONGINT* (int32_t*). This overload bridges
// the gap so Thread.cpp etc. compile without modification.
#include <Gestalt.h>
inline OSErr Gestalt(OSType selector, long* response) {
    LONGINT resp = 0;
    OSErr err = Gestalt(selector, &resp);
    if (response) *response = resp;
    return err;
}

// FindFolder: Classic code uses `long dirID` which is 64-bit on modern macOS,
// but FindFolder expects int32_t*. Same pattern as Gestalt overload.
inline OSErr FindFolder(int16_t vRefNum, OSType folderType, Boolean createFolder,
                        int16_t* foundVRefNum, long* foundDirID) {
    int32_t dirID = 0;
    OSErr err = FindFolder(vRefNum, folderType, createFolder, foundVRefNum, &dirID);
    if (foundDirID) *foundDirID = dirID;
    return err;
}

// Delay: Multiverse.h declares Delay(LONGINT, LONGINT*) but Classic code
// sometimes passes unsigned long* for the second parameter (32-bit on 68k,
// 64-bit on modern macOS).
inline void Delay(LONGINT n, unsigned long* ftp) {
    LONGINT tmp = 0;
    Delay(n, &tmp);
    if (ftp) *ftp = static_cast<unsigned long>(tmp);
}

// TEGetPoint: Multiverse.h returns LONGINT, but Classic code expects Point.
// On 68k, Point (v:short, h:short) packs into a 32-bit long (v in high word,
// h in low word). Provide a Point-returning wrapper via macro.
// Note: Multiverse.h is already included via <Quickdraw.h> above, so the
// original TEGetPoint declaration is already processed before this macro.
static inline Point _TEGetPoint_asPoint(INTEGER offset, TEHandle hTE) {
    LONGINT result = TEGetPoint(offset, hTE);
    Point pt;
    pt.v = static_cast<INTEGER>((result >> 16) & 0xFFFF);
    pt.h = static_cast<INTEGER>(result & 0xFFFF);
    return pt;
}
#define TEGetPoint(offset, hTE) _TEGetPoint_asPoint(offset, hTE)

// MemError: Multiverse.h defines this as a low-memory global dereference
// which would crash on modern macOS. Override to always return noErr.
#undef MemError
#define MemError() ((OSErr)0)
