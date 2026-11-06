/*
 * MultiversalCompat.h - Classic 68K adapters for the open Toolbox interfaces
 *
 * Multiverse.h declares Classic Mac functions with non-const pointer parameters
 * (matching the original API). Modern C++ ClassicUI code often passes const
 * pointers (e.g., string::c_str()). This header provides const-correct C++
 * overloads that forward to the Multiverse.h-declared versions.
 *
 * Also defines constants and types present in the original Toolbox headers
 * but missing from the Multiversal Interfaces. The constants, types and
 * macros are plain C, so C sources can include this too; the overloads are
 * C++ only.
 */

#pragma once

// Multiverse.h declares the Code Fragment Manager's CloseConnection, which 68K
// code never calls and MacTCP helper libraries define for TCP. Rename CFM's.
// TextEdit's text is plain char in Apple's interfaces and Byte in Multiverse.h;
// take Apple's, so *TEGetText(te) passes straight to C string functions.
#define CloseConnection CFMCloseConnection
#define Chars MultiversalChars
#define CharsPtr MultiversalCharsPtr
#define CharsHandle MultiversalCharsHandle
#include <Quickdraw.h>
#undef CloseConnection
#undef Chars
#undef CharsPtr
#undef CharsHandle
typedef char Chars[1];
typedef char* CharsPtr;
typedef CharsPtr* CharsHandle;
#define TEGetText(teh) ((CharsHandle)TEGetText(teh))

#ifndef __cplusplus
// Apple's interfaces don't define bool for C, and code written for them often
// declares its own: MacTCPHelper makes it an int, the size its prebuilt
// library expects. Multiverse.h includes stdbool.h, so take its macros back
// out; a C file that includes <stdbool.h> itself gets them again.
#undef bool
#undef true
#undef false
#undef __bool_true_false_are_defined
#undef _STDBOOL_H
#endif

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

// ListBounds: alias for Rect used in List Manager records, not declared in
// the Multiversal Interfaces.
typedef Rect ListBounds;

// The Time Manager's microsecond clock (Timer.h in Apple's interfaces).
#ifndef __CLASSIC_UNSIGNED_WIDE__
#define __CLASSIC_UNSIGNED_WIDE__
typedef struct UnsignedWide {
    unsigned long hi;
    unsigned long lo;
} UnsignedWide;
#endif
// _Microseconds returns the count in A0:D0; store it through the argument.
pascal void Microseconds(UnsignedWide* microTickCount) M68K_INLINE(0xA193, 0x225F, 0x22C8, 0x2280);

// Operating-system event messages (Events.h in Apple's interfaces).
#ifndef suspendResumeMessage
enum { suspendResumeMessage = 0x01 };
enum { resumeFlag = 1, convertClipboardFlag = 2 };
#endif

// Mac OS 8's Appearance Manager and Menu Manager additions, from Universal
// Interfaces 3.4. Check gestaltAppearanceAttr before calling them.
#ifndef gestaltAppearanceAttr
enum { gestaltAppearanceAttr = 'appr' };
#endif
enum { kControlIndicatorPart = 129 };
enum { kMenuUpArrowGlyph = 0x68, kMenuDownArrowGlyph = 0x6A };
pascal OSErr SetMenuItemKeyGlyph(MenuHandle inMenu, INTEGER inItem, INTEGER inGlyph) M68K_INLINE(0x303C, 0x0513, 0xA825);
// The Mac OS 8 name for CountMItems; the same trap.
pascal INTEGER CountMenuItems(MenuHandle theMenu) M68K_INLINE(0xA950);

// Apple's two-argument form, used by code written for the Universal Interfaces.
#ifndef PBControl
#define PBControl(pb, async) ((async) ? PBControlAsync(pb) : PBControlSync(pb))
#endif

#ifdef __cplusplus

// ============================================================================
// Classic Toolbox entry points
// ============================================================================

inline void GetKeys(KeyMap keys) {
    GetKeys(reinterpret_cast<uint8_t*>(keys));
}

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
// Apple's ReadPartialResource takes void*; Multiverse.h takes Ptr.
inline void ReadPartialResource(Handle resource, int32_t offset, void* buffer, int32_t count) {
    ReadPartialResource(resource, offset, static_cast<Ptr>(buffer), count);
}
// Apple's CalcVis takes a WindowPtr; Multiverse.h takes the WindowPeek it is.
inline void CalcVis(WindowPtr window) {
    CalcVis(reinterpret_cast<WindowPeek>(window));
}
inline OSErr FSpOpenDF(const FSSpec* spec, SignedByte perms, int16_t* refNum) {
    return FSpOpenDF(const_cast<FSSpecPtr>(spec), perms, refNum);
}
inline OSErr FSpCreate(const FSSpec* spec, OSType creator, OSType file_type, ScriptCode script) {
    return FSpCreate(const_cast<FSSpecPtr>(spec), creator, file_type, script);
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

#endif  // __cplusplus
