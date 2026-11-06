#pragma once

/*
 * LinkServer - one TCP connection at a time from Code Beige, over MacTCP.
 *
 * MacTCP is the oldest TCP interface, so the same code runs on System 7 with
 * MacTCP, on Mac OS 8 and 9 with Open Transport (which still answers MacTCP
 * calls), and in Mac OS X's Classic. Every call is asynchronous, so the Mac
 * keeps running while data moves.
 *
 * Receiving finishes at interrupt time, in MacTCP's completion routine: an
 * app tracking the mouse (a menu, a drag) doesn't yield, so Beige Link
 * gets no time until the button comes up, yet the pointer has to move and
 * the button has to come up meanwhile. Each message's type and first bytes
 * go to an interrupt handler as they arrive; idle() collects the rest.
 *
 * Messages in both directions are a four-character type, a 32-bit big-endian
 * length, and that many bytes. See PROTOCOL.md.
 */

#include <MacTCP.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

class LinkServer {
public:
    struct Message {
        uint32_t type = 0;
        std::vector<char> payload;
    };

    enum class State { Off, Listening, Connected, Closing };

    LinkServer();
    ~LinkServer();

    // Opens MacTCP and starts listening. Returns its error, or noErr.
    short start(unsigned short port);
    void stop();
    // Moves calls along: accepts, receives and sends.
    void idle();

    State state() const { return mState; }
    unsigned long localAddress() const { return mLocalAddress; }
    unsigned long remoteAddress() const { return mRemoteAddress; }
    unsigned short port() const { return mPort; }

    // The next whole message from Code Beige, if one has arrived. MOUS
    // messages are handled at interrupt time and never come out here.
    bool nextMessage(Message& message);

    // Called at interrupt time as each message arrives, with its type and up
    // to kPeekBytes of its payload; type 0 when the connection ends. It may
    // not allocate memory or call anything that might.
    static const size_t kPeekBytes = 16;
    using InterruptHandler = void (*)(uint32_t type, const unsigned char* payload, size_t length);
    void setInterruptHandler(InterruptHandler handler) { mInterruptHandler = handler; }

    // Interrupt time: whether sendNow() can go, and a whole message sent
    // straight from `bytes`, which must stay put until canSendNow() again.
    // Only while nothing else is being sent, so messages never interleave.
    // It goes in pieces, each started by the last one's completion routine.
    bool canSendNow();
    bool sendNow(uint32_t type, const char* bytes, size_t length);
    bool sendingNow() const { return mDirectActive; }

    void send(uint32_t type, const void* bytes, size_t length);
    void send(uint32_t type, const std::vector<char>& payload) {
        send(type, payload.empty() ? nullptr : payload.data(), payload.size());
    }
    // Bytes queued but not yet handed to MacTCP; callers hold back frames
    // and logs while this is high.
    size_t pendingOutput() const {
        return mOut.size() - mOutStart + (mSending ? mSendLength : 0) + (mDirectActive ? mDirectTotal - mDirectAt : 0);
    }

    // Problems worth showing in the window.
    void setNote(std::function<void(const char*)> note) { mNote = std::move(note); }

    // Set once per change, cleared when read.
    bool takeConnected() { bool was = mJustConnected; mJustConnected = false; return was; }
    bool takeDisconnected() { bool was = mJustDisconnected; mJustDisconnected = false; return was; }

private:
    void listen();
    void receive();
    static void receiveCompleted(TCPiopb* pb);
    static void sendCompleted(TCPiopb* pb);
    void sendDirectPiece();
    void receivedAtInterrupt();
    void parse(const unsigned char* bytes, long count);
    long ringFree() const;
    void drainRing();
    void pumpSend();
    void drop();
    void prepare(TCPiopb& pb, short csCode);
    bool freshStream();
    void note(const char* text);

    static const long kReceiveBufferSize = 16384;
    static const long kRingSize = 32768;
    static const long kReadSize = 8192;
    static const size_t kSendChunk = 8192;
    static const uint32_t kMaxMessage = 1024L * 1024L;

    State mState = State::Off;
    short mDriver = 0;
    StreamPtr mStream = nullptr;
    Ptr mStreamBuffer = nullptr;
    unsigned short mPort = 0;
    unsigned long mLocalAddress = 0;
    unsigned long mRemoteAddress = 0;
    unsigned long mRetryAt = 0;
    unsigned long mClosingSince = 0;
    int mListenFailures = 0;
    std::function<void(const char*)> mNote;

    TCPiopb mOpenPB;
    TCPiopb mReceivePB;
    TCPiopb mSendPB;
    volatile bool mReceiving = false;
    volatile OSErr mReceiveError = noErr;
    volatile bool mSending = false;
    size_t mSendLength = 0;
    wdsEntry mWDS[2];
    // sendNow(): the header and the bytes, as one stream of pieces.
    static const size_t kDirectPiece = 16384;
    char mDirectHeader[8];
    const char* mDirectBytes = nullptr;
    size_t mDirectTotal = 0;  // with the header
    volatile size_t mDirectAt = 0;
    size_t mDirectPieceLength = 0;
    volatile bool mDirectActive = false;
    wdsEntry mDirectWDS[3];
    InterruptHandler mInterruptHandler = nullptr;

    // Bytes received at interrupt time, waiting for idle(). The completion
    // routine only moves mRingHead and idle() only mRingTail.
    char* mRing = nullptr;
    volatile long mRingHead = 0;
    volatile long mRingTail = 0;
    // Where the interrupt-time reading has got to in the current message.
    unsigned char mParseHeader[8];
    short mParseHeaderCount = 0;
    uint32_t mParseType = 0;
    uint32_t mParseLength = 0;
    uint32_t mParseRemaining = 0;
    unsigned char mParsePayload[kPeekBytes];
    size_t mParseCount = 0;
    char mReadBuffer[kReadSize];
    char mSendBuffer[kSendChunk];

    std::vector<char> mIn;
    std::vector<char> mOut;
    size_t mOutStart = 0;

    bool mJustConnected = false;
    bool mJustDisconnected = false;
};

// Four-character codes as integers, the way the Toolbox writes OSTypes.
constexpr uint32_t fourCC(const char (&code)[5]) {
    return (uint32_t(uint8_t(code[0])) << 24) | (uint32_t(uint8_t(code[1])) << 16) |
           (uint32_t(uint8_t(code[2])) << 8) | uint32_t(uint8_t(code[3]));
}
