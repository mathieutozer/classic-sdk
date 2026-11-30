// Non-ROM Toolbox glue absent from Multiversal's trap library.
// Semantics: Inside Macintosh, TextEdit (TEFromScrap, TEToScrap), QuickDraw (GetIndPattern).
// https://dev.os9.ca/techpubs/mac/pdf/Text/TextEdit.pdf
// https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-177.html
#include <Multiverse.h>
#include <cstring>

pascal OSErr TEFromScrap() {
    Handle incoming = NewHandle(0);
    if (!incoming) return MemError();
    LONGINT offset = 0;
    LONGINT length = GetScrap(incoming, 'TEXT', &offset);
    // Classic TextEdit stores the private scrap length in a signed 16-bit field.
    if (length < 0 || length > 32767) {
        DisposeHandle(incoming);
        return length < 0 ? static_cast<OSErr>(length) : paramErr;
    }
    Handle scrap = LMGetTEScrpHandle();
    if (!scrap) {
        LMSetTEScrpHandle(incoming);
    } else {
        SetHandleSize(scrap, length);
        OSErr error = MemError();
        if (error != noErr) {
            DisposeHandle(incoming);
            return error;
        }
        SignedByte state = HGetState(scrap);
        HLock(scrap);
        HLock(incoming);
        if (length) std::memcpy(*scrap, *incoming, length);
        HSetState(scrap, state);
        DisposeHandle(incoming);
    }
    LMSetTEScrpLength(static_cast<INTEGER>(length));
    return noErr;
}

// Copies TextEdit's private scrap to the desk scrap. As with Apple's glue, the
// caller calls ZeroScrap first.
pascal OSErr TEToScrap() {
    Handle scrap = LMGetTEScrpHandle();
    if (!scrap) return noErr;
    SignedByte state = HGetState(scrap);
    HLock(scrap);
    LONGINT result = PutScrap(LMGetTEScrpLength(), 'TEXT', *scrap);
    HSetState(scrap, state);
    return static_cast<OSErr>(result);
}

pascal void GetIndPattern(Byte* output, INTEGER resourceID, INTEGER index) {
    if (!output || index < 1) return;
    Handle patterns = GetResource('PAT#', resourceID);
    if (!patterns) return;
    Size size = GetHandleSize(patterns);
    if (size < 2 + static_cast<LONGINT>(index) * 8) return;
    SignedByte state = HGetState(patterns);
    HLock(patterns);
    const auto* bytes = reinterpret_cast<const unsigned char*>(*patterns);
    unsigned count = (static_cast<unsigned>(bytes[0]) << 8) | bytes[1];
    if (static_cast<unsigned>(index) <= count)
        std::memcpy(output, bytes + 2 + (index - 1) * 8, 8);
    HSetState(patterns, state);
}

// The current date and time as a DateTimeRec: mac-time from the low-memory
// global, converted by the Toolbox's own SecondsToDate trap.
pascal void GetTime(DateTimeRec* d) {
    if (!d) return;
    SecondsToDate(LMGetTime(), d);
}

// The top of the application heap's allowed growth, from the low-memory global.
pascal Ptr GetApplLimit() {
    return LMGetApplLimit();
}

// Double-click and caret-blink intervals, in ticks, from low-memory globals.
pascal LONGINT GetDblTime() {
    return LMGetDoubleTime();
}

pascal LONGINT GetCaretTime() {
    return LMGetCaretTime();
}

// The handle a grow-zone function must not move or purge.
pascal Handle GZSaveHnd() {
    return LMGetGZRootHnd();
}
