#include "LinkServer.h"

#include <Devices.h>
#include <Events.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

// Traces MacTCP calls to "Beige Link Trace" beside the app, for debugging
// on a real Mac. Off unless built with LINK_TRACE.
#ifdef LINK_TRACE
void linkTrace(const char* what, long value) {
    if (FILE* f = std::fopen(":Beige Link Trace", "a")) {
        std::fprintf(f, "%lu %s %ld\n", (unsigned long)TickCount(), what, value);
        std::fclose(f);
    }
}
#else
inline void linkTrace(const char*, long) {}
#endif

namespace {

// How long MacTCP keeps trying to deliver before giving up on Code Beige, in
// seconds: the most it allows. Over a lossy link (an LC III on BlueSCSI
// Wi-Fi) MacTCP backs off between resends, and 30 seconds cut whole-screen
// frames off partway.
const unsigned char kULPTimeout = 255;
// Both the timeout value and its action are given.
const unsigned char kValidity = 0xC0;
const unsigned char kAbortOnTimeout = 1;

uint32_t read32(const char* bytes) {
    const unsigned char* b = reinterpret_cast<const unsigned char*>(bytes);
    return (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | uint32_t(b[3]);
}

void append32(std::vector<char>& out, uint32_t value) {
    out.push_back(char(value >> 24));
    out.push_back(char(value >> 16));
    out.push_back(char(value >> 8));
    out.push_back(char(value));
}

// The one server, for MacTCP's completion routine.
LinkServer* sServer = nullptr;

const uint32_t kMouse = 0x4D4F5553;  // 'MOUS'

} // namespace

LinkServer::LinkServer() {
    std::memset(&mOpenPB, 0, sizeof mOpenPB);
    std::memset(&mReceivePB, 0, sizeof mReceivePB);
    std::memset(&mSendPB, 0, sizeof mSendPB);
}

LinkServer::~LinkServer() { stop(); }

void LinkServer::prepare(TCPiopb& pb, short csCode) {
    std::memset(&pb, 0, sizeof pb);
    pb.ioCRefNum = mDriver;
    pb.tcpStream = mStream;
    pb.csCode = csCode;
    pb.ioResult = inProgress;
}

short LinkServer::start(unsigned short port) {
    mPort = port;
    if (!mRing) mRing = NewPtr(kRingSize);
    if (!mRing) return memFullErr;
    sServer = this;
    OSErr err = OpenDriver("\p.IPP", &mDriver);
    linkTrace("OpenDriver", err);
    if (err != noErr) return err;

    GetAddrParamBlock address;
    std::memset(&address, 0, sizeof address);
    address.ioCRefNum = mDriver;
    address.csCode = ipctlGetAddr;
    if (PBControlSync(reinterpret_cast<ParmBlkPtr>(&address)) == noErr) mLocalAddress = address.ourAddress;

    // MacTCP keeps a pointer to this buffer for the stream's life.
    mStreamBuffer = NewPtr(kReceiveBufferSize);
    if (!mStreamBuffer) return memFullErr;
    TCPiopb create;
    prepare(create, TCPCreate);
    create.csParam.create.rcvBuff = mStreamBuffer;
    create.csParam.create.rcvBuffLen = kReceiveBufferSize;
    err = PBControlSync(reinterpret_cast<ParmBlkPtr>(&create));
    linkTrace("TCPCreate", err);
    if (err != noErr) {
        DisposePtr(mStreamBuffer);
        mStreamBuffer = nullptr;
        return err;
    }
    mStream = create.tcpStream;
    listen();
    return noErr;
}

void LinkServer::listen() {
    // No receive is pending now, so nothing else touches these.
    mRingHead = mRingTail = 0;
    mParseHeaderCount = 0;
    mReceiveError = noErr;
    mDirectActive = false;
    mIn.clear();
    mOut.clear();
    mOutStart = 0;
    mRemoteAddress = 0;
    prepare(mOpenPB, TCPPassiveOpen);
    mOpenPB.csParam.open.ulpTimeoutValue = kULPTimeout;
    mOpenPB.csParam.open.ulpTimeoutAction = kAbortOnTimeout;
    mOpenPB.csParam.open.validityFlags = kValidity;
    // Wait for Code Beige as long as it takes.
    mOpenPB.csParam.open.commandTimeoutValue = 0;
    mOpenPB.csParam.open.localPort = mPort;
    linkTrace("PassiveOpen", PBControlAsync(reinterpret_cast<ParmBlkPtr>(&mOpenPB)));
    mState = State::Listening;
}

void LinkServer::receive() {
    prepare(mReceivePB, TCPRcv);
    mReceivePB.ioCompletion = reinterpret_cast<ProcPtr>(&LinkServer::receiveCompleted);
    mReceivePB.csParam.receive.rcvBuff = mReadBuffer;
    mReceivePB.csParam.receive.rcvBuffLen = kReadSize;
    mReceivePB.csParam.receive.commandTimeoutValue = 0;
    // Before the call: it can complete inside it.
    mReceiving = true;
    PBControlAsync(reinterpret_cast<ParmBlkPtr>(&mReceivePB));
}

// MacTCP calls this with the parameter block on the stack, C style, at
// interrupt time (or deferred-task time under Open Transport).
void LinkServer::receiveCompleted(TCPiopb* pb) {
    if (sServer && pb == &sServer->mReceivePB) sServer->receivedAtInterrupt();
}

void LinkServer::receivedAtInterrupt() {
    if (mReceivePB.ioResult != noErr) {
        mReceiveError = mReceivePB.ioResult;
        mReceiving = false;
        if (mInterruptHandler) mInterruptHandler(0, nullptr, 0);
        return;
    }
    long count = mReceivePB.csParam.receive.rcvBuffLen;
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(mReadBuffer);
    long head = mRingHead;
    for (long i = 0; i < count; ++i) {
        mRing[head] = char(bytes[i]);
        head = (head + 1) % kRingSize;
    }
    mRingHead = head;
    parse(bytes, count);
    mReceiving = false;
    // Room for another read: keep going, even if the app never yields.
    // Otherwise idle() starts the next once it has emptied the ring.
    if (mState == State::Connected && ringFree() >= kReadSize) receive();
}

long LinkServer::ringFree() const {
    long used = (mRingHead - mRingTail + kRingSize) % kRingSize;
    return kRingSize - 1 - used;
}

// Follows message boundaries through the bytes as they arrive, handing each
// message's type and first bytes to the interrupt handler.
void LinkServer::parse(const unsigned char* bytes, long count) {
    long i = 0;
    while (i < count) {
        if (mParseHeaderCount < 8) {
            mParseHeader[mParseHeaderCount++] = bytes[i++];
            if (mParseHeaderCount < 8) continue;
            mParseType = read32(reinterpret_cast<const char*>(mParseHeader));
            mParseLength = read32(reinterpret_cast<const char*>(mParseHeader) + 4);
            mParseRemaining = mParseLength;
            mParseCount = 0;
        } else {
            long take = count - i;
            if (uint32_t(take) > mParseRemaining) take = long(mParseRemaining);
            for (long j = 0; j < take && mParseCount < kPeekBytes; ++j) mParsePayload[mParseCount++] = bytes[i + j];
            i += take;
            mParseRemaining -= uint32_t(take);
        }
        if (mParseHeaderCount == 8 && mParseRemaining == 0) {
            if (mInterruptHandler) mInterruptHandler(mParseType, mParsePayload, mParseCount);
            mParseHeaderCount = 0;
        }
    }
}

void LinkServer::drainRing() {
    long head = mRingHead;
    long tail = mRingTail;
    if (head == tail) return;
    if (head > tail) {
        mIn.insert(mIn.end(), mRing + tail, mRing + head);
    } else {
        mIn.insert(mIn.end(), mRing + tail, mRing + kRingSize);
        mIn.insert(mIn.end(), mRing, mRing + head);
    }
    mRingTail = head;
}

bool LinkServer::canSendNow() {
    if (mState != State::Connected || mDirectActive || mOutStart < mOut.size()) return false;
    if (mSending) {
        // A failed send is for idle() to deal with.
        if (mSendPB.ioResult != noErr) return false;
        mSending = false;
    }
    return true;
}

bool LinkServer::sendNow(uint32_t type, const char* bytes, size_t length) {
    if (!canSendNow()) return false;
    const uint32_t header[2] = {type, uint32_t(length)};
    std::memcpy(mDirectHeader, header, 8);  // big-endian already
    mDirectBytes = bytes;
    mDirectTotal = length + 8;
    mDirectAt = 0;
    mDirectActive = true;
    sendDirectPiece();
    return true;
}

// The next piece of the message sendNow() started: the header and the
// bytes taken as one run, up to kDirectPiece at a time.
void LinkServer::sendDirectPiece() {
    size_t at = mDirectAt;
    size_t piece = mDirectTotal - at > kDirectPiece ? kDirectPiece : mDirectTotal - at;
    int n = 0;
    if (at < 8) {
        size_t fromHeader = 8 - at;
        mDirectWDS[n].length = static_cast<unsigned short>(fromHeader);
        mDirectWDS[n++].ptr = mDirectHeader + at;
        if (piece > fromHeader) {
            mDirectWDS[n].length = static_cast<unsigned short>(piece - fromHeader);
            mDirectWDS[n++].ptr = const_cast<char*>(mDirectBytes);
        }
    } else {
        mDirectWDS[n].length = static_cast<unsigned short>(piece);
        mDirectWDS[n++].ptr = const_cast<char*>(mDirectBytes) + (at - 8);
    }
    mDirectWDS[n].length = 0;
    mDirectWDS[n].ptr = nullptr;
    mDirectPieceLength = piece;
    prepare(mSendPB, TCPSend);
    mSendPB.ioCompletion = reinterpret_cast<ProcPtr>(&LinkServer::sendCompleted);
    mSendPB.csParam.send.ulpTimeoutValue = kULPTimeout;
    mSendPB.csParam.send.ulpTimeoutAction = kAbortOnTimeout;
    mSendPB.csParam.send.validityFlags = kValidity;
    mSendPB.csParam.send.pushFlag = true;
    mSendPB.csParam.send.wdsPtr = reinterpret_cast<Ptr>(mDirectWDS);
    mSendLength = piece;
    mSending = true;
    PBControlAsync(reinterpret_cast<ParmBlkPtr>(&mSendPB));
}

void LinkServer::sendCompleted(TCPiopb* pb) {
    LinkServer* self = sServer;
    if (!self || pb != &self->mSendPB || !self->mDirectActive) return;
    // A failure stays in mSendPB for idle() to find.
    if (pb->ioResult != noErr) {
        self->mDirectActive = false;
        return;
    }
    self->mDirectAt = self->mDirectAt + self->mDirectPieceLength;
    if (self->mDirectAt >= self->mDirectTotal) {
        self->mDirectActive = false;
        return;
    }
    self->sendDirectPiece();
}

void LinkServer::stop() {
    if (mStream) {
        TCPiopb pb;
        prepare(pb, TCPAbort);
        PBControlSync(reinterpret_cast<ParmBlkPtr>(&pb));
        // The abort completes every pending call; MacTCP still owns their
        // blocks until then. Yield while waiting, for a second at most.
        unsigned long until = TickCount() + 60;
        while ((mOpenPB.ioResult == inProgress || (mReceiving && mReceivePB.ioResult == inProgress) ||
                (mSending && mSendPB.ioResult == inProgress)) && TickCount() < until) {
            EventRecord event;
            WaitNextEvent(0, &event, 1, nullptr);
        }
        prepare(pb, TCPRelease);
        PBControlSync(reinterpret_cast<ParmBlkPtr>(&pb));
        mStream = nullptr;
    }
    sServer = nullptr;
    if (mStreamBuffer) {
        DisposePtr(mStreamBuffer);
        mStreamBuffer = nullptr;
    }
    mReceiving = mSending = false;
    mState = State::Off;
}

void LinkServer::drop() {
    linkTrace("drop: receive", mReceiving ? mReceivePB.ioResult : 0);
    linkTrace("drop: send", mSending ? mSendPB.ioResult : 0);
    TCPiopb pb;
    prepare(pb, TCPAbort);
    linkTrace("TCPAbort", PBControlSync(reinterpret_cast<ParmBlkPtr>(&pb)));
    mJustDisconnected = true;
    // The abort ends pending calls, but MacTCP owns their blocks until they
    // complete; idle() listens again once they have. Waiting here instead
    // would freeze the Mac: some MacTCPs finish calls only when apps yield.
    mState = State::Closing;
    mClosingSince = TickCount();
}

// Releases the stream, which ends every call still pending on it, and makes
// a new one with the same buffer. For when MacTCP hangs on to a connection.
bool LinkServer::freshStream() {
    TCPiopb pb;
    prepare(pb, TCPRelease);
    PBControlSync(reinterpret_cast<ParmBlkPtr>(&pb));
    mStream = nullptr;
    mReceiving = mSending = false;
    prepare(pb, TCPCreate);
    pb.csParam.create.rcvBuff = mStreamBuffer;
    pb.csParam.create.rcvBuffLen = kReceiveBufferSize;
    OSErr err = PBControlSync(reinterpret_cast<ParmBlkPtr>(&pb));
    linkTrace("fresh TCPCreate", err);
    if (err != noErr) {
        char text[80];
        std::snprintf(text, sizeof text, "MacTCP couldn't make a new stream (error %d).", err);
        note(text);
        mState = State::Off;
        return false;
    }
    mStream = pb.tcpStream;
    return true;
}

void LinkServer::note(const char* text) {
    if (mNote) mNote(text);
}

void LinkServer::idle() {
    switch (mState) {
    case State::Off:
        return;

    case State::Listening:
        if (mOpenPB.ioResult == inProgress) return;
        if (mOpenPB.ioResult != noErr) {
            if (!mRetryAt) {
                linkTrace("PassiveOpen failed", mOpenPB.ioResult);
                // Another stream holding the port, or a timeout; try again shortly.
                mRetryAt = TickCount() + 120;
                if (++mListenFailures == 1) {
                    char text[80];
                    std::snprintf(text, sizeof text, "Couldn't listen (error %d); trying again.", mOpenPB.ioResult);
                    note(text);
                }
            }
            if (TickCount() < mRetryAt) return;
            mRetryAt = 0;
            // A few failures in a row: this stream may be stuck. Start over.
            if (mListenFailures % 3 == 0 && !freshStream()) return;
            listen();
            return;
        }
        mListenFailures = 0;
        mRemoteAddress = mOpenPB.csParam.open.remoteHost;
        linkTrace("connected", long(mRemoteAddress));
        mState = State::Connected;
        mJustConnected = true;
        receive();
        return;

    case State::Closing:
        if ((mReceiving && mReceivePB.ioResult == inProgress) || (mSending && mSendPB.ioResult == inProgress)) {
            // Some MacTCPs never finish a call after an abort. Give up on
            // this stream after three seconds.
            if (TickCount() - mClosingSince < 180) return;
            note("MacTCP held on to the last connection; starting afresh.");
        }
        // Every connection gets a new stream: MacTCP 2 accepts a connection
        // on a stream reused after an abort, but then fails to receive on it.
        if (!freshStream()) return;
        listen();
        return;

    case State::Connected:
        break;
    }

    drainRing();
    if (mReceiveError != noErr) {
        OSErr error = mReceiveError;
        linkTrace("receive failed", error);
        // Closing and terminated are Code Beige going away; anything else is news.
        if (error != connectionClosing && error != connectionTerminated) {
            char text[80];
            std::snprintf(text, sizeof text, "The connection failed (error %d).", error);
            note(text);
        }
        drop();
        return;
    }
    // The completion routine stopped for want of room; there's room now.
    if (!mReceiving && ringFree() >= kReadSize) receive();
    pumpSend();
}

void LinkServer::pumpSend() {
    // A message from interrupt time goes on in its completion routine.
    if (mDirectActive) return;
    if (mSending) {
        if (mSendPB.ioResult == inProgress) return;
        mSending = false;
        linkTrace("sent", mSendPB.ioResult == noErr ? long(mSendLength) : mSendPB.ioResult);
        if (mSendPB.ioResult != noErr) {
            drop();
            return;
        }
    }
    if (mState != State::Connected) return;
    if (mOutStart >= mOut.size()) {
        mOut.clear();
        mOutStart = 0;
        return;
    }
    // MacTCP reads from the buffer until the send completes, and mOut may
    // grow (and move) in the meantime, so send from a buffer of our own.
    mSendLength = mOut.size() - mOutStart;
    if (mSendLength > kSendChunk) mSendLength = kSendChunk;
    std::memcpy(mSendBuffer, mOut.data() + mOutStart, mSendLength);
    mOutStart += mSendLength;
    if (mOutStart > 32768) {
        mOut.erase(mOut.begin(), mOut.begin() + mOutStart);
        mOutStart = 0;
    }
    mWDS[0].length = static_cast<unsigned short>(mSendLength);
    mWDS[0].ptr = mSendBuffer;
    mWDS[1].length = 0;
    mWDS[1].ptr = nullptr;
    prepare(mSendPB, TCPSend);
    mSendPB.csParam.send.ulpTimeoutValue = kULPTimeout;
    mSendPB.csParam.send.ulpTimeoutAction = kAbortOnTimeout;
    mSendPB.csParam.send.validityFlags = kValidity;
    mSendPB.csParam.send.pushFlag = true;
    mSendPB.csParam.send.wdsPtr = reinterpret_cast<Ptr>(mWDS);
    PBControlAsync(reinterpret_cast<ParmBlkPtr>(&mSendPB));
    mSending = true;
}

bool LinkServer::nextMessage(Message& message) {
    // MOUS went to the interrupt handler as it arrived.
    while (mIn.size() >= 8 && read32(mIn.data()) == kMouse) {
        uint32_t length = read32(mIn.data() + 4);
        if (mIn.size() < 8 + length) return false;
        mIn.erase(mIn.begin(), mIn.begin() + 8 + length);
    }
    if (mIn.size() < 8) return false;
    uint32_t length = read32(mIn.data() + 4);
    if (length > kMaxMessage) {
        // Not Code Beige, or out of step with it.
        drop();
        return false;
    }
    if (mIn.size() < 8 + length) return false;
    message.type = read32(mIn.data());
    linkTrace("message", long(message.type));
    message.payload.assign(mIn.begin() + 8, mIn.begin() + 8 + length);
    mIn.erase(mIn.begin(), mIn.begin() + 8 + length);
    return true;
}

void LinkServer::send(uint32_t type, const void* bytes, size_t length) {
    if (mState != State::Connected) return;
    append32(mOut, type);
    append32(mOut, static_cast<uint32_t>(length));
    if (length) {
        const char* p = static_cast<const char*>(bytes);
        mOut.insert(mOut.end(), p, p + length);
    }
    pumpSend();
}
