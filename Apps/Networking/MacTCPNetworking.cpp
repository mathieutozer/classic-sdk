/*
 * MacTCPNetworking - MacTCP-based networking for Classic Mac OS
 *
 * This implementation uses MacTCP (the older, pre-Open Transport API)
 * which works reliably in SheepShaver emulation.
 *
 * IMPORTANT: No static initializers in this file to avoid startup hangs!
 */

#include "Networking.h"

#include <MacTCP.h>
#include <Devices.h>
#include <Events.h>
#include <Gestalt.h>
#include <Threads.h>
#include <Folders.h>
#include <Files.h>
#include <Resources.h>

#include <cstring>
#include <cstdio>
#include <cstdlib>

// Gives time away while MacTCP works. A worker thread yields to the other
// threads: WaitNextEvent from a thread other than the main one can corrupt
// the heap. The main thread lets other processes run for a tick.
static void yieldWhileWaiting() {
    long attributes = 0;
    if (Gestalt(gestaltThreadMgrAttr, &attributes) == noErr && (attributes & (1L << gestaltThreadMgrPresent))) {
        ThreadState mainState = kRunningThreadState;
        if (GetThreadState(kApplicationThreadID, &mainState) == noErr && mainState != kRunningThreadState) {
            YieldToAnyThread();
            return;
        }
    }
    EventRecord event;
    WaitNextEvent(0, &event, 1, nil);
}

// Early startup check - write to log to see if we get here
// NOTE: This is for debugging only
/*
static struct StartupCheck {
    StartupCheck() {
        FILE* f = std::fopen("Unix:mactcp_init.log", "w");
        if (f) {
            std::fprintf(f, "MacTCPNetworking.cpp loaded\n");
            std::fclose(f);
        }
    }
} gStartupCheck;
*/

namespace Net {

// ============================================================================
// MacTCP Driver Management
// ============================================================================

static short gMacTCPRefNum = 0;
static bool gDriverOpen = false;
static OSErr gDriverError = noErr;

static bool openMacTCPDriver() {
    if (gDriverOpen) {
        return true;
    }

    OSErr err = OpenDriver("\p.IPP", &gMacTCPRefNum);
    if (err != noErr) {
        gDriverError = err;
        return false;
    }

    gDriverOpen = true;
    return true;
}

// ============================================================================
// Host Name Lookup
// ============================================================================
// MacTCP's Domain Name Resolver is a 'dnrp' code resource in the MacTCP
// control panel, or in Open Transport's TCP/IP control panel, which keeps
// MacTCP's creator for compatibility. This loads it the way Apple's dnr.c
// glue did and calls it with the same C convention.

namespace {

enum { kOpenResolver = 1, kStrToAddr = 3 };
enum { kCacheFault = -23042 };  // the name isn't cached: a lookup has started

#pragma pack(push, 2)
struct HostInfo {
    long rtnCode;
    char cname[255];
    unsigned long addr[4];
};
#pragma pack(pop)

typedef pascal void (*ResolverResultProc)(HostInfo* info, char* userData);
typedef OSErr (*OpenResolverProc)(long selector, char* fileName);
typedef OSErr (*StrToAddrProc)(long selector, char* hostName, HostInfo* info,
                               ResolverResultProc result, char* userData);

Handle gResolver = nullptr;

// Loads the resolver from a control panel made by MacTCP ('ztcp', or 'mtcp'
// for old versions) in one of the System Folder's folders. Like dnr.c, it
// keeps looking when a matching file has no resolver in it.
Handle loadResolverFrom(OSType folderType) {
    int16_t vRefNum = 0;
    int32_t dirID = 0;
    if (FindFolder(kOnSystemDisk, folderType, false, &vRefNum, &dirID) != noErr) return nullptr;
    unsigned char name[64];
    for (short index = 1;; index++) {
        CInfoPBRec pb;
        std::memset(&pb, 0, sizeof(pb));
        pb.hFileInfo.ioNamePtr = name;
        pb.hFileInfo.ioVRefNum = vRefNum;
        pb.hFileInfo.ioFDirIndex = index;
        pb.hFileInfo.ioDirID = dirID;
        if (PBGetCatInfoSync(&pb) != noErr) return nullptr;
        if (pb.hFileInfo.ioFlAttrib & 0x10) continue;  // a folder
        const FInfo& info = pb.hFileInfo.ioFlFndrInfo;
        if (info.fdType != 'cdev' || (info.fdCreator != 'ztcp' && info.fdCreator != 'mtcp')) continue;
        short file = HOpenResFile(vRefNum, dirID, name, fsRdPerm);
        if (file == -1) continue;
        // Open Transport's resolver doesn't use MacTCP's ID 128.
        Handle code = Count1Resources('dnrp') > 0 ? Get1IndResource('dnrp', 1) : nullptr;
        if (code) DetachResource(code);
        CloseResFile(file);
        if (code) return code;
    }
}

bool openResolver() {
    if (gResolver) return true;
    short saved = CurResFile();
    Handle code = loadResolverFrom(kControlPanelFolderType);
    if (!code) code = loadResolverFrom(kSystemFolderType);
    if (!code) code = loadResolverFrom(kExtensionFolderType);
    UseResFile(saved);
    // Some systems keep the resolver in the System file instead.
    if (!code && (code = GetIndResource('dnrp', 1)) != nullptr) DetachResource(code);
    if (!code) return false;
    MoveHHi(code);
    HLock(code);
    if (reinterpret_cast<OpenResolverProc>(*code)(kOpenResolver, nullptr) != noErr) {
        DisposeHandle(code);
        return false;
    }
    gResolver = code;
    return true;
}

pascal void resolverFinished(HostInfo*, char* userData) {
    *reinterpret_cast<volatile bool*>(userData) = true;
}

} // namespace

// Looks up a host name's IPv4 address, waiting up to `timeoutSeconds`.
static bool lookUpHost(const std::string& hostname, ip_addr& outAddr, int timeoutSeconds) {
    if (!openMacTCPDriver() || !openResolver()) return false;
    HostInfo info;
    std::memset(&info, 0, sizeof(info));
    volatile bool finished = false;
    std::string name = hostname;
    OSErr err = reinterpret_cast<StrToAddrProc>(*gResolver)(
        kStrToAddr, &name[0], &info, resolverFinished, (char*)&finished);
    if (err == kCacheFault) {
        // Not cached: the resolver asks the name server and calls back.
        long deadline = TickCount() + timeoutSeconds * 60L;
        while (!finished && TickCount() < deadline) yieldWhileWaiting();
        err = finished ? static_cast<OSErr>(info.rtnCode) : static_cast<OSErr>(kCacheFault);
    }
    if (err != noErr || info.addr[0] == 0) return false;
    outAddr = info.addr[0];
    return true;
}

// ============================================================================
// URL Implementation
// ============================================================================

void URL::parse(const std::string& urlString) {
    mScheme = "http";
    mPort = 80;
    mPath = "/";

    if (urlString.empty()) return;

    std::string remaining = urlString;

    // Parse scheme
    size_t schemeEnd = remaining.find("://");
    if (schemeEnd != std::string::npos) {
        mScheme = remaining.substr(0, schemeEnd);
        remaining = remaining.substr(schemeEnd + 3);
        if (mScheme == "https") {
            mPort = 443;
        }
    }

    // Parse host and port
    size_t pathStart = remaining.find('/');
    std::string hostPart;
    if (pathStart != std::string::npos) {
        hostPart = remaining.substr(0, pathStart);
        remaining = remaining.substr(pathStart);
    } else {
        hostPart = remaining;
        remaining = "/";
    }

    size_t portStart = hostPart.find(':');
    if (portStart != std::string::npos) {
        mHost = hostPart.substr(0, portStart);
        mPort = std::atoi(hostPart.substr(portStart + 1).c_str());
    } else {
        mHost = hostPart;
    }

    // Parse path and query
    size_t queryStart = remaining.find('?');
    if (queryStart != std::string::npos) {
        mPath = remaining.substr(0, queryStart);
        mQuery = remaining.substr(queryStart + 1);
    } else {
        mPath = remaining;
    }
}

std::string URL::absoluteString() const {
    std::string result = mScheme + "://" + mHost;

    if ((mScheme == "http" && mPort != 80) ||
        (mScheme == "https" && mPort != 443)) {
        char portBuf[16];
        std::sprintf(portBuf, ":%d", mPort);
        result += portBuf;
    }

    result += mPath;

    if (!mQuery.empty()) {
        result += "?" + mQuery;
    }

    return result;
}

// ============================================================================
// URLSessionDataTask Implementation
// ============================================================================

void URLSessionDataTask::cancel() {
    mCancelled = true;
    mState = State::Canceling;
}

void URLSessionDataTask::resume() {
    if (mState == State::Suspended) {
        mState = State::Running;
    }
}

void URLSessionDataTask::suspend() {
    if (mState == State::Running) {
        mState = State::Suspended;
    }
}

// ============================================================================
// URLSession Implementation using MacTCP
// ============================================================================

struct URLSession::Impl {
    // TCP stream and buffer
    StreamPtr tcpStream = 0;
    std::string streamError;
    char rcvBuffer[16384];  // 16KB receive buffer

    Impl() {}
    ~Impl() {
        releaseStream();
    }

    // Create a TCP stream
    bool createStream() {
        if (tcpStream != 0) {
            return true;  // Already have one
        }

        if (!openMacTCPDriver()) {
            streamError = "MacTCP driver .IPP unavailable (OSErr " + std::to_string(gDriverError) + "). Install TCP/IP in the guest system.";
            return false;
        }

        TCPiopb pb;
        std::memset(&pb, 0, sizeof(pb));

        pb.ioCRefNum = gMacTCPRefNum;
        pb.csCode = TCPCreate;
        pb.csParam.create.rcvBuff = rcvBuffer;
        pb.csParam.create.rcvBuffLen = sizeof(rcvBuffer);
        pb.csParam.create.notifyProc = nil;
        pb.csParam.create.userDataPtr = nil;

        OSErr err = PBControlSync((ParmBlkPtr)&pb);
        if (err != noErr) {
            streamError = "TCPCreate failed (OSErr " + std::to_string(err) + "). Check guest TCP/IP and ether slirp.";
            return false;
        }

        tcpStream = pb.tcpStream;
        return true;
    }

    // Release TCP stream
    void releaseStream() {
        if (tcpStream == 0) {
            return;
        }

        // Abort any pending operations
        TCPiopb pb;
        std::memset(&pb, 0, sizeof(pb));
        pb.ioCRefNum = gMacTCPRefNum;
        pb.tcpStream = tcpStream;
        pb.csCode = TCPAbort;
        PBControlSync((ParmBlkPtr)&pb);

        // Release the stream
        std::memset(&pb, 0, sizeof(pb));
        pb.ioCRefNum = gMacTCPRefNum;
        pb.tcpStream = tcpStream;
        pb.csCode = TCPRelease;
        PBControlSync((ParmBlkPtr)&pb);

        tcpStream = 0;
    }

    // A numeric address, or a name looked up with MacTCP's resolver
    bool resolveHost(const std::string& hostname, ip_addr& outAddr) {
        // Try parsing as numeric IP (a.b.c.d)
        unsigned int a, b, c, d;
        if (std::sscanf(hostname.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4) {
            if (a <= 255 && b <= 255 && c <= 255 && d <= 255) {
                outAddr = (a << 24) | (b << 16) | (c << 8) | d;
                return true;
            }
        }

        return lookUpHost(hostname, outAddr, 20);
    }

    // Connect to host:port using async with polling
    Error connect(const std::string& host, int port, int timeoutSeconds) {
        if (!createStream()) {
            return Error(Error::ConnectionFailed, streamError);
        }

        ip_addr hostAddr;
        if (!resolveHost(host, hostAddr)) {
            return Error(Error::DNSLookupFailed, "Couldn't look up " + host + ". Check the Mac's TCP/IP name server.");
        }

        // Start async connect
        TCPiopb pb;
        std::memset(&pb, 0, sizeof(pb));

        pb.ioCRefNum = gMacTCPRefNum;
        pb.tcpStream = tcpStream;
        pb.csCode = TCPActiveOpen;
        pb.ioCompletion = nil;

        pb.csParam.open.validityFlags = 0;
        pb.csParam.open.remoteHost = hostAddr;
        pb.csParam.open.remotePort = port;
        pb.csParam.open.localHost = 0;
        pb.csParam.open.localPort = 0;
        pb.csParam.open.commandTimeoutValue = timeoutSeconds;
        pb.csParam.open.userDataPtr = nil;

        OSErr err = PBControlAsync((ParmBlkPtr)&pb);
        if (err != noErr) {
            return Error(Error::ConnectionFailed, "PBControlAsync failed");
        }

        // Poll for completion, yielding to system
        long startTicks = TickCount();
        long timeoutTicks = startTicks + (timeoutSeconds * 60);

        while (pb.ioResult == inProgress) {
            // Yield to system - process events briefly
            yieldWhileWaiting();

            if (TickCount() > timeoutTicks) {
                // Abort the connection attempt
                TCPiopb abortPb;
                std::memset(&abortPb, 0, sizeof(abortPb));
                abortPb.ioCRefNum = gMacTCPRefNum;
                abortPb.tcpStream = tcpStream;
                abortPb.csCode = TCPAbort;
                PBControlSync((ParmBlkPtr)&abortPb);

                return Error(Error::Timeout, "Connection timed out");
            }
        }

        if (pb.ioResult != noErr) {
            char msg[64];
            std::sprintf(msg, "Connect failed: %d", (int)pb.ioResult);
            return Error(Error::ConnectionFailed, msg);
        }

        return Error::none();
    }

    // Send data
    Error send(const char* data, size_t length) {
        if (tcpStream == 0) {
            return Error(Error::ConnectionFailed, "No connection");
        }

        wdsEntry wds[2];
        wds[0].length = length;
        wds[0].ptr = (Ptr)data;
        wds[1].length = 0;
        wds[1].ptr = nil;

        TCPiopb pb;
        std::memset(&pb, 0, sizeof(pb));

        pb.ioCRefNum = gMacTCPRefNum;
        pb.tcpStream = tcpStream;
        pb.csCode = TCPSend;
        pb.csParam.send.validityFlags = 0;
        pb.csParam.send.pushFlag = true;
        pb.csParam.send.urgentFlag = false;
        pb.csParam.send.wdsPtr = (Ptr)wds;
        pb.csParam.send.userDataPtr = nil;

        OSErr err = PBControlSync((ParmBlkPtr)&pb);
        if (err != noErr) {
            char msg[64];
            std::sprintf(msg, "Send failed: %d", (int)err);
            return Error(Error::ConnectionFailed, msg);
        }

        return Error::none();
    }

    // Receive data
    Error receive(Data& outData, int timeoutSeconds) {
        if (tcpStream == 0) {
            return Error(Error::ConnectionFailed, "No connection");
        }

        char buffer[4096];
        long startTicks = TickCount();
        long timeoutTicks = startTicks + (timeoutSeconds * 60);
        bool gotData = false;

        while (true) {
            TCPiopb pb;
            std::memset(&pb, 0, sizeof(pb));

            pb.ioCRefNum = gMacTCPRefNum;
            pb.tcpStream = tcpStream;
            pb.csCode = TCPRcv;
            pb.csParam.receive.commandTimeoutValue = 2;  // Short timeout per read
            pb.csParam.receive.rcvBuff = buffer;
            pb.csParam.receive.rcvBuffLen = sizeof(buffer);
            pb.csParam.receive.userDataPtr = nil;

            OSErr err = PBControlSync((ParmBlkPtr)&pb);

            if (err == noErr && pb.csParam.receive.rcvBuffLen > 0) {
                outData.append(buffer, pb.csParam.receive.rcvBuffLen);
                gotData = true;
                // Reset timeout when we get data
                startTicks = TickCount();
                timeoutTicks = startTicks + (timeoutSeconds * 60);
            } else if (err == connectionClosing || err == connectionTerminated) {
                // Server closed connection - we're done
                break;
            } else if (err == commandTimeout) {
                // No data available right now
                if (gotData) {
                    // If we already got some data and now timed out, we're probably done
                    break;
                }
                // Yield to system
                yieldWhileWaiting();
            } else if (err != noErr) {
                // Some other error
                if (gotData) {
                    break;  // Return what we got
                }
                char msg[64];
                std::sprintf(msg, "Receive failed: %d", (int)err);
                return Error(Error::InvalidResponse, msg);
            }

            if (TickCount() > timeoutTicks) {
                if (gotData) {
                    break;  // Return what we got
                }
                return Error(Error::Timeout, "Receive timed out");
            }
        }

        return Error::none();
    }

    // Close connection gracefully
    void close() {
        if (tcpStream == 0) {
            return;
        }

        TCPiopb pb;
        std::memset(&pb, 0, sizeof(pb));

        pb.ioCRefNum = gMacTCPRefNum;
        pb.tcpStream = tcpStream;
        pb.csCode = TCPClose;
        pb.csParam.close.validityFlags = 0;
        pb.csParam.close.userDataPtr = nil;

        PBControlSync((ParmBlkPtr)&pb);
    }
};

// ============================================================================
// URLSession public interface
// ============================================================================

URLSession::URLSession()
    : mImpl(nullptr)
{}

URLSession::~URLSession() = default;

static URLSession* gSharedSession = nullptr;

URLSession& URLSession::shared() {
    if (!gSharedSession) {
        gSharedSession = new URLSession();
    }
    return *gSharedSession;
}

URLSession::Impl& URLSession::getImpl() {
    if (!mImpl) {
        mImpl = std::make_unique<Impl>();
    }
    return *mImpl;
}

std::shared_ptr<URLSessionDataTask> URLSession::dataTask(
    const URLRequest& request,
    CompletionHandler completionHandler)
{
    auto task = std::shared_ptr<URLSessionDataTask>(
        new URLSessionDataTask(mNextTaskId++)
    );

    Data data;
    HTTPURLResponse response;
    Error error = sendSynchronousRequest(request, data, response);

    task->mState = URLSessionDataTask::State::Completed;

    if (completionHandler) {
        completionHandler(data, response, error);
    }

    return task;
}

Error URLSession::sendSynchronousRequest(
    const URLRequest& request,
    Data& outData,
    HTTPURLResponse& outResponse)
{
    const URL& url = request.url();

    if (url.scheme() != "http") {
        return Error(Error::InvalidURL, "MacTCP requires HTTP; use Code Beige's proxy for HTTPS services");
    }
    if (!url.isValid()) {
        return Error(Error::InvalidURL, "Invalid URL");
    }

    Impl& impl = getImpl();

    // Connect
    Error error = impl.connect(url.host(), url.port(), request.timeoutInterval());
    if (error) {
        impl.releaseStream();
        return error;
    }

    // Build HTTP request
    std::string httpRequest;

    const char* methodStr = "GET";
    switch (request.httpMethod()) {
        case URLRequest::HTTPMethod::GET:    methodStr = "GET"; break;
        case URLRequest::HTTPMethod::POST:   methodStr = "POST"; break;
        case URLRequest::HTTPMethod::PUT:    methodStr = "PUT"; break;
        case URLRequest::HTTPMethod::DELETE: methodStr = "DELETE"; break;
        case URLRequest::HTTPMethod::HEAD:   methodStr = "HEAD"; break;
    }

    std::string pathWithQuery = url.path();
    if (!url.query().empty()) {
        pathWithQuery += "?" + url.query();
    }

    httpRequest = std::string(methodStr) + " " + pathWithQuery + " HTTP/1.0\r\n";
    httpRequest += "Host: " + url.host() + "\r\n";

    for (const auto& header : request.allHTTPHeaderFields()) {
        httpRequest += header.first + ": " + header.second + "\r\n";
    }

    if (!request.httpBody().empty()) {
        char lengthBuf[32];
        std::sprintf(lengthBuf, "%lu", (unsigned long)request.httpBody().length());
        httpRequest += "Content-Length: ";
        httpRequest += lengthBuf;
        httpRequest += "\r\n";
    }

    httpRequest += "Connection: close\r\n";
    httpRequest += "\r\n";

    // Send request
    error = impl.send(httpRequest.c_str(), httpRequest.length());
    if (error) {
        impl.releaseStream();
        return error;
    }

    // Send body if present
    if (!request.httpBody().empty()) {
        error = impl.send(request.httpBody().bytes(), request.httpBody().length());
        if (error) {
            impl.releaseStream();
            return error;
        }
    }

    // Receive response
    Data rawResponse;
    error = impl.receive(rawResponse, request.timeoutInterval());
    if (error) {
        impl.releaseStream();
        return error;
    }

    // Close and release
    impl.close();
    impl.releaseStream();

    // Parse response
    std::string responseStr = rawResponse.string();
    size_t headerEnd = responseStr.find("\r\n\r\n");

    if (headerEnd == std::string::npos) {
        return Error(Error::InvalidResponse, "Invalid HTTP response");
    }

    std::string headers = responseStr.substr(0, headerEnd);
    std::string body = responseStr.substr(headerEnd + 4);

    // Parse status line
    size_t firstLine = headers.find("\r\n");
    std::string statusLine = headers.substr(0, firstLine);

    size_t codeStart = statusLine.find(' ');
    if (codeStart != std::string::npos) {
        outResponse.setStatusCode(std::atoi(statusLine.c_str() + codeStart + 1));
    }

    // Parse headers
    size_t pos = firstLine + 2;
    while (pos < headerEnd) {
        size_t lineEnd = headers.find("\r\n", pos);
        if (lineEnd == std::string::npos) lineEnd = headerEnd;

        std::string line = headers.substr(pos, lineEnd - pos);
        size_t colonPos = line.find(':');
        if (colonPos != std::string::npos) {
            std::string name = line.substr(0, colonPos);
            std::string value = line.substr(colonPos + 1);
            size_t valueStart = value.find_first_not_of(" \t");
            if (valueStart != std::string::npos) {
                value = value.substr(valueStart);
            }
            outResponse.setHeader(name, value);
        }
        pos = lineEnd + 2;
    }

    outData = Data(body);

    return Error::none();
}

void URLSession::processPendingEvents() {
    // For synchronous implementation, nothing to do
}

} // namespace Net
