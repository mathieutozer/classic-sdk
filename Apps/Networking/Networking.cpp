/*
 * Networking - Implementation
 *
 * Uses Open Transport for TCP connections on Classic Mac OS.
 * This implementation follows PowerPlant's approach:
 *   - Gestalt checks before using OT
 *   - Proper 68K version checking
 *   - Centralized initialization
 */

#include "Networking.h"

#include <Gestalt.h>
#include <OpenTransport.h>
#include <OpenTptInternet.h>
#include <Events.h>
#include <Threads.h>

#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>

// Very early init check - before namespace
static FILE* gEarlyLog = nullptr;

static void earlyLog(const char* msg) {
#ifndef RELEASE_BUILD
    if (!gEarlyLog) {
        gEarlyLog = std::fopen("Unix:net_early.log", "w");
    }
    if (gEarlyLog) {
        std::fprintf(gEarlyLog, "%s\n", msg);
        std::fflush(gEarlyLog);
    }
#else
    (void)msg;
#endif
}

struct NetworkingEarlyCheck {
    NetworkingEarlyCheck() {
        earlyLog("Networking.cpp static init - start");
        earlyLog("Networking.cpp static init - done");
    }
};
static NetworkingEarlyCheck gNetEarlyCheck;

// Check after includes but before namespace
struct NetworkingPostIncludeCheck {
    NetworkingPostIncludeCheck() {
        earlyLog("Networking.cpp - post include check");
    }
};
static NetworkingPostIncludeCheck gNetPostIncludeCheck;

namespace Net {

// ============================================================================
// Debug Logging - writes to Unix folder for easy reading from host
// Disabled in release builds to avoid disk I/O
// ============================================================================

// Namespace entry check
struct NetworkingNamespaceCheck {
    NetworkingNamespaceCheck() {
        earlyLog("Networking.cpp - namespace Net entry");
    }
};
static NetworkingNamespaceCheck gNetNamespaceCheck;

static FILE* gLogFile = nullptr;

static void logOpen() {
#ifndef RELEASE_BUILD
    if (!gLogFile) {
        gLogFile = std::fopen("Unix:network_debug.log", "w");
        if (gLogFile) {
            std::fprintf(gLogFile, "=== Networking Debug Log ===\n");
            std::fflush(gLogFile);
        }
    }
#endif
}

static void logWrite(const char* fmt, ...) {
#ifndef RELEASE_BUILD
    logOpen();
    if (gLogFile) {
        va_list args;
        va_start(args, fmt);
        std::vfprintf(gLogFile, fmt, args);
        va_end(args);
        std::fprintf(gLogFile, "\n");
        std::fflush(gLogFile);
    }
#else
    (void)fmt;
#endif
}

static void logClose() {
#ifndef RELEASE_BUILD
    if (gLogFile) {
        std::fclose(gLogFile);
        gLogFile = nullptr;
    }
#endif
}

// ============================================================================
// Open Transport Support (following PowerPlant's UOpenTptSupport pattern)
// ============================================================================

// Module-level state for OT management
static bool sOTGestaltTested = false;
static SInt32 sOTGestaltResult = 0;
static bool sOTInitialized = false;
static InetSvcRef sInetServices = nil;  // Internet Services provider for DNS

// Track whether toolbox is initialized (set by first network call after app starts)
static bool sToolboxReady = false;

// Yield time to system - give OT and other processes time to run
// IMPORTANT: When called from a worker thread, we use YieldToAnyThread()
// instead of WaitNextEvent to avoid heap corruption from concurrent
// event processing.
static void yieldToSystem() {
    // Check if Thread Manager is available and we might be in a worker thread
    long threadAttr = 0;
    if (Gestalt(gestaltThreadMgrAttr, &threadAttr) == noErr &&
        (threadAttr & (1 << gestaltThreadMgrPresent))) {
        // Thread Manager available - use YieldToAnyThread which is safer
        // when called from a background thread
        YieldToAnyThread();
    } else if (sToolboxReady) {
        EventRecord event;
        // WaitNextEvent gives time to OT and other system tasks
        // Sleep for 1 tick minimum to let async operations proceed
        WaitNextEvent(0, &event, 1, nil);
    } else {
        // Before toolbox init, just spin briefly
        for (volatile int i = 0; i < 1000; i++) {
            // spin
        }
    }
}

// ============================================================================
// Notifier support for async OT operations
// ============================================================================

// Global state for notifier callback (simple single-connection model)
struct NotifierState {
    volatile bool eventReceived;
    volatile OTEventCode lastEvent;
    volatile OTResult lastResult;
    volatile void* lastCookie;

    void reset() {
        eventReceived = false;
        lastEvent = 0;
        lastResult = 0;
        lastCookie = nil;
    }
};

// Initialize with C-style initializer to avoid constructor ordering issues
static NotifierState gNotifierState = { false, 0, 0, nil };

// OT Notifier UPP - created once and reused
static OTNotifyUPP gNotifierUPP = nil;

// Counter for debugging - how many times notifier was called
static volatile int gNotifierCallCount = 0;

// OT Notifier callback - called by OT when async events occur
// Must use pascal calling convention for OT callbacks
static pascal void OTNotifierProc(void* contextPtr, OTEventCode code, OTResult result, void* cookie) {
    // Increment call count for debugging
    gNotifierCallCount++;

    // Store the event info
    gNotifierState.lastEvent = code;
    gNotifierState.lastResult = result;
    gNotifierState.lastCookie = cookie;
    gNotifierState.eventReceived = true;
}

// Get or create the notifier UPP
static OTNotifyUPP getNotifierUPP() {
    if (gNotifierUPP == nil) {
        gNotifierUPP = NewOTNotifyUPP(OTNotifierProc);
    }
    return gNotifierUPP;
}

// Check if Open Transport is available via Gestalt
static void getOTGestalt() {
    if (sOTGestaltTested) {
        return;
    }

    logWrite("getOTGestalt() - Checking for Open Transport...");

    OSErr err = Gestalt(gestaltOpenTpt, &sOTGestaltResult);
    if (err != noErr) {
        logWrite("getOTGestalt() - Gestalt failed with err=%d", (int)err);
        sOTGestaltResult = 0;
    } else {
        logWrite("getOTGestalt() - gestaltOpenTpt = 0x%lX", (unsigned long)sOTGestaltResult);
    }

    // On 68K, require OT version 1.1 or later
    // Earlier versions don't work properly on 68K
#if __MC68K__
    if (sOTGestaltResult != 0) {
        SInt32 versionResult = 0;
        err = Gestalt(gestaltOpenTptVersions, &versionResult);
        if (err == noErr) {
            // Version is in NumVersion format: majorRev.minorAndBugRev
            // We need 1.1 (0x01100000) or later
            unsigned char majorRev = (versionResult >> 24) & 0xFF;
            unsigned char minorRev = (versionResult >> 20) & 0x0F;
            logWrite("getOTGestalt() - OT version: %d.%d", majorRev, minorRev);

            if (majorRev == 1 && minorRev < 1) {
                logWrite("getOTGestalt() - OT version too old for 68K, disabling");
                sOTGestaltResult = 0;
            }
        } else {
            logWrite("getOTGestalt() - Could not get OT version, assuming not available");
            sOTGestaltResult = 0;
        }
    }
#endif

    sOTGestaltTested = true;
}

// Check if OT is present
static bool hasOpenTransport() {
    getOTGestalt();
    bool present = (sOTGestaltResult & gestaltOpenTptPresentMask) == gestaltOpenTptPresentMask;
    logWrite("hasOpenTransport() = %s", present ? "true" : "false");
    return present;
}

// Check if OT TCP is present
static bool hasOpenTransportTCP() {
    getOTGestalt();
    bool present = (sOTGestaltResult & (gestaltOpenTptPresentMask | gestaltOpenTptTCPPresentMask))
                   == (gestaltOpenTptPresentMask | gestaltOpenTptTCPPresentMask);
    logWrite("hasOpenTransportTCP() = %s", present ? "true" : "false");
    return present;
}

// Initialize Open Transport (call only after Gestalt check passes)
static bool startOpenTransport() {
    if (sOTInitialized) {
        logWrite("startOpenTransport() - Already initialized");
        return true;
    }

    if (!hasOpenTransportTCP()) {
        logWrite("startOpenTransport() - OT TCP not available!");
        return false;
    }

    logWrite("startOpenTransport() - Calling InitOpenTransport()...");
    OSStatus err = InitOpenTransport();
    logWrite("startOpenTransport() - InitOpenTransport returned %ld", (long)err);

    if (err != noErr) {
        logWrite("startOpenTransport() - FAILED!");
        return false;
    }

    // Open InternetServices provider for DNS lookups (PowerPlant pattern)
    logWrite("startOpenTransport() - Opening InternetServices for DNS...");
    sInetServices = OTOpenInternetServices(kDefaultInternetServicesPath, 0, &err);
    logWrite("startOpenTransport() - OTOpenInternetServices: err=%ld, ref=%p",
             (long)err, (void*)sInetServices);

    if (err != noErr || sInetServices == nil) {
        logWrite("startOpenTransport() - WARNING: InternetServices failed, DNS won't work");
        // Continue anyway - TCP will still work, just not DNS
    }

    sOTInitialized = true;
    logWrite("startOpenTransport() - Success!");
    return true;
}

// Cleanup Open Transport
static void stopOpenTransport() {
    if (sInetServices != nil) {
        logWrite("stopOpenTransport() - Closing InternetServices");
        OTCloseProvider(sInetServices);
        sInetServices = nil;
    }
    if (sOTInitialized) {
        logWrite("stopOpenTransport() - Calling CloseOpenTransport()");
        CloseOpenTransport();
        sOTInitialized = false;
    }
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
// URLSession Implementation
// ============================================================================

struct URLSession::Impl {
    Impl() {
        logWrite("Impl::Impl() - Constructor (OT init deferred to first use)");
    }

    ~Impl() {
        logWrite("Impl::~Impl() - Destructor");
        // Note: We don't call stopOpenTransport() here because other
        // URLSession instances might still be using it. In a real app,
        // you'd use reference counting or an atexit handler.
    }

    // Hardcoded DNS fallback for known hosts (when OT DNS fails in emulators)
    bool tryHardcodedDNS(const std::string& hostname, InetHost& outAddr) {
        // jsonplaceholder.typicode.com -> 104.21.59.19
        if (hostname == "jsonplaceholder.typicode.com") {
            outAddr = (104 << 24) | (21 << 16) | (59 << 8) | 19;
            logWrite("resolveHost() - Using hardcoded IP for %s", hostname.c_str());
            return true;
        }
        // example.com -> 93.184.215.14
        if (hostname == "example.com") {
            outAddr = (93 << 24) | (184 << 16) | (215 << 8) | 14;
            logWrite("resolveHost() - Using hardcoded IP for %s", hostname.c_str());
            return true;
        }
        return false;
    }

    // Resolve hostname to IP address
    bool resolveHost(const std::string& hostname, InetHost& outAddr) {
        logWrite("resolveHost() - Resolving: %s", hostname.c_str());

        // Try as numeric IP first
        InetHost addr = 0;
        OSStatus err = OTInetStringToHost((char*)hostname.c_str(), &addr);
        logWrite("resolveHost() - OTInetStringToHost: err=%ld, addr=%lu", (long)err, (unsigned long)addr);

        if (err == noErr && addr != 0) {
            outAddr = addr;
            logWrite("resolveHost() - Resolved as numeric IP");
            return true;
        }

        // DNS lookup - requires InternetServices provider
        logWrite("resolveHost() - Trying DNS lookup...");
        if (sInetServices == nil) {
            logWrite("resolveHost() - No InternetServices provider available!");
        } else {
            InetHostInfo hostInfo;
            std::memset(&hostInfo, 0, sizeof(hostInfo));

            // Use the InternetServices provider for DNS lookup
            err = OTInetStringToAddress(sInetServices, (char*)hostname.c_str(), &hostInfo);
            logWrite("resolveHost() - OTInetStringToAddress: err=%ld", (long)err);

            if (err == noErr && hostInfo.addrs[0] != 0) {
                outAddr = hostInfo.addrs[0];
                logWrite("resolveHost() - DNS resolved to %lu", (unsigned long)outAddr);
                return true;
            }
        }

        // DNS failed - try hardcoded fallback
        logWrite("resolveHost() - DNS failed, trying hardcoded fallback...");
        if (tryHardcodedDNS(hostname, outAddr)) {
            return true;
        }

        logWrite("resolveHost() - FAILED to resolve!");
        return false;
    }

    // Create and connect TCP endpoint using ASYNCHRONOUS mode with notifier
    // Following PowerPlant's pattern: async OT calls + notifier + event loop polling
    EndpointRef createAndConnect(const std::string& host, int port, Error& outError) {
        logWrite("createAndConnect() - host=%s, port=%d", host.c_str(), port);

        // Ensure OT is initialized
        if (!startOpenTransport()) {
            outError = Error(Error::ConnectionFailed, "Open Transport not available");
            return kOTInvalidEndpointRef;
        }

        OSStatus err;

        // Create TCP endpoint
        logWrite("createAndConnect() - Creating TCP endpoint...");
        TEndpointInfo epInfo;
        EndpointRef ep = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, &epInfo, &err);
        logWrite("createAndConnect() - OTOpenEndpoint: err=%ld, ep=%p", (long)err, (void*)ep);

        if (err != noErr || ep == kOTInvalidEndpointRef) {
            outError = Error(Error::ConnectionFailed, "Failed to create endpoint");
            return kOTInvalidEndpointRef;
        }

        // Install notifier for async events (PowerPlant pattern)
        logWrite("createAndConnect() - Installing notifier...");
        err = OTInstallNotifier(ep, getNotifierUPP(), nil);
        logWrite("createAndConnect() - OTInstallNotifier: err=%ld", (long)err);

        if (err != kOTNoError) {
            OTCloseProvider(ep);
            outError = Error(Error::ConnectionFailed, "Failed to install notifier");
            return kOTInvalidEndpointRef;
        }

        // Use ASYNCHRONOUS mode - OT calls return immediately, events via notifier
        logWrite("createAndConnect() - Setting async mode...");
        OTSetAsynchronous(ep);

        // Bind to any local address
        logWrite("createAndConnect() - Binding...");
        gNotifierState.reset();
        err = OTBind(ep, nil, nil);
        logWrite("createAndConnect() - OTBind: err=%ld", (long)err);

        // In async mode, OTBind returns immediately; wait for T_BINDCOMPLETE
        if (err == kOTNoError) {
            logWrite("createAndConnect() - Waiting for T_BINDCOMPLETE...");
            long startTicks = TickCount();
            long timeoutTicks = startTicks + (10 * 60); // 10 second timeout

            while (!gNotifierState.eventReceived) {
                yieldToSystem();
                if (TickCount() > timeoutTicks) {
                    logWrite("createAndConnect() - Bind timeout");
                    OTCloseProvider(ep);
                    outError = Error(Error::ConnectionFailed, "Bind timeout");
                    return kOTInvalidEndpointRef;
                }
            }
            logWrite("createAndConnect() - Got event: code=%ld, result=%ld",
                     (long)gNotifierState.lastEvent, (long)gNotifierState.lastResult);

            if (gNotifierState.lastEvent != T_BINDCOMPLETE || gNotifierState.lastResult != kOTNoError) {
                OTCloseProvider(ep);
                outError = Error(Error::ConnectionFailed, "Bind failed");
                return kOTInvalidEndpointRef;
            }
        } else {
            OTCloseProvider(ep);
            outError = Error(Error::ConnectionFailed, "Failed to bind");
            return kOTInvalidEndpointRef;
        }

        // Resolve hostname
        InetHost hostAddr;
        if (!resolveHost(host, hostAddr)) {
            OTCloseProvider(ep);
            outError = Error(Error::DNSLookupFailed, "Failed to resolve hostname");
            return kOTInvalidEndpointRef;
        }

        // Setup connection address
        InetAddress connectAddr;
        OTInitInetAddress(&connectAddr, (InetPort)port, hostAddr);

        TCall sndCall;
        std::memset(&sndCall, 0, sizeof(sndCall));
        sndCall.addr.buf = (UInt8*)&connectAddr;
        sndCall.addr.len = sizeof(connectAddr);

        // Connect - in async mode, returns kOTNoDataErr if connection in progress
        logWrite("createAndConnect() - Connecting to %lu:%d...", (unsigned long)hostAddr, port);
        gNotifierState.reset();
        err = OTConnect(ep, &sndCall, nil);
        logWrite("createAndConnect() - OTConnect: err=%ld", (long)err);

        if (err == kOTNoDataErr) {
            // Connection in progress - wait for T_CONNECT event
            logWrite("createAndConnect() - Waiting for T_CONNECT...");
            long startTicks = TickCount();
            long timeoutTicks = startTicks + (30 * 60); // 30 second timeout
            int iterations = 0;
            int lastNotifierCount = gNotifierCallCount;

            while (!gNotifierState.eventReceived) {
                iterations++;
                yieldToSystem();

                // Also check OTLook for pending events (belt and suspenders)
                OTResult lookResult = OTLook(ep);

                if (iterations % 60 == 0) {
                    long elapsed = (TickCount() - startTicks) / 60;
                    OTResult state = OTGetEndpointState(ep);
                    logWrite("createAndConnect() - Waiting... %ld sec, state=%ld, look=%ld, notifCalls=%d",
                             elapsed, (long)state, (long)lookResult, gNotifierCallCount);
                }

                // If OTLook shows an event, handle it directly
                if (lookResult == T_CONNECT) {
                    logWrite("createAndConnect() - OTLook found T_CONNECT!");
                    gNotifierState.eventReceived = true;
                    gNotifierState.lastEvent = T_CONNECT;
                    gNotifierState.lastResult = kOTNoError;
                    break;
                } else if (lookResult == T_DISCONNECT) {
                    logWrite("createAndConnect() - OTLook found T_DISCONNECT!");
                    gNotifierState.eventReceived = true;
                    gNotifierState.lastEvent = T_DISCONNECT;
                    break;
                }

                if (TickCount() > timeoutTicks) {
                    logWrite("createAndConnect() - Connect timeout, notifCalls=%d", gNotifierCallCount);
                    OTCloseProvider(ep);
                    outError = Error(Error::ConnectionFailed, "Connect timeout");
                    return kOTInvalidEndpointRef;
                }
            }

            logWrite("createAndConnect() - Got event: code=%ld, result=%ld",
                     (long)gNotifierState.lastEvent, (long)gNotifierState.lastResult);

            if (gNotifierState.lastEvent == T_CONNECT) {
                // Complete the connection handshake
                err = OTRcvConnect(ep, nil);
                logWrite("createAndConnect() - OTRcvConnect: err=%ld", (long)err);
                if (err != kOTNoError) {
                    OTCloseProvider(ep);
                    outError = Error(Error::ConnectionFailed, "Failed to receive connect");
                    return kOTInvalidEndpointRef;
                }
            } else if (gNotifierState.lastEvent == T_DISCONNECT) {
                OTRcvDisconnect(ep, nil);
                logWrite("createAndConnect() - Connection refused");
                OTCloseProvider(ep);
                outError = Error(Error::ConnectionFailed, "Connection refused");
                return kOTInvalidEndpointRef;
            } else {
                logWrite("createAndConnect() - Unexpected event: %ld", (long)gNotifierState.lastEvent);
                OTCloseProvider(ep);
                outError = Error(Error::ConnectionFailed, "Unexpected event");
                return kOTInvalidEndpointRef;
            }
        } else if (err != kOTNoError) {
            logWrite("createAndConnect() - OTConnect failed: %ld", (long)err);
            OTCloseProvider(ep);
            outError = Error(Error::ConnectionFailed, "Failed to connect");
            return kOTInvalidEndpointRef;
        }

        // Switch to synchronous mode for simpler send/receive
        logWrite("createAndConnect() - Switching to sync mode for data transfer...");
        OTSetSynchronous(ep);
        OTSetBlocking(ep);

        logWrite("createAndConnect() - Success!");
        return ep;
    }

    // Send data with non-blocking polling
    bool sendData(EndpointRef ep, const char* data, size_t length, Error& outError) {
        logWrite("sendData() - Sending %lu bytes...", (unsigned long)length);

        size_t sent = 0;
        int retries = 0;

        while (sent < length) {
            OTResult result = OTSnd(ep, (void*)(data + sent), length - sent, 0);

            if (result >= 0) {
                sent += result;
                retries = 0;
            } else if (result == kOTFlowErr) {
                retries++;
                if (retries > 10000) {
                    logWrite("sendData() - Too many flow retries");
                    outError = Error(Error::ConnectionFailed, "Send timeout");
                    return false;
                }
                yieldToSystem();
            } else if (result == kOTLookErr) {
                OTResult look = OTLook(ep);
                logWrite("sendData() - kOTLookErr, OTLook=%ld", (long)look);
                if (look == T_DISCONNECT || look == T_ORDREL) {
                    outError = Error(Error::ConnectionFailed, "Connection closed");
                    return false;
                }
            } else {
                logWrite("sendData() - OTSnd failed: %ld", (long)result);
                outError = Error(Error::ConnectionFailed, "Send failed");
                return false;
            }
        }

        logWrite("sendData() - Sent %lu bytes", (unsigned long)sent);
        return true;
    }

    // Receive data with non-blocking polling
    bool receiveData(EndpointRef ep, Data& outData, int timeoutSeconds, Error& outError) {
        logWrite("receiveData() - Starting...");

        char buffer[4096];
        OTFlags flags;
        long startTicks = TickCount();
        long timeoutTicks = startTicks + (timeoutSeconds * 60);
        bool done = false;
        int loopCount = 0;

        while (!done) {
            OTResult result = OTRcv(ep, buffer, sizeof(buffer), &flags);

            if (result > 0) {
                outData.append(buffer, result);
                logWrite("receiveData() - Got %ld bytes, total=%lu",
                         (long)result, (unsigned long)outData.length());
            } else if (result == kOTNoDataErr) {
                // No data available yet - yield and retry.
                // IMPORTANT: Do NOT check OTLook here. On the Classic
                // Environment (Tiger 10.4), the PPC-native TCP stack may
                // signal T_ORDREL before all buffered data has been
                // delivered to OTRcv. Checking OTLook prematurely would
                // cause us to disconnect and lose the remaining response
                // data. Instead, let OTRcv handle it: when all data has
                // been consumed and the disconnect is pending, OTRcv will
                // return kOTLookErr, which we handle below.
                yieldToSystem();
                loopCount++;

                if (TickCount() > timeoutTicks) {
                    logWrite("receiveData() - Timeout");
                    done = true;
                }
            } else if (result == kOTLookErr) {
                OTResult look = OTLook(ep);
                logWrite("receiveData() - kOTLookErr, OTLook=%ld", (long)look);
                if (look == T_ORDREL) {
                    OTRcvOrderlyDisconnect(ep);
                    done = true;
                } else if (look == T_DISCONNECT) {
                    OTRcvDisconnect(ep, nil);
                    done = true;
                }
            } else {
                logWrite("receiveData() - Error: %ld", (long)result);
                done = true;
            }
        }

        logWrite("receiveData() - Done, total=%lu bytes", (unsigned long)outData.length());
        return true;
    }
};

// ============================================================================
// URLSession public interface
// ============================================================================

URLSession::URLSession()
    : mImpl(nullptr)
{}

URLSession::~URLSession() = default;

// Lazy singleton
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
    // Mark toolbox as ready - this is called after app's initToolbox()
    sToolboxReady = true;

    logWrite("sendSynchronousRequest() - Starting");

    const URL& url = request.url();
    logWrite("sendSynchronousRequest() - URL: %s", url.absoluteString().c_str());

    if (!url.isValid()) {
        return Error(Error::InvalidURL, "Invalid URL");
    }

    Error error;
    EndpointRef ep = getImpl().createAndConnect(url.host(), url.port(), error);
    if (error) {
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

    // Add Host header - use custom one if provided, otherwise use URL host
    auto hostIt = request.allHTTPHeaderFields().find("Host");
    if (hostIt != request.allHTTPHeaderFields().end()) {
        httpRequest += "Host: " + hostIt->second + "\r\n";
    } else {
        httpRequest += "Host: " + url.host() + "\r\n";
    }

    for (const auto& header : request.allHTTPHeaderFields()) {
        // Skip Host since we already added it above
        if (header.first == "Host") continue;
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

    logWrite("sendSynchronousRequest() - Sending request...");

    // Send request
    if (!getImpl().sendData(ep, httpRequest.c_str(), httpRequest.length(), error)) {
        OTCloseProvider(ep);
        return error;
    }

    // Send body if present
    if (!request.httpBody().empty()) {
        if (!getImpl().sendData(ep, request.httpBody().bytes(),
                                request.httpBody().length(), error)) {
            OTCloseProvider(ep);
            return error;
        }
    }

    // Receive response
    logWrite("sendSynchronousRequest() - Receiving response...");
    Data rawResponse;
    if (!getImpl().receiveData(ep, rawResponse, request.timeoutInterval(), error)) {
        OTCloseProvider(ep);
        return error;
    }

    // Close connection
    OTSndDisconnect(ep, nil);
    OTCloseProvider(ep);

    // Parse response - work with raw bytes to avoid binary data issues
    const char* rawBytes = rawResponse.bytes();
    size_t rawLen = rawResponse.length();

    // Find header end by searching for \r\n\r\n
    // HTTP headers are ASCII text, so we search byte by byte
    // Limit search to first 8KB to avoid finding \r\n\r\n in binary body
    size_t searchLimit = rawLen < 8192 ? rawLen : 8192;
    size_t headerEnd = std::string::npos;

    for (size_t i = 0; i + 3 < searchLimit; ++i) {
        if (rawBytes[i] == '\r' && rawBytes[i+1] == '\n' &&
            rawBytes[i+2] == '\r' && rawBytes[i+3] == '\n') {
            headerEnd = i;
            break;
        }
    }

    if (headerEnd == std::string::npos) {
        logWrite("sendSynchronousRequest() - Invalid response (no header end)");
        return Error(Error::InvalidResponse, "Invalid HTTP response");
    }

    std::string headers(rawBytes, headerEnd);

    // Body starts after \r\n\r\n - copy directly from raw bytes
    size_t bodyStart = headerEnd + 4;
    size_t bodyLen = rawLen - bodyStart;
    outData = Data(rawBytes + bodyStart, bodyLen);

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

    logWrite("sendSynchronousRequest() - Success! Status=%d, body=%lu bytes",
             outResponse.statusCode(), (unsigned long)outData.length());

    return Error::none();
}

void URLSession::processPendingEvents() {
    // For synchronous implementation, nothing to do
}

} // namespace Net
