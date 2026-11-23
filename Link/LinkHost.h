#pragma once

/*
 * LinkHost - what Code Beige can ask this Mac to do over a LinkServer
 * connection: take an app, quit and launch it, list processes, pass on the
 * app's debug log, send the screen, click or type, and look after its
 * files. See PROTOCOL.md.
 */

#include "LinkServer.h"

#include <Files.h>
#include <Processes.h>

#include <functional>
#include <string>
#include <vector>

class LinkHost {
public:
    // Something worth showing in the window's activity list.
    using Note = std::function<void(const char*)>;

    explicit LinkHost(Note note) : mNote(std::move(note)) {}

    bool start();
    void stop();
    void idle();

    // One line for the window: what the link is doing.
    std::string status() const;
    // The builds folder and port, for the window's second line.
    std::string address() const;
    bool busy() const { return mServer.state() == LinkServer::State::Connected; }
    // Set after an update has launched its replacement.
    bool shouldQuit() const { return mShouldQuit; }

    // The event loop calls this around WaitNextEvent. While another app
    // keeps the Mac from coming back (tracking a menu or a drag), frames and
    // screenshots go out at interrupt time instead.
    static void yielding(bool yielded);

    // A buffer that never allocates, for frames built at interrupt time.
    class FixedBuffer {
    public:
        void attach(char* data, size_t capacity) { mData = data; mCapacity = capacity; mSize = 0; }
        void clear() { mSize = 0; }
        size_t size() const { return mSize; }
        size_t capacity() const { return mCapacity; }
        char* data() { return mData; }
        char* end() { return mData + mSize; }
        char& operator[](size_t i) { return mData[i]; }
        void push_back(char c) { if (mSize < mCapacity) mData[mSize++] = c; }
        void resize(size_t n) { if (n <= mCapacity) mSize = n; }
        template <class It> void insert(char*, It first, It last) {
            while (first != last && mSize < mCapacity) mData[mSize++] = char(*first++);
        }

    private:
        char* mData = nullptr;
        size_t mCapacity = 0;
        size_t mSize = 0;
    };

private:
    void handle(LinkServer::Message& message);
    void reply(uint32_t type, const std::string& text);

    void hello();
    void processes();
    void beginFile(const std::vector<char>& payload);
    void appendFile(short refNum, const std::vector<char>& payload);
    void finishFile();
    void launch(const std::vector<char>& payload);
    void quit(const std::vector<char>& payload);
    void restart();
    OSErr openWithFinder(const FSSpec& app);
    bool startupAlias(FSSpec& alias);
    void startAtBoot(bool on);
    void pollQuit();
    void pollLaunched();
    void pollLog();
    void watch(const std::vector<char>& payload);
    void sendFrame(bool full, uint32_t type, bool mono);
    template <class Out> bool buildFrame(Out& out, bool full, uint32_t type, bool mono, bool atInterrupt);
    void prepareInterruptFrames();
    void releaseInterruptFrames();
    bool wantsInterruptFrame(unsigned long now);
    void interruptFrame();
    static void interruptMessage(uint32_t type, const unsigned char* payload, size_t length);
    static void timerFired();
    static void frameTaskFired();
    void click(const std::vector<char>& payload);
    void type(const std::vector<char>& payload);
    void putClipboard(const std::vector<char>& payload);
    void sendClipboard();
    void pollInput();
    void closeIncoming();
    void update(const std::vector<char>& payload);
    void restoreAfterFailedUpdate();

    // The Mac's files (LinkFiles.cpp).
    void listFolder(const std::vector<char>& payload);
    void makeFolder(const std::vector<char>& payload);
    void renameItem(const std::vector<char>& payload);
    void moveItem(const std::vector<char>& payload);
    void copyItemTo(const std::vector<char>& payload);
    void trashItem(const std::vector<char>& payload);
    void readItem(const std::vector<char>& payload);
    void checksumItem(const std::vector<char>& payload);
    bool uploadFolder(const std::vector<char>& payload, size_t at);
    bool isProtected(const FSSpec& spec);
    bool changeableItem(const std::string& path, const char* what, FSSpec& spec);

    LinkServer mServer;
    Note mNote;

    // This app's own file, and when to quit after an update.
    FSSpec mSelf = {0, 0, {0}};
    unsigned long mQuitAt = 0;
    ProcessSerialNumber mReplacement = {0, 0};
    // Or, without room for both copies, the new one for the Finder to open.
    FSSpec mHandOff = {0, 0, {0}};
    unsigned long mHandOffAt = 0;
    bool mShouldQuit = false;
    bool mOldCopyPending = false;
    unsigned long mNextOldCopyCheck = 0;

    // "Beige Builds", beside this app.
    short mVRefNum = 0;
    long mDirID = 0;

    // The app being received.
    short mDataRef = 0;
    short mRsrcRef = 0;
    OSErr mFileError = noErr;
    unsigned char mFileName[64] = {0};
    uint32_t mFileType = 0;
    uint32_t mFileCreator = 0;
    uint16_t mFinderFlags = 0;
    long mFileBytes = 0;
    // Where it goes: Beige Builds, or a System Folder folder.
    short mFileVRefNum = 0;
    long mFileDirID = 0;
    std::string mFileFolder;
    // When to ask the Finder to restart, after an RSTR.
    unsigned long mRestartAt = 0;
    // When to try MacTCP again, after it wouldn't start.
    unsigned long mRetryStartAt = 0;

    // The app last launched, to notice it quitting.
    ProcessSerialNumber mLaunched = {0, 0};
    bool mHasLaunched = false;
    unsigned long mNextProcessCheck = 0;

    // A Quit sent, waiting for the app to go.
    bool mQuitting = false;
    ProcessSerialNumber mQuitTarget = {0, 0};
    unsigned long mQuitDeadline = 0;

    // The launched app's serial_debug.log, read as it grows.
    bool mSendingLogs = false;
    long mLogPosition = 0;
    unsigned long mNextLogCheck = 0;

    // The screen, sent as rows that changed since the last frame.
    bool mWatching = false;
    bool mWatchMono = false;
    unsigned short mFrameInterval = 30;
    unsigned long mNextFrame = 0;
    Ptr mShadow = nullptr;
    Handle mShadowHandle = nullptr;
    long mShadowSize = 0;
    long mClutSeed = -1;
    std::vector<char> mFrame;
    // A row of the screen, and its planar or dithered copy, kept between
    // frames so frames built at interrupt time needn't allocate.
    std::vector<unsigned char> mLine, mPlanar, mMonoLine;
    // Frames built at interrupt time, and the memory behind them.
    FixedBuffer mInterruptOut;
    Handle mInterruptHandle = nullptr;
    Ptr mInterruptPtr = nullptr;
    // Rows the shadow holds that never went out; the next frame is whole.
    bool mShadowStale = false;

    struct InputStep {
        unsigned long at;
        short what;  // nullEvent: move the mouse only
        long message;
        short modifiers;
        Point where;
    };
    std::vector<InputStep> mInput;
    // A CLIK or KEYS waiting for its input to be posted before replying.
    bool mInputPending = false;
};
