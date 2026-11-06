#include "LinkHost.h"

#include <AppleEvents.h>
#include <Events.h>
#include <Folders.h>
#include <Gestalt.h>
#include <Memory.h>
#include <Quickdraw.h>
#include <Resources.h>
#include <Scrap.h>
#include <TextUtils.h>

#include <cstdio>
#include <cstring>
#include <type_traits>

// File and Process Manager calls the open interfaces leave out, by trap.
#pragma parameter __D0 LinkPBDirCreateSync(__A0)
pascal OSErr LinkPBDirCreateSync(HParmBlkPtr pb) M68K_INLINE(0x7006, 0xA260);
#pragma parameter __D0 LinkPBHSetFInfoSync(__A0)
pascal OSErr LinkPBHSetFInfoSync(HParmBlkPtr pb) M68K_INLINE(0xA20D);
// GetFrontProcess pushes an extra -1 before the selector, as Apple's interfaces do.
pascal OSErr LinkGetFrontProcess(ProcessSerialNumber* psn) M68K_INLINE(0x70FF, 0x2F00, 0x3F3C, 0x0039, 0xA88F);

// _PPostEvent takes the event code in A0 and message in D0, and returns the
// queue element in A0, so its modifiers and position can be set.
static OSErr linkPPostEvent(short what, long message, EvQElPtr* element) {
    register long a0 asm("a0") = what;
    register long d0 asm("d0") = message;
    asm volatile(".short 0xA12F" : "+r"(a0), "+r"(d0) : : "d1", "d2", "a1", "memory", "cc");
    *element = reinterpret_cast<EvQElPtr>(a0);
    return static_cast<OSErr>(d0);
}

namespace {

const unsigned short kPort = 6800;
// The names people see: this app is Beige Link, and the app on the modern Mac
// that drives it is Code Beige. (Copies already on a Mac keep their file name.)
// Bump with each change to what Beige Link does; INFO reports it, with
// the build date, so Code Beige can tell which copy a Mac runs.
const char* kVersion = "19";
const unsigned char kOldName[] = "\pBeige Link (old)";
// What copies before version 18 (Chicago Link) renamed themselves to while updating.
const unsigned char kLegacyOldName[] = "\pChicago Link (old)";

// Deletes the copy an update renamed out of the way, under either name. True
// while one is still quitting, so idle() tries again.
static bool deleteOldCopies(short vRefNum, long parID) {
    bool busy = HDelete(vRefNum, parID, kOldName) == fBsyErr;
    if (HDelete(vRefNum, parID, kLegacyOldName) == fBsyErr) busy = true;
    return busy;
}
const unsigned char kBuildsFolder[] = "\pBeige Builds";
const unsigned char kLogFile[] = "\pserial_debug.log";
// Missing from the open interfaces: launch without passing any Finder flags.
const short kLaunchNoFileFlags = 0x0800;
const short kLaunchDontSwitch = 0x0200;
const uint16_t kHasBeenInited = 0x0100;

// Frame flags. See PROTOCOL.md.
const uint16_t kFrameFull = 1;
const uint16_t kFrameColors = 2;
const uint16_t kFramePlanar = 4;

uint16_t read16(const std::vector<char>& p, size_t at) {
    if (at + 2 > p.size()) return 0;
    return uint16_t((uint8_t(p[at]) << 8) | uint8_t(p[at + 1]));
}

uint32_t read32(const std::vector<char>& p, size_t at) {
    if (at + 4 > p.size()) return 0;
    return (uint32_t(read16(p, at)) << 16) | read16(p, at + 2);
}

template <class Out> void put16(Out& out, uint16_t v) {
    out.push_back(char(v >> 8));
    out.push_back(char(v));
}

template <class Out> void put16At(Out& out, size_t at, uint16_t v) {
    out[at] = char(v >> 8);
    out[at + 1] = char(v);
}

// A Pascal string from a length byte and name in the payload.
bool readName(const std::vector<char>& p, size_t at, unsigned char* name) {
    if (at >= p.size()) return false;
    size_t length = uint8_t(p[at]);
    if (length == 0 || length > 31 || at + 1 + length > p.size()) return false;
    name[0] = static_cast<unsigned char>(length);
    std::memcpy(name + 1, p.data() + at + 1, length);
    return true;
}

std::string fromPascal(const unsigned char* s) { return std::string(reinterpret_cast<const char*>(s) + 1, s[0]); }

std::string fourChars(uint32_t code) {
    char text[5] = {char(code >> 24), char(code >> 16), char(code >> 8), char(code), 0};
    return text;
}

std::string dotted(unsigned long address) {
    char text[20];
    std::snprintf(text, sizeof text, "%lu.%lu.%lu.%lu", (address >> 24) & 0xFF, (address >> 16) & 0xFF,
                  (address >> 8) & 0xFF, address & 0xFF);
    return text;
}

// Apple's PackBits, as PackBitsRows in QuickDraw: runs of three or more
// equal bytes as (1 - n, byte), everything else as (n - 1, bytes...).
template <class Out> void packBits(const unsigned char* src, int count, Out& out) {
    int i = 0;
    while (i < count) {
        int run = 1;
        while (i + run < count && run < 128 && src[i + run] == src[i]) ++run;
        if (run >= 3) {
            out.push_back(char(1 - run));
            out.push_back(char(src[i]));
            i += run;
            continue;
        }
        int start = i;
        int literal = 0;
        while (i < count && literal < 128) {
            if (i + 2 < count && src[i] == src[i + 1] && src[i] == src[i + 2]) break;
            ++i;
            ++literal;
        }
        out.push_back(char(literal - 1));
        out.insert(out.end(), src + start, src + start + literal);
    }
}

// Process Manager lookups by creator.
bool findProcess(uint32_t creator, ProcessSerialNumber& found) {
    ProcessSerialNumber psn = {0, kNoProcess};
    while (GetNextProcess(&psn) == noErr) {
        ProcessInfoRec info;
        std::memset(&info, 0, sizeof info);
        info.processInfoLength = sizeof info;
        if (GetProcessInformation(&psn, &info) == noErr && info.processSignature == creator) {
            found = psn;
            return true;
        }
    }
    return false;
}

bool processExists(ProcessSerialNumber psn) {
    ProcessInfoRec info;
    std::memset(&info, 0, sizeof info);
    info.processInfoLength = sizeof info;
    return GetProcessInformation(&psn, &info) == noErr;
}

// Moves the pointer the way the mouse driver does: the cursor follows on the
// next vertical retrace.
void moveMouse(Point where) {
    *reinterpret_cast<Point*>(0x828) = where;  // MTemp
    *reinterpret_cast<Point*>(0x82C) = where;  // RawMouse
    *reinterpret_cast<Point*>(0x830) = where;  // Mouse
    *reinterpret_cast<char*>(0x8CE) = *reinterpret_cast<char*>(0x8CF);  // CrsrNew = CrsrCouple
}

void setButton(bool down) { *reinterpret_cast<unsigned char*>(0x172) = down ? 0x00 : 0x80; }  // MBState

// Virtual key codes for the keys apps look at by code, not character.
short keyCode(unsigned char c) {
    switch (c) {
    case '\r': return 0x24;
    case '\t': return 0x30;
    case 0x08: return 0x33;
    case 0x1B: return 0x35;
    case 0x1C: return 0x7B;
    case 0x1D: return 0x7C;
    case 0x1E: return 0x7E;
    case 0x1F: return 0x7D;
    case ' ': return 0x31;
    default: return 0;
    }
}

// The main screen: Color QuickDraw's main device, or on a black-and-white
// Mac (Plus, SE, Classic) QuickDraw's 1-bit screenBits.
struct LinkScreenInfo {
    const unsigned char* base = nullptr;
    long rowBytes = 0;
    short width = 0;
    short height = 0;
    short depth = 1;
    CTabHandle colors = nullptr;
    // The frame buffer needs 32-bit addressing, which a Mac running in
    // 24-bit mode has to switch to before reading it.
    bool needs32Bit = false;
};

// Set once at start: Gestalt can't be asked at interrupt time.
bool gColorQuickDraw = false;

bool currentScreen(LinkScreenInfo& screen) {
    if (gColorQuickDraw) {
        GDHandle device = LMGetMainDevice();
        if (!device) return false;
        PixMapHandle pixels = (**device).gdPMap;
        const PixMap& map = **pixels;
        screen.base = reinterpret_cast<const unsigned char*>(map.baseAddr);
        screen.rowBytes = map.rowBytes & 0x3FFF;
        screen.width = map.bounds.right - map.bounds.left;
        screen.height = map.bounds.bottom - map.bounds.top;
        screen.depth = map.pixelSize;
        screen.colors = map.pmTable;
        screen.needs32Bit = map.pmVersion == 4;  // baseAddr32
    } else {
        const BitMap& bits = qd.screenBits;
        screen.base = reinterpret_cast<const unsigned char*>(bits.baseAddr);
        screen.rowBytes = bits.rowBytes & 0x3FFF;
        screen.width = bits.bounds.right - bits.bounds.left;
        screen.height = bits.bounds.bottom - bits.bounds.top;
        screen.depth = 1;
    }
    return screen.base && screen.width > 0 && screen.height > 0;
}

// Copies one row of the screen. Nothing in between may call the Toolbox
// while the Mac is switched to 32-bit addressing, so this only copies.
void fetchRow(const LinkScreenInfo& screen, short row, unsigned char* into, long count) {
    const unsigned char* from = screen.base + row * screen.rowBytes;
    // MMU32Bit: 1 while the Mac already runs in 32-bit mode.
    bool swap = screen.needs32Bit && *reinterpret_cast<const unsigned char*>(0xCB2) == 0;
    Byte mode = 1;  // true32b
    if (swap) SwapMMUMode(&mode);
    std::memcpy(into, from, count);
    if (swap) SwapMMUMode(&mode);
}

// MARK: Interrupt time
//
// An app tracking the mouse (a menu, a window or icon being dragged) loops
// without yielding until the button comes up, so Chicago Link gets no time.
// MOUS messages are applied in MacTCP's completion routine as they arrive,
// and a Time Manager task watches for the event loop going quiet; then a
// deferred task sends frames and answers screenshots, so Chicago sees the
// menu that's open. Nothing here may allocate memory.

LinkHost* gHost = nullptr;
volatile bool gYielded = false;
volatile unsigned long gYieldedAt = 0;
// The button as MOUS left it, and when Chicago last said anything about it.
volatile bool gHeld = false;
volatile unsigned long gLastMouse = 0;
// Screenshots asked for, answered, and answered at interrupt time (whose
// SHOT messages idle() then passes over). Each counter has one writer at a
// time: the completion routine counts arrivals; the deferred task or idle(),
// never both at once, count answers.
volatile unsigned short gShotsArrived = 0;
volatile unsigned short gShotsAnswered = 0;
volatile unsigned short gShotsAnsweredEarly = 0;
volatile bool gShotMono = false;

// After this long without hearing about a held button, let it go: Chicago
// repeats where the pointer is every second while the button is down.
const unsigned long kHeldTimeout = 300;
// The event loop counts as stuck once it's been away this long.
const unsigned long kStuckTicks = 6;
const long kTimerMilliseconds = 33;

TMTask gTimer;
bool gTimerInstalled = false;

struct LinkDeferredTask {
    QElemPtr qLink;
    short qType;
    short dtFlags;
    ProcPtr dtAddr;
    long dtParam;
    long dtReserved;
};
LinkDeferredTask gFrameTask;
volatile bool gFrameQueued = false;

// What the interrupt-time code has done, for STAT.
volatile unsigned long gTimerFires = 0, gFramesQueued = 0, gFrameRuns = 0, gFramesSent = 0, gFramesFailed = 0;
volatile unsigned long gMouseMessages = 0, gStage = 0;

// _DTInstall takes the task in A0.
OSErr linkDTInstall(LinkDeferredTask* task) {
    register long a0 asm("a0") = reinterpret_cast<long>(task);
    register long d0 asm("d0");
    asm volatile(".short 0xA082" : "=r"(d0), "+r"(a0) : : "d1", "a1", "memory", "cc");
    return static_cast<OSErr>(d0);
}

void postMouse(bool down, Point where, short modifiers) {
    EvQElPtr element = nullptr;
    if (linkPPostEvent(down ? mouseDown : mouseUp, 0, &element) == noErr && element) {
        element->evtQModifiers = modifiers | (down ? 0 : btnState);
        element->evtQWhere = where;
    }
}

void releaseButton() {
    if (!gHeld) return;
    gHeld = false;
    setButton(false);
    postMouse(false, *reinterpret_cast<Point*>(0x830), 0);
}

} // namespace

void LinkHost::yielding(bool yielded) {
    if (yielded) gYieldedAt = LMGetTicks();
    gYielded = yielded;
}

// MOUS: i16 x, i16 y, u8 button down, u16 modifiers. Applied the moment it
// arrives, as the mouse driver would: the pointer moves, and a change of
// button posts a mouseDown or mouseUp and sets the button's low-memory state,
// which apps tracking the press read.
void LinkHost::interruptMessage(uint32_t type, const unsigned char* p, size_t length) {
    if (type == 0) {
        // Chicago went away: don't leave the button down.
        releaseButton();
        return;
    }
    if (type == fourCC("SHOT")) {
        gShotMono = length > 0 && p[0];
        gShotsArrived = gShotsArrived + 1;
        return;
    }
    if (type != fourCC("MOUS") || length < 5) return;
    gMouseMessages = gMouseMessages + 1;
    Point where;
    where.h = short((p[0] << 8) | p[1]);
    where.v = short((p[2] << 8) | p[3]);
    bool down = p[4] != 0;
    short modifiers = length >= 7 ? short((p[5] << 8) | p[6]) : 0;
    moveMouse(where);
    gLastMouse = LMGetTicks();
    if (down != gHeld) {
        gHeld = down;
        setButton(down);
        postMouse(down, where, modifiers);
    }
}

void LinkHost::timerFired() {
    gTimerFires = gTimerFires + 1;
    unsigned long now = LMGetTicks();
    if (gHeld && now - gLastMouse > kHeldTimeout) releaseButton();
    if (gHost && gYielded && now - gYieldedAt >= kStuckTicks && !gFrameQueued && gHost->wantsInterruptFrame(now)) {
        gFrameQueued = true;
        gFramesQueued = gFramesQueued + 1;
        if (linkDTInstall(&gFrameTask) != noErr) gFrameQueued = false;
    }
    PrimeTime(reinterpret_cast<QElemPtr>(&gTimer), kTimerMilliseconds);
}

void LinkHost::frameTaskFired() {
    gFrameRuns = gFrameRuns + 1;
    // The event loop may have come back since the task was queued.
    if (gHost && gYielded) gHost->interruptFrame();
    gFrameQueued = false;
}

bool LinkHost::start() {
    // The builds folder sits beside Chicago Link.
    ProcessSerialNumber self = {0, kCurrentProcess};
    FSSpec me;
    ProcessInfoRec info;
    std::memset(&info, 0, sizeof info);
    info.processInfoLength = sizeof info;
    info.processAppSpec = &me;
    if (GetProcessInformation(&self, &info) == noErr) {
        mVRefNum = me.vRefNum;
        mSelf = me;
        // Left behind by an update. The old copy may still be quitting, so
        // idle() tries again until it's gone.
        mOldCopyPending = deleteOldCopies(me.vRefNum, me.parID);
        unsigned char folder[64];
        std::memcpy(folder, kBuildsFolder, kBuildsFolder[0] + 1);
        HParamBlockRec create;
        std::memset(&create, 0, sizeof create);
        create.fileParam.ioNamePtr = folder;
        create.fileParam.ioVRefNum = me.vRefNum;
        create.fileParam.ioDirID = me.parID;
        if (LinkPBDirCreateSync(&create) == noErr) {
            mDirID = create.fileParam.ioDirID;
        } else {
            CInfoPBRec pb;
            std::memset(&pb, 0, sizeof pb);
            unsigned char name[64];
            std::memcpy(name, kBuildsFolder, kBuildsFolder[0] + 1);
            pb.dirInfo.ioNamePtr = name;
            pb.dirInfo.ioVRefNum = me.vRefNum;
            pb.dirInfo.ioDrDirID = me.parID;
            if (PBGetCatInfoSync(&pb) == noErr) mDirID = pb.dirInfo.ioDrDirID;
        }
    }
    if (!mDirID) mNote("Couldn't make the Beige Builds folder.");

    mNote((std::string("Beige Link ") + kVersion + ", built " __DATE__ " " __TIME__ ".").c_str());
    mServer.setNote(mNote);

    long qdVersion = 0;
    gColorQuickDraw = Gestalt(gestaltQuickdrawVersion, &qdVersion) == noErr && qdVersion >= gestalt8BitQD;
    gHost = this;
    mServer.setInterruptHandler(&LinkHost::interruptMessage);
    std::memset(&gFrameTask, 0, sizeof gFrameTask);
    gFrameTask.qType = 7;  // dtQType
    gFrameTask.dtAddr = reinterpret_cast<ProcPtr>(&LinkHost::frameTaskFired);
    std::memset(&gTimer, 0, sizeof gTimer);
    gTimer.tmAddr = reinterpret_cast<ProcPtr>(&LinkHost::timerFired);
    InsTime(reinterpret_cast<QElemPtr>(&gTimer));
    PrimeTime(reinterpret_cast<QElemPtr>(&gTimer), kTimerMilliseconds);
    gTimerInstalled = true;

    short err = mServer.start(kPort);
    if (err != noErr) {
        char text[120];
        std::snprintf(text, sizeof text, "MacTCP didn't start (error %d). Trying again until TCP/IP is up.", err);
        mNote(text);
        // Opened at startup, TCP/IP may not be loaded yet.
        mRetryStartAt = TickCount() + 5 * 60;
        return false;
    }
    return true;
}

void LinkHost::stop() {
    // Nothing of ours may run at interrupt time once the app has gone.
    if (gTimerInstalled) {
        RmvTime(reinterpret_cast<QElemPtr>(&gTimer));
        gTimerInstalled = false;
    }
    gYielded = false;
    unsigned long until = TickCount() + 60;
    while (gFrameQueued && TickCount() < until) {
    }
    releaseButton();
    closeIncoming();
    mServer.stop();
    gHost = nullptr;
    releaseInterruptFrames();
    if (mShadowHandle) DisposeHandle(mShadowHandle);
    else if (mShadow) DisposePtr(mShadow);
    mShadow = nullptr;
    mShadowHandle = nullptr;
}

std::string LinkHost::status() const {
    switch (mServer.state()) {
    case LinkServer::State::Off: return "Not listening: TCP/IP isn't available.";
    case LinkServer::State::Listening:
    case LinkServer::State::Closing: return "Waiting for Code Beige.";
    case LinkServer::State::Connected: return "Connected to Code Beige at " + dotted(mServer.remoteAddress()) + ".";
    }
    return "";
}

std::string LinkHost::address() const {
    char port[8];
    std::snprintf(port, sizeof port, "%u", kPort);
    std::string host = mServer.localAddress() ? dotted(mServer.localAddress()) : std::string("this Mac");
    return "Add " + host + ", port " + port + ", in Code Beige's Devices window.";
}

void LinkHost::reply(uint32_t type, const std::string& text) { mServer.send(type, text.data(), text.size()); }

void LinkHost::idle() {
    if (mRetryStartAt && TickCount() >= mRetryStartAt) {
        mRetryStartAt = 0;
        if (mServer.start(kPort) == noErr) mNote("TCP/IP is up; waiting for Code Beige.");
        else mRetryStartAt = TickCount() + 5 * 60;
    }
    mServer.idle();
    if (mServer.takeConnected()) {
        mNote(("Code Beige connected from " + dotted(mServer.remoteAddress()) + ".").c_str());
    }
    if (mServer.takeDisconnected()) {
        mNote("Code Beige disconnected.");
        closeIncoming();
        mWatching = false;
        mSendingLogs = false;
        mQuitting = false;
        mInput.clear();
        mInputPending = false;
        releaseButton();
        releaseInterruptFrames();
    }
    if (mQuitting) {
        pollQuit();
    } else if (!mInputPending) {
        LinkServer::Message message;
        // A few at a time, so a stream of file chunks can't starve the Mac.
        for (int i = 0; i < 8 && !mQuitting && mServer.nextMessage(message); ++i) handle(message);
    }
    if (mQuitAt && (mServer.pendingOutput() == 0 || TickCount() > mQuitAt + 300) && TickCount() >= mQuitAt) {
        if (processExists(mReplacement)) mShouldQuit = true;
        else restoreAfterFailedUpdate();
    }
    if (mHandOffAt && (mServer.pendingOutput() == 0 || TickCount() > mHandOffAt + 300) && TickCount() >= mHandOffAt) {
        mHandOffAt = 0;
        // The event loop ends before the Finder gets a turn, so it opens the
        // new copy once this one's memory is free.
        if (openWithFinder(mHandOff) == noErr) mShouldQuit = true;
        else restoreAfterFailedUpdate();
    }
    if (mRestartAt && (mServer.pendingOutput() == 0 || TickCount() > mRestartAt + 300) && TickCount() >= mRestartAt) {
        mRestartAt = 0;
        restart();
    }
    if (mOldCopyPending && TickCount() >= mNextOldCopyCheck) {
        mNextOldCopyCheck = TickCount() + 120;
        mOldCopyPending = deleteOldCopies(mSelf.vRefNum, mSelf.parID);
    }
    pollInput();
    pollLaunched();
    pollLog();
    if (mWatching && TickCount() >= mNextFrame && mServer.pendingOutput() < 16384) {
        mNextFrame = TickCount() + mFrameInterval;
        // Out of the big buffer in temporary memory when Link has one: nothing
        // is allocated or copied, so a screen in millions of colours goes in
        // colour however little room Link's own heap has, and what doesn't
        // fit goes in the next frames. With the line busy, the frame waits.
        if (mInterruptOut.capacity()) {
            if (mServer.canSendNow()) buildFrame(mInterruptOut, false, fourCC("FRAM"), mWatchMono, false);
        } else {
            sendFrame(false, fourCC("FRAM"), mWatchMono);
        }
    }
}

void LinkHost::handle(LinkServer::Message& message) {
    const std::vector<char>& p = message.payload;
    switch (message.type) {
    case fourCC("HELO"): hello(); break;
    case fourCC("PROC"): processes(); break;
    case fourCC("FILE"): beginFile(p); break;
    case fourCC("DATA"): appendFile(mDataRef, p); break;
    case fourCC("RSRC"): appendFile(mRsrcRef, p); break;
    case fourCC("DONE"): finishFile(); break;
    case fourCC("LNCH"): launch(p); break;
    case fourCC("QUIT"): quit(p); break;
    case fourCC("SHOT"):
        // Answered already, at interrupt time, while another app had the Mac.
        if (gShotsAnsweredEarly) {
            gShotsAnsweredEarly = gShotsAnsweredEarly - 1;
            break;
        }
        // Straight from the big buffer in temporary memory when it's free:
        // a whole screen in millions of colours doesn't fit the app's heap.
        if (!(mInterruptOut.capacity() && mServer.canSendNow() && buildFrame(mInterruptOut, true, fourCC("SCRN"), !p.empty() && p[0], true))) {
            sendFrame(true, fourCC("SCRN"), !p.empty() && p[0]);
        }
        gShotsAnswered = gShotsAnswered + 1;
        break;
    case fourCC("WTCH"): watch(p); break;
    case fourCC("LOGS"):
        mSendingLogs = !p.empty() && p[0];
        mNextLogCheck = 0;
        reply(fourCC("OKAY"), "");
        break;
    case fourCC("CLIK"): click(p); break;
    case fourCC("UPDT"): update(p); break;
    case fourCC("STRT"): startAtBoot(!p.empty() && p[0]); break;
    case fourCC("RSTR"):
        // The Finder restarts once this reply is on its way.
        mRestartAt = TickCount() + 60;
        reply(fourCC("OKAY"), "");
        break;
    case fourCC("KEYS"): type(p); break;
    case fourCC("PSTE"): putClipboard(p); break;
    case fourCC("COPY"): sendClipboard(); break;
    case fourCC("LIST"): listFolder(p); break;
    case fourCC("MKDR"): makeFolder(p); break;
    case fourCC("RNAM"): renameItem(p); break;
    case fourCC("MOVE"): moveItem(p); break;
    case fourCC("DUPL"): copyItemTo(p); break;
    case fourCC("TRSH"): trashItem(p); break;
    case fourCC("READ"): readItem(p); break;
    case fourCC("STAT"): {
        char text[320];
        std::snprintf(text, sizeof text,
                      "timer=%lu\nqueued=%lu\nruns=%lu\nsent=%lu\nfailed=%lu\nstage=%lu\nmouse=%lu\nheld=%d\n"
                      "shots=%u/%u/%u\nbuffer=%lu\nline=%lu\nframeQueued=%d\n",
                      gTimerFires, gFramesQueued, gFrameRuns, gFramesSent, gFramesFailed, gStage, gMouseMessages, int(gHeld),
                      unsigned(gShotsArrived), unsigned(gShotsAnswered), unsigned(gShotsAnsweredEarly),
                      (unsigned long)mInterruptOut.capacity(), (unsigned long)mLine.size(), int(gFrameQueued));
        reply(fourCC("OKAY"), text);
        break;
    }
    default: reply(fourCC("FAIL"), "Beige Link doesn't know " + fourChars(message.type) + "."); break;
    }
}

// MARK: - About this Mac

void LinkHost::hello() {
    std::string info = "agent=Beige Link\nversion=";
    info += kVersion;
    char line[96];
    long value = 0;
    if (Gestalt(gestaltSystemVersion, &value) == noErr) {
        std::snprintf(line, sizeof line, "\nsystem=%ld.%ld.%ld", (value >> 8) & 0xFF, (value >> 4) & 0xF, value & 0xF);
        info += line;
    }
    if (Gestalt(gestaltMachineType, &value) == noErr) {
        Str255 name;
        GetIndString(name, -16395, short(value));
        std::snprintf(line, sizeof line, "\nmachineType=%ld", value);
        info += line;
        if (name[0]) info += "\nmachine=" + fromPascal(name);
    }
    if (Gestalt(gestaltSysArchitecture, &value) == noErr) info += value == 2 ? "\narch=PPC" : "\narch=68k";
    // The Blue Box: Mac OS X's Classic environment.
    if (Gestalt('bbox', &value) == noErr) info += "\nclassic=1";
    if (Gestalt(gestaltPhysicalRAMSize, &value) == noErr) {
        std::snprintf(line, sizeof line, "\nram=%ld", value);
        info += line;
    }
    // Chicago Link's own memory: its partition and what's left in it, and
    // what the Mac has free outside every app.
    ProcessSerialNumber self = {0, kCurrentProcess};
    ProcessInfoRec process;
    std::memset(&process, 0, sizeof process);
    process.processInfoLength = sizeof process;
    if (GetProcessInformation(&self, &process) == noErr) {
        std::snprintf(line, sizeof line, "\npartition=%lu", (unsigned long)process.processSize);
        info += line;
    }
    Size grow = 0;
    std::snprintf(line, sizeof line, "\nheapFree=%ld\nheapLargest=%ld\nmacFree=%ld\nmacLargest=%ld", FreeMem(), MaxBlock(),
                  TempFreeMem(), (long)TempMaxMem(&grow));
    info += line;
    if (StringHandle name = GetString(-16413)) {
        HLock(reinterpret_cast<Handle>(name));
        info += "\nname=" + fromPascal(*name);
        HUnlock(reinterpret_cast<Handle>(name));
    }
    LinkScreenInfo screen;
    if (currentScreen(screen)) {
        std::snprintf(line, sizeof line, "\nscreen=%dx%dx%d", screen.width, screen.height, screen.depth);
        info += line;
    }
    info += "\nfolder=" + fromPascal(kBuildsFolder);
    FSSpec alias;
    FInfo aliasInfo;
    info += startupAlias(alias) && FSpGetFInfo(&alias, &aliasInfo) == noErr ? "\nstartsAtBoot=1" : "\nstartsAtBoot=0";
    // Each connection starts with HELO: get ready to send at interrupt time.
    prepareInterruptFrames();
    info += "\nbuild=" __DATE__ " " __TIME__ "\n";
    reply(fourCC("INFO"), info);
}

void LinkHost::processes() {
    std::string list;
    ProcessSerialNumber front;
    LinkGetFrontProcess(&front);
    ProcessSerialNumber psn = {0, kNoProcess};
    while (GetNextProcess(&psn) == noErr) {
        Str255 name;
        ProcessInfoRec info;
        std::memset(&info, 0, sizeof info);
        info.processInfoLength = sizeof info;
        info.processName = name;
        if (GetProcessInformation(&psn, &info) != noErr) continue;
        Boolean isFront = false;
        SameProcess(&psn, &front, &isFront);
        char line[160];
        std::snprintf(line, sizeof line, "%s\t%s\t%s\t%lu\t%s\n", fromPascal(name).c_str(),
                      fourChars(info.processSignature).c_str(), fourChars(info.processType).c_str(),
                      (unsigned long)info.processSize, isFront ? "front" : "");
        list += line;
    }
    reply(fourCC("PROC"), list);
}

// MARK: - Receiving an app

void LinkHost::closeIncoming() {
    if (mDataRef) FSClose(mDataRef);
    if (mRsrcRef) FSClose(mRsrcRef);
    mDataRef = mRsrcRef = 0;
}

void LinkHost::beginFile(const std::vector<char>& p) {
    closeIncoming();
    mFileError = noErr;
    mFileBytes = 0;
    mFileType = read32(p, 0);
    mFileCreator = read32(p, 4);
    mFinderFlags = read16(p, 8);
    if (!readName(p, 18, mFileName)) {
        reply(fourCC("FAIL"), "The file needs a name of 1 to 31 characters.");
        return;
    }
    // Version 9: a byte after the name says where it goes. Extensions and
    // control panels go in the System Folder; everything else in Beige Builds.
    size_t destinationAt = 19 + mFileName[0];
    unsigned char destination = destinationAt < p.size() ? static_cast<unsigned char>(p[destinationAt]) : 0;
    mFileVRefNum = mVRefNum;
    mFileDirID = mDirID;
    mFileFolder = fromPascal(kBuildsFolder);
    if (destination == 1 || destination == 2) {
        OSType folder = destination == 1 ? kExtensionFolderType : kControlPanelFolderType;
        short vRefNum = 0;
        long dirID = 0;
        if (FindFolder(kOnSystemDisk, folder, true, &vRefNum, &dirID) != noErr) {
            reply(fourCC("FAIL"), destination == 1 ? "The System Folder has no Extensions folder."
                                                   : "The System Folder has no Control Panels folder.");
            return;
        }
        mFileVRefNum = vRefNum;
        mFileDirID = dirID;
        mFileFolder = destination == 1 ? "Extensions" : "Control Panels";
    }
    // Version 12: any folder, by path after the byte. Nothing there is replaced.
    if (destination == 3 && !uploadFolder(p, destinationAt + 1)) return;
    if (!mFileDirID) {
        reply(fourCC("FAIL"), "There's no Beige Builds folder.");
        return;
    }
    OSErr err = destination == 3 ? fnfErr : HDelete(mFileVRefNum, mFileDirID, mFileName);
    if (err == fBsyErr) {
        reply(fourCC("FAIL"), destination ? fromPascal(mFileName) + " is in use on the Mac: quit the apps using it, or restart without it."
                                          : fromPascal(mFileName) + " is open on the Mac. Quit it first.");
        return;
    }
    err = HCreate(mFileVRefNum, mFileDirID, mFileName, mFileCreator, mFileType);
    if (err == noErr) err = HOpenDF(mFileVRefNum, mFileDirID, mFileName, fsWrPerm, &mDataRef);
    if (err == noErr) err = HOpenRF(mFileVRefNum, mFileDirID, mFileName, fsWrPerm, &mRsrcRef);
    if (err != noErr) {
        closeIncoming();
        char text[96];
        std::snprintf(text, sizeof text, "Couldn't create %s (error %d).", fromPascal(mFileName).c_str(), err);
        reply(fourCC("FAIL"), text);
        return;
    }
    char text[96];
    std::snprintf(text, sizeof text, "Receiving %s (%lu KB).", fromPascal(mFileName).c_str(),
                  (unsigned long)((read32(p, 10) + read32(p, 14)) / 1024));
    mNote(text);
    reply(fourCC("OKAY"), "");
}

void LinkHost::appendFile(short refNum, const std::vector<char>& p) {
    // Errors wait for DONE, so chunks can stream without a reply each.
    if (!refNum || mFileError != noErr || p.empty()) return;
    long count = static_cast<long>(p.size());
    mFileError = FSWrite(refNum, &count, p.data());
    mFileBytes += count;
}

void LinkHost::finishFile() {
    if (!mDataRef) {
        reply(fourCC("FAIL"), "No file was being received.");
        return;
    }
    closeIncoming();
    if (mFileError != noErr) {
        char text[80];
        std::snprintf(text, sizeof text, "Writing the file failed (error %d). Is the disk full?", mFileError);
        HDelete(mFileVRefNum, mFileDirID, mFileName);
        reply(fourCC("FAIL"), text);
        return;
    }
    FInfo info;
    if (HGetFInfo(mFileVRefNum, mFileDirID, mFileName, &info) == noErr) {
        info.fdType = mFileType;
        info.fdCreator = mFileCreator;
        // Not yet inited, so the Finder reads the new bundle and icon.
        info.fdFlags = mFinderFlags & ~kHasBeenInited;
        HParamBlockRec pb;
        std::memset(&pb, 0, sizeof pb);
        pb.fileParam.ioNamePtr = mFileName;
        pb.fileParam.ioVRefNum = mFileVRefNum;
        pb.fileParam.ioDirID = mFileDirID;
        if (PBHGetFInfoSync(&pb) == noErr) {
            pb.fileParam.ioFlFndrInfo = info;
            pb.fileParam.ioDirID = mFileDirID;
            LinkPBHSetFInfoSync(&pb);
        }
    }
    FlushVol(nullptr, mFileVRefNum);
    mNote(("Saved " + fromPascal(mFileName) + " in " + mFileFolder + ".").c_str());
    reply(fourCC("OKAY"), "");
}

// MARK: - Launching and quitting

void LinkHost::launch(const std::vector<char>& p) {
    unsigned char name[64];
    if (!readName(p, 0, name)) {
        reply(fourCC("FAIL"), "Launch needs the app's name.");
        return;
    }
    FSSpec spec;
    OSErr err = FSMakeFSSpec(mVRefNum, mDirID, name, &spec);
    if (err != noErr) {
        reply(fourCC("FAIL"), fromPascal(name) + " isn't in Beige Builds.");
        return;
    }
    // A fresh log for this run; the app writes it beside itself.
    HDelete(mVRefNum, mDirID, kLogFile);
    mLogPosition = 0;

    LaunchParamBlockRec pb;
    std::memset(&pb, 0, sizeof pb);
    pb.launchBlockID = extendedBlock;
    pb.launchEPBLength = extendedBlockLen;
    pb.launchControlFlags = launchContinue | kLaunchNoFileFlags;
    pb.launchAppSpec = &spec;
    err = LaunchApplication(&pb);
    if (err == memFullErr && mInterruptHandle) {
        // The frame buffer, locked in the Process Manager's memory, can
        // leave no gap big enough: let it go and try again.
        releaseInterruptFrames();
        err = LaunchApplication(&pb);
    }
    if (err != noErr) {
        char text[160];
        Size grow = 0;
        if (err == memFullErr) {
            // Free memory can be in pieces: what matters is the biggest.
            std::snprintf(text, sizeof text, "%s didn't launch (error %d: not enough memory; the biggest free block is %ldK of %ldK free).",
                          fromPascal(name).c_str(), err, (long)TempMaxMem(&grow) / 1024, TempFreeMem() / 1024);
        } else {
            std::snprintf(text, sizeof text, "%s didn't launch (error %d).", fromPascal(name).c_str(), err);
        }
        reply(fourCC("FAIL"), text);
        return;
    }
    mLaunched = pb.launchProcessSN;
    mHasLaunched = true;
    mNote(("Launched " + fromPascal(name) + ".").c_str());
    reply(fourCC("OKAY"), "");
}

// Where an alias to Chicago Link goes so it opens when the Mac starts up.
bool LinkHost::startupAlias(FSSpec& alias) {
    short vRefNum = 0;
    long dirID = 0;
    if (FindFolder(kOnSystemDisk, kStartupFolderType, true, &vRefNum, &dirID) != noErr) return false;
    OSErr err = FSMakeFSSpec(vRefNum, dirID, mSelf.name, &alias);
    return err == noErr || err == fnfErr;
}

// STRT: an alias to this copy in the Startup Items folder, or none, so the
// Mac (an emulator, say) has Chicago Link whenever it starts.
void LinkHost::startAtBoot(bool on) {
    FSSpec alias;
    if (!mSelf.name[0] || !startupAlias(alias)) {
        reply(fourCC("FAIL"), "The System Folder has no Startup Items folder.");
        return;
    }
    FSpDelete(&alias);
    if (!on) {
        mNote("Beige Link won't open at startup.");
        reply(fourCC("OKAY"), "");
        return;
    }
    AliasHandle record = nullptr;
    OSErr err = NewAlias(nullptr, &mSelf, &record);
    if (err == noErr) {
        FSpCreateResFile(&alias, 'ChLk', 'adrp', smSystemScript);
        err = ResError();
    }
    if (err == noErr) {
        short file = FSpOpenResFile(&alias, fsRdWrPerm);
        err = file == -1 ? ResError() : noErr;
        if (err == noErr) {
            AddResource(reinterpret_cast<Handle>(record), 'alis', 0, "\p");
            err = ResError();
            if (err == noErr) record = nullptr;  // the file has it now
            CloseResFile(file);
        }
    }
    if (record) DisposeHandle(reinterpret_cast<Handle>(record));
    if (err == noErr) {
        FInfo info;
        if (FSpGetFInfo(&alias, &info) == noErr) {
            info.fdFlags = (info.fdFlags | 0x8000) & ~kHasBeenInited;  // kIsAlias
            FSpSetFInfo(&alias, &info);
        }
    }
    if (err != noErr) {
        FSpDelete(&alias);
        char text[80];
        std::snprintf(text, sizeof text, "Couldn't make the alias in Startup Items (error %d).", err);
        reply(fourCC("FAIL"), text);
        return;
    }
    mNote("Beige Link will open at startup.");
    reply(fourCC("OKAY"), "");
}

// Asks the Finder to restart, as Special › Restart does: each app is asked
// to quit first, and one that won't stops it.
void LinkHost::restart() {
    OSType finder = 'MACS';
    AEAddressDesc target;
    AppleEvent event, answer;
    OSErr err = AECreateDesc(typeApplSignature, &finder, sizeof finder, &target);
    if (err == noErr) {
        err = AECreateAppleEvent('FNDR', 'rest', &target, kAutoGenerateReturnID, kAnyTransactionID, &event);
        if (err == noErr) {
            err = AESend(&event, &answer, kAENoReply, kAENormalPriority, kAEDefaultTimeout, nullptr, nullptr);
            AEDisposeDesc(&event);
        }
        AEDisposeDesc(&target);
    }
    char text[80];
    if (err == noErr) std::snprintf(text, sizeof text, "Restarting, as Code Beige asked.");
    else std::snprintf(text, sizeof text, "Couldn't ask the Finder to restart (error %d).", err);
    mNote(text);
}

// Asks the Finder to open an app, as a double-click does.
OSErr LinkHost::openWithFinder(const FSSpec& app) {
    OSType finder = 'MACS';
    AEAddressDesc target;
    AppleEvent event, answer;
    AliasHandle alias = nullptr;
    FSSpec spec = app;
    OSErr err = NewAlias(nullptr, &spec, &alias);
    if (err != noErr) return err;
    err = AECreateDesc(typeApplSignature, &finder, sizeof finder, &target);
    if (err == noErr) {
        err = AECreateAppleEvent(kCoreEventClass, kAEOpenDocuments, &target, kAutoGenerateReturnID, kAnyTransactionID,
                                 &event);
        if (err == noErr) {
            AEDescList items;
            err = AECreateList(nullptr, 0, false, &items);
            if (err == noErr) {
                HLock(reinterpret_cast<Handle>(alias));
                err = AEPutPtr(&items, 0, typeAlias, *alias, GetHandleSize(reinterpret_cast<Handle>(alias)));
                if (err == noErr) err = AEPutParamDesc(&event, keyDirectObject, &items);
                AEDisposeDesc(&items);
            }
            if (err == noErr) err = AESend(&event, &answer, kAENoReply, kAENormalPriority, kAEDefaultTimeout, nullptr, nullptr);
            AEDisposeDesc(&event);
        }
        AEDisposeDesc(&target);
    }
    DisposeHandle(reinterpret_cast<Handle>(alias));
    return err;
}

void LinkHost::quit(const std::vector<char>& p) {
    uint32_t creator = read32(p, 0);
    ProcessSerialNumber psn;
    if (!findProcess(creator, psn)) {
        reply(fourCC("OKAY"), "not running");
        return;
    }
    // Apps that can't run in the background only get events, Quit
    // included, while they're in front.
    SetFrontProcess(&psn);
    AEAddressDesc target;
    AppleEvent event, answer;
    OSErr err = AECreateDesc(typeProcessSerialNumber, &psn, sizeof psn, &target);
    if (err == noErr) {
        err = AECreateAppleEvent(kCoreEventClass, kAEQuitApplication, &target, kAutoGenerateReturnID,
                                 kAnyTransactionID, &event);
        if (err == noErr) {
            err = AESend(&event, &answer, kAENoReply, kAENormalPriority, kAEDefaultTimeout, nullptr, nullptr);
            AEDisposeDesc(&event);
        }
        AEDisposeDesc(&target);
    }
    if (err != noErr) {
        char text[120];
        std::snprintf(text, sizeof text,
                      "Couldn't ask it to quit (error %d). Apps built before Beige Link don't take Quit events.", err);
        reply(fourCC("FAIL"), text);
        return;
    }
    mQuitting = true;
    mQuitTarget = psn;
    mQuitDeadline = TickCount() + 20 * 60;
}

void LinkHost::pollQuit() {
    if (!processExists(mQuitTarget)) {
        mQuitting = false;
        reply(fourCC("OKAY"), "quit");
        return;
    }
    if (TickCount() > mQuitDeadline) {
        mQuitting = false;
        reply(fourCC("FAIL"), "It didn't quit within 20 seconds. It may be showing an alert, or ignore Quit events.");
    }
}

void LinkHost::pollLaunched() {
    if (!mHasLaunched || TickCount() < mNextProcessCheck) return;
    mNextProcessCheck = TickCount() + 30;
    if (processExists(mLaunched)) return;
    mHasLaunched = false;
    // One last read, for whatever it logged on the way out.
    mNextLogCheck = 0;
    pollLog();
    mServer.send(fourCC("EXIT"), nullptr, 0);
    mNote("The app quit.");
}

// MARK: - Updating Chicago Link

// Replaces this app with a copy Code Beige sent to Beige Builds. A running
// app's file can't be deleted, but it can be renamed: this one becomes
// "Chicago Link (old)", the new copy moves into its place under its name,
// launches, and this one quits. The new one listens once the port is free,
// and deletes the old copy when it starts. On a Mac without room for both,
// this one quits first and the Finder opens the new one.
void LinkHost::update(const std::vector<char>& p) {
    unsigned char name[64];
    if (!readName(p, 0, name) || !mSelf.name[0]) {
        reply(fourCC("FAIL"), "Update needs the new copy's name in Beige Builds.");
        return;
    }
    FSSpec incoming;
    if (FSMakeFSSpec(mVRefNum, mDirID, name, &incoming) != noErr) {
        reply(fourCC("FAIL"), fromPascal(name) + " isn't in Beige Builds.");
        return;
    }
    char text[120];
    HDelete(mSelf.vRefNum, mSelf.parID, kOldName);
    OSErr err = HRename(mSelf.vRefNum, mSelf.parID, mSelf.name, kOldName);
    if (err != noErr) {
        std::snprintf(text, sizeof text, "Couldn't rename this copy out of the way (error %d).", err);
        reply(fourCC("FAIL"), text);
        return;
    }
    CMovePBRec move;
    std::memset(&move, 0, sizeof move);
    move.ioNamePtr = name;
    move.ioVRefNum = mVRefNum;
    move.ioDirID = mDirID;
    move.ioNewDirID = mSelf.parID;
    err = PBCatMoveSync(&move);
    if (err == noErr) err = HRename(mSelf.vRefNum, mSelf.parID, name, mSelf.name);
    FSSpec replacement;
    ProcessSerialNumber launched = {0, 0};
    if (err == noErr) err = FSMakeFSSpec(mSelf.vRefNum, mSelf.parID, mSelf.name, &replacement);
    if (err == noErr) {
        LaunchParamBlockRec pb;
        std::memset(&pb, 0, sizeof pb);
        pb.launchBlockID = extendedBlock;
        pb.launchEPBLength = extendedBlockLen;
        pb.launchControlFlags = launchContinue | kLaunchNoFileFlags | kLaunchDontSwitch;
        pb.launchAppSpec = &replacement;
        err = LaunchApplication(&pb);
        launched = pb.launchProcessSN;
    }
    if (err == memFullErr) {
        mNote("Updated. This copy quits to make room, and the Finder opens the new one.");
        reply(fourCC("OKAY"), "");
        mHandOff = replacement;
        mHandOffAt = TickCount() + 60;
        return;
    }
    if (err != noErr) {
        // Put this copy back, so the Mac still has a working Chicago Link.
        HDelete(mSelf.vRefNum, mSelf.parID, mSelf.name);
        HRename(mSelf.vRefNum, mSelf.parID, kOldName, mSelf.name);
        std::snprintf(text, sizeof text, "The update didn't start (error %d); kept this copy.", err);
        reply(fourCC("FAIL"), text);
        return;
    }
    mNote("Updated. The new copy takes over in a moment.");
    reply(fourCC("OKAY"), "");
    // Quit in three seconds, unless the new copy has gone by then (crashed,
    // or couldn't get its memory): then this copy puts itself back.
    mReplacement = launched;
    mQuitAt = TickCount() + 180;
}

// The new copy didn't survive its start: take this copy's place back.
void LinkHost::restoreAfterFailedUpdate() {
    mQuitAt = 0;
    HDelete(mSelf.vRefNum, mSelf.parID, mSelf.name);
    HRename(mSelf.vRefNum, mSelf.parID, kOldName, mSelf.name);
    mNote("The new Beige Link didn't start, so this one carries on.");
}

// MARK: - Logs

void LinkHost::pollLog() {
    if (!mSendingLogs || !mDirID || TickCount() < mNextLogCheck) return;
    mNextLogCheck = TickCount() + 20;
    short refNum = 0;
    if (HOpenDF(mVRefNum, mDirID, kLogFile, fsRdPerm, &refNum) != noErr) return;
    long end = 0;
    GetEOF(refNum, &end);
    if (end < mLogPosition) mLogPosition = 0;
    char buffer[2048];
    while (end > mLogPosition && mServer.pendingOutput() < 16384) {
        long count = end - mLogPosition;
        if (count > long(sizeof buffer)) count = sizeof buffer;
        SetFPos(refNum, fsFromStart, mLogPosition);
        if (FSRead(refNum, &count, buffer) != noErr && count == 0) break;
        mServer.send(fourCC("LOGL"), buffer, count);
        mLogPosition += count;
    }
    FSClose(refNum);
}

// MARK: - The screen

void LinkHost::watch(const std::vector<char>& p) {
    mWatching = !p.empty() && p[0];
    unsigned short interval = read16(p, 1);
    // Optional fourth byte: send black and white, for slow links.
    mWatchMono = p.size() > 3 && p[3];
    mFrameInterval = interval ? interval : 30;
    mNextFrame = 0;
    // The first frame after a WTCH is always whole.
    mClutSeed = -1;
    if (mShadowHandle) DisposeHandle(mShadowHandle);
    else if (mShadow) DisposePtr(mShadow);
    mShadow = nullptr;
    mShadowHandle = nullptr;
    mShadowSize = 0;
    reply(fourCC("OKAY"), "");
}

// The most a whole screen can take, packed: millions of colours go as three
// planes, and PackBits adds a byte in 128 at worst.
static long packedFrameBytes(const LinkScreenInfo& screen) {
    long row = (long(screen.width) * screen.depth + 7) / 8;
    if (screen.depth == 32) row = long(screen.width) * 3;
    return (row + row / 64 + 8) * screen.height + 4096;
}

void LinkHost::sendFrame(bool full, uint32_t type, bool mono) {
    // The frame and its copy on the way out both live in this partition. When
    // a colour screen's might not fit, it goes dithered to black and white.
    LinkScreenInfo screen;
    if (!mono && currentScreen(screen) && screen.depth > 1) {
        long frame = packedFrameBytes(screen);
        long grow = frame > long(mFrame.capacity()) ? frame - long(mFrame.capacity()) : 0;
        if (grow + frame + 32768 > MaxBlock()) mono = true;
    }
    buildFrame(mFrame, full, type, mono, false);
}

// Builds a frame into `out` and sends it. At interrupt time nothing may be
// allocated, so it gives up (false) if the screen has changed size or depth
// since the event loop last sized the buffers.
template <class Out> bool LinkHost::buildFrame(Out& out, bool full, uint32_t type, bool mono, bool atInterrupt) {
    LinkScreenInfo screen;
    if (atInterrupt) gStage = 2;
    if (!currentScreen(screen)) return false;
    const short width = screen.width;
    const short height = screen.height;
    const short depth = screen.depth;
    const long lineBytes = (long(width) * depth + 7) / 8;

    // Frames diff against the last one sent; a SHOT always sends everything.
    bool diffing = !full;
    if (diffing && mShadowSize != lineBytes * height) {
        if (atInterrupt) return false;
        if (mShadowHandle) DisposeHandle(mShadowHandle);
        else if (mShadow) DisposePtr(mShadow);
        mShadowHandle = nullptr;
        mShadowSize = 0;
        mShadow = NewPtr(lineBytes * height);
        if (!mShadow) {
            // Borrow from the Process Manager's free memory instead.
            OSErr err;
            mShadowHandle = TempNewHandle(lineBytes * height, &err);
            if (mShadowHandle) {
                HLock(mShadowHandle);
                mShadow = *mShadowHandle;
            }
        }
        if (mShadow) mShadowSize = lineBytes * height;
        full = true;
    }
    if (!mShadow) diffing = false;
    if (diffing && mShadowStale) full = true;

    // Black and white: each pixel's brightness against a 4x4 ordered dither,
    // so greys and colours still read. A fraction of the bytes of colour.
    const bool toMono = mono && depth > 1;
    const short outDepth = toMono ? 1 : depth;
    const long outBytes = (long(width) * outDepth + 7) / 8;
    CTabHandle colors = screen.colors;
    unsigned char brightness[256];
    if (toMono && depth <= 8) {
        const int last = (1 << depth) - 1;
        for (int i = 0; i <= last; ++i) {
            if (colors && i <= (**colors).ctSize) {
                const RGBColor& rgb = (**colors).ctTable[i].rgb;
                brightness[i] = static_cast<unsigned char>(((rgb.red >> 8) * 77 + (rgb.green >> 8) * 151 + (rgb.blue >> 8) * 28) >> 8);
            } else {
                brightness[i] = static_cast<unsigned char>(255 - i * 255 / last);
            }
        }
    }
    long seed = (depth <= 8 && colors) ? (**colors).ctSeed : 0;
    bool sendColors = !toMono && depth <= 8 && colors && (full || !diffing || seed != mClutSeed);
    mClutSeed = seed;

    out.clear();
    put16(out, width);
    put16(out, height);
    put16(out, outDepth);
    uint16_t flags = (full || !diffing ? kFrameFull : 0) | (sendColors ? kFrameColors : 0) | (outDepth == 32 ? kFramePlanar : 0);
    put16(out, flags);
    if (sendColors) {
        short count = (**colors).ctSize + 1;
        put16(out, count);
        for (short i = 0; i < count; ++i) {
            const RGBColor& rgb = (**colors).ctTable[i].rgb;
            out.push_back(char(rgb.red >> 8));
            out.push_back(char(rgb.green >> 8));
            out.push_back(char(rgb.blue >> 8));
        }
    }
    size_t bandCountAt = out.size();
    put16(out, 0);
    uint16_t bands = 0;

    // Rows are copied out of the screen one at a time (see fetchRow), then
    // compared and packed from the copy.
    const bool planes = depth == 32 && !toMono;
    if (!atInterrupt) {
        if (mLine.size() < size_t(lineBytes)) mLine.resize(lineBytes);
        if (planes && mPlanar.size() < size_t(width) * 3) mPlanar.resize(size_t(width) * 3);
        if (toMono && mMonoLine.size() < size_t(outBytes)) mMonoLine.resize(outBytes);
    } else if (mLine.size() < size_t(lineBytes) || (planes && mPlanar.size() < size_t(width) * 3) ||
               (toMono && mMonoLine.size() < size_t(outBytes))) {
        return false;
    }
    std::vector<unsigned char>& line = mLine;
    std::vector<unsigned char>& planar = mPlanar;
    std::vector<unsigned char>& monoLine = mMonoLine;
    static const unsigned char kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    auto changed = [&](short row) {
        if (!diffing || full) return true;
        fetchRow(screen, row, line.data(), lineBytes);
        return std::memcmp(line.data(), mShadow + row * lineBytes, lineBytes) != 0;
    };

    // A frame (and its copy in the send queue) must fit in free memory: a
    // failed allocation would end the app. At interrupt time it must fit the
    // buffer, with room for a row past the limit. Rows past it stay
    // "changed" and go in the next frame.
    size_t rowMost = planes ? size_t(width) * 3 : size_t(outBytes);
    rowMost += rowMost / 64 + 8;
    // The fixed buffer never grows, whenever it's built.
    constexpr bool fixed = std::is_same<Out, FixedBuffer>::value;
    size_t budget = size_t(FreeMem()) / 3;
    if (atInterrupt || fixed) budget = out.capacity() > 2 * rowMost + 64 ? out.capacity() - 2 * rowMost - 64 : 0;

    short y = 0;
    while (y < height && out.size() < budget) {
        if (!changed(y)) {
            ++y;
            continue;
        }
        // A band runs on through unchanged gaps of up to 3 rows.
        short top = y;
        short last = y;
        for (short next = y + 1; next < height && next <= last + 4; ++next) {
            if (changed(next)) last = next;
        }
        put16(out, top);
        size_t rowsAt = out.size();
        put16(out, last - top + 1);
        for (short row = top; row <= last; ++row) {
            if (out.size() >= budget) {
                last = row - 1;
                break;
            }
            fetchRow(screen, row, line.data(), lineBytes);
            if (mShadow && diffing) std::memcpy(mShadow + row * lineBytes, line.data(), lineBytes);
            size_t lengthAt = out.size();
            put16(out, 0);
            if (toMono) {
                std::memset(monoLine.data(), 0, outBytes);
                const unsigned char* dither = kBayer[row & 3];
                for (short x = 0; x < width; ++x) {
                    int value;
                    if (depth == 32) {
                        value = (line[x * 4 + 1] * 77 + line[x * 4 + 2] * 151 + line[x * 4 + 3] * 28) >> 8;
                    } else if (depth == 16) {
                        unsigned v = (unsigned(line[2 * x]) << 8) | line[2 * x + 1];
                        value = (int((v >> 10) & 31) * 77 + int((v >> 5) & 31) * 151 + int(v & 31) * 28) * 255 / (31 * 256);
                    } else {
                        const int perByte = 8 / depth;
                        const int index = (line[x / perByte] >> ((perByte - 1 - x % perByte) * depth)) & ((1 << depth) - 1);
                        value = brightness[index];
                    }
                    if (value < dither[x & 3] * 16 + 8) monoLine[x >> 3] |= static_cast<unsigned char>(0x80 >> (x & 7));
                }
                packBits(monoLine.data(), outBytes, out);
            } else if (depth == 32) {
                // As three planes, red then green then blue, so flat colour packs into runs.
                for (short x = 0; x < width; ++x) {
                    planar[x] = line[x * 4 + 1];
                    planar[width + x] = line[x * 4 + 2];
                    planar[2 * width + x] = line[x * 4 + 3];
                }
                packBits(planar.data(), width * 3, out);
            } else {
                packBits(line.data(), lineBytes, out);
            }
            put16At(out, lengthAt, uint16_t(out.size() - lengthAt - 2));
        }
        put16At(out, rowsAt, uint16_t(last - top + 1));
        if (last >= top) ++bands;
        else out.resize(rowsAt - 2);
        y = last + 1;
    }
    // Nothing moved: no frame at all, except for a SHOT.
    if (atInterrupt) gStage = 4;
    if (bands == 0 && type == fourCC("FRAM")) return true;
    put16At(out, bandCountAt, bands);
    if (atInterrupt) gStage = 5;
    if (atInterrupt || fixed) {
        if (!mServer.sendNow(type, out.data(), out.size())) {
            // The shadow took rows that never went.
            if (diffing) mShadowStale = true;
            return false;
        }
    } else {
        mServer.send(type, out.data(), out.size());
    }
    if (diffing && full) mShadowStale = false;
    return true;
}

// MARK: - Frames at interrupt time

// Memory for frames built at interrupt time, from the Process Manager's
// free memory where there is some, and the row buffers sized for the screen.
void LinkHost::prepareInterruptFrames() {
    LinkScreenInfo screen;
    if (currentScreen(screen)) {
        long lineBytes = (long(screen.width) * screen.depth + 7) / 8;
        if (mLine.size() < size_t(lineBytes)) mLine.resize(lineBytes);
        if (mPlanar.size() < size_t(screen.width) * 3) mPlanar.resize(size_t(screen.width) * 3);
        if (mMonoLine.size() < size_t(screen.width + 7) / 8) mMonoLine.resize(size_t(screen.width + 7) / 8);
    }
    if (mInterruptOut.capacity()) return;
    // Enough for a whole screen, and at most 1.5 MB. A frame that doesn't
    // fit goes the usual way instead, so a small Mac keeps its memory.
    long wanted = 1536L * 1024;
    if (currentScreen(screen) && packedFrameBytes(screen) < wanted) wanted = packedFrameBytes(screen);
    // From this partition when it has plenty to spare (a black-and-white
    // screen's frames): a locked block in the Process Manager's memory stays
    // where it lands, and one that lands between apps can leave no gap big
    // enough for the next app, with megabytes free in all.
    long spare = FreeMem() / 4;
    if (spare >= wanted) {
        mInterruptPtr = NewPtr(wanted);
        if (mInterruptPtr) {
            mInterruptOut.attach(mInterruptPtr, wanted);
            return;
        }
    }
    OSErr err;
    spare = TempFreeMem() / 4;
    long size = spare < wanted ? spare : wanted;
    if (size >= 32768) {
        mInterruptHandle = TempNewHandle(size, &err);
        if (mInterruptHandle) {
            HLock(mInterruptHandle);
            mInterruptOut.attach(*mInterruptHandle, size);
            return;
        }
    }
    spare = FreeMem() / 4;
    size = spare < wanted ? spare : wanted;
    if (size < 16384) return;
    mInterruptPtr = NewPtr(size);
    if (mInterruptPtr) mInterruptOut.attach(mInterruptPtr, size);
}

void LinkHost::releaseInterruptFrames() {
    // A deferred task may be about to use the buffer, or MacTCP still be
    // sending from it until the connection's abort completes.
    unsigned long until = TickCount() + 60;
    while ((gFrameQueued || mServer.sendingNow()) && TickCount() < until) {
    }
    mInterruptOut.attach(nullptr, 0);
    if (mInterruptHandle) DisposeHandle(mInterruptHandle);
    if (mInterruptPtr) DisposePtr(mInterruptPtr);
    mInterruptHandle = nullptr;
    mInterruptPtr = nullptr;
}

bool LinkHost::wantsInterruptFrame(unsigned long now) {
    if (!mInterruptOut.capacity() || !mServer.canSendNow()) return false;
    if (gShotsArrived != gShotsAnswered) return true;
    return mWatching && now >= mNextFrame;
}

void LinkHost::interruptFrame() {
    gStage = 1;
    if (gShotsArrived != gShotsAnswered) {
        bool sent = buildFrame(mInterruptOut, true, fourCC("SCRN"), gShotMono, true);
        if (sent) gFramesSent = gFramesSent + 1;
        else gFramesFailed = gFramesFailed + 1;
        gStage = 9;
        if (sent) {
            gShotsAnswered = gShotsAnswered + 1;
            gShotsAnsweredEarly = gShotsAnsweredEarly + 1;
        }
        return;
    }
    if (!mWatching) return;
    mNextFrame = LMGetTicks() + mFrameInterval;
    if (buildFrame(mInterruptOut, false, fourCC("FRAM"), mWatchMono, true)) gFramesSent = gFramesSent + 1;
    else gFramesFailed = gFramesFailed + 1;
    gStage = 9;
}

// MARK: - Clicks and keys

void LinkHost::click(const std::vector<char>& p) {
    Point where;
    where.h = short(read16(p, 0));
    where.v = short(read16(p, 2));
    int clicks = p.size() > 4 ? uint8_t(p[4]) : 1;
    short modifiers = short(read16(p, 5));
    unsigned long at = TickCount();
    mInput.push_back({at, nullEvent, 0, modifiers, where});
    // A few ticks so the cursor has moved before the press. Each press and
    // release are queued together: apps track a press in a loop that waits
    // for the button to come up without yielding, so a release posted later
    // would never come and the Mac would hang. With the release already
    // queued, StillDown() is false at once and the click lands where the
    // pointer is.
    at += 3;
    for (int i = 0; i < clicks; ++i) {
        mInput.push_back({at, mouseDown, 0, modifiers, where});
        mInput.push_back({at, mouseUp, 0, modifiers, where});
        at += 8;
    }
    mInputPending = true;
}

// MARK: - The clipboard

// Text from Chicago's Mac, so ⌘V pastes it here. Apps built with the Classic
// SDK read the clipboard as they paste (TEFromScrap); others read it when
// they next come to the front.
void LinkHost::putClipboard(const std::vector<char>& p) {
    ZeroScrap();
    long result = PutScrap(long(p.size()), 'TEXT', p.empty() ? (Ptr)"" : (Ptr)&p[0]);
    if (result == noErr) {
        reply(fourCC("OKAY"), "");
    } else {
        char text[64];
        std::snprintf(text, sizeof text, "PutScrap failed (%ld).", result);
        reply(fourCC("FAIL"), text);
    }
}

void LinkHost::sendClipboard() {
    Handle text = NewHandle(0);
    long offset = 0;
    long length = text ? GetScrap(text, 'TEXT', &offset) : memFullErr;
    std::string clipboard;
    if (length > 0) {
        HLock(text);
        clipboard.assign(*text, size_t(length));
        HUnlock(text);
    }
    if (text) DisposeHandle(text);
    reply(fourCC("CLIP"), clipboard);
}

void LinkHost::type(const std::vector<char>& p) {
    short modifiers = short(read16(p, 0));
    unsigned long at = TickCount();
    Point nowhere = {0, 0};
    for (size_t i = 2; i < p.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(p[i]);
        long message = c | (long(keyCode(c)) << 8);
        mInput.push_back({at, keyDown, message, modifiers, nowhere});
        mInput.push_back({at + 1, keyUp, message, modifiers, nowhere});
        at += 3;
    }
    mInputPending = true;
}

void LinkHost::pollInput() {
    unsigned long now = TickCount();
    size_t done = 0;
    while (done < mInput.size() && mInput[done].at <= now) {
        const InputStep& step = mInput[done++];
        if (step.what == nullEvent) {
            moveMouse(step.where);
            continue;
        }
        if (step.what == mouseDown || step.what == mouseUp) {
            moveMouse(step.where);
            // The button never reads as held; see click().
            setButton(false);
        }
        EvQElPtr element = nullptr;
        if (linkPPostEvent(step.what, step.message, &element) == noErr && element) {
            element->evtQModifiers = step.modifiers | (step.what == mouseUp ? btnState : 0);
            if (step.what == mouseDown || step.what == mouseUp) element->evtQWhere = step.where;
        }
    }
    if (done) mInput.erase(mInput.begin(), mInput.begin() + done);
    // The reply waits until the clicks and keys are in, so a screenshot
    // Chicago takes next shows their result.
    if (mInputPending && mInput.empty()) {
        mInputPending = false;
        reply(fourCC("OKAY"), "");
    }
}
