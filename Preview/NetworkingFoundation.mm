/*
 * NetworkingFoundation.mm - Real HTTP implementation using Foundation's NSURLSession
 *
 * Provides all symbols declared in Networking.h using macOS Foundation framework.
 * URL parsing reuses the same pure-string implementation as NetworkingMock.cpp.
 * sendSynchronousRequest() makes real HTTP requests via NSURLSession, blocking
 * on a dispatch_semaphore until the response arrives.
 *
 * Link this instead of NetworkingMock.cpp for preview builds that need real networking.
 */

#include "Networking.h"

#import <Foundation/Foundation.h>

// The Toolbox stand-in's YieldToAnyThread, under a name of its own.
extern "C" void ClassicPreviewYieldToAnyThread(void);

// ============================================================================
// Real URL Implementation (pure string parsing, same as NetworkingMock.cpp)
// ============================================================================

namespace Net {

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
// URLSessionDataTask Implementation (trivial state transitions)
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
// Foundation-backed URLSession Implementation
// ============================================================================

struct URLSession::Impl {};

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

// Map Net::URLRequest::HTTPMethod to NSString
static NSString* httpMethodString(URLRequest::HTTPMethod method) {
    switch (method) {
        case URLRequest::HTTPMethod::GET:    return @"GET";
        case URLRequest::HTTPMethod::POST:   return @"POST";
        case URLRequest::HTTPMethod::PUT:    return @"PUT";
        case URLRequest::HTTPMethod::DELETE: return @"DELETE";
        case URLRequest::HTTPMethod::HEAD:   return @"HEAD";
    }
    return @"GET";
}

Error URLSession::sendSynchronousRequest(
    const URLRequest& request,
    Data& outData,
    HTTPURLResponse& outResponse)
{
    @autoreleasepool {
        // Build NSURL from our URL
        std::string urlStr = request.url().absoluteString();
        NSString* nsUrlStr = [NSString stringWithUTF8String:urlStr.c_str()];
        NSURL* nsUrl = [NSURL URLWithString:nsUrlStr];

        if (!nsUrl) {
            return Error(Error::InvalidURL, "Invalid URL: " + urlStr);
        }

        // Build NSMutableURLRequest
        NSMutableURLRequest* nsRequest = [NSMutableURLRequest requestWithURL:nsUrl];
        nsRequest.HTTPMethod = httpMethodString(request.httpMethod());
        nsRequest.timeoutInterval = request.timeoutInterval();

        // Copy headers
        for (const auto& header : request.allHTTPHeaderFields()) {
            NSString* field = [NSString stringWithUTF8String:header.first.c_str()];
            NSString* value = [NSString stringWithUTF8String:header.second.c_str()];
            [nsRequest setValue:value forHTTPHeaderField:field];
        }

        // Copy body
        const auto& body = request.httpBody();
        if (!body.empty()) {
            nsRequest.HTTPBody = [NSData dataWithBytes:body.bytes()
                                                length:body.length()];
        }

        // Dispatch synchronous request using semaphore
        __block NSData* responseData = nil;
        __block NSURLResponse* urlResponse = nil;
        __block NSError* nsError = nil;

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);

        NSURLSessionDataTask* task =
            [[NSURLSession sharedSession] dataTaskWithRequest:nsRequest
                completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
                    responseData = data;
                    urlResponse = response;
                    nsError = error;
                    dispatch_semaphore_signal(sem);
                }];
        [task resume];

        // Blocking as on the Mac, but yielding meanwhile: the preview's
        // engine (and Code Beige) carry on while the app waits.
        while (dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_MSEC)) != 0) {
            ClassicPreviewYieldToAnyThread();
        }

        // Handle error
        if (nsError) {
            std::string msg = nsError.localizedDescription
                ? [nsError.localizedDescription UTF8String]
                : "Unknown error";
            return Error(Error::ConnectionFailed, msg);
        }

        // Map response
        if ([urlResponse isKindOfClass:[NSHTTPURLResponse class]]) {
            NSHTTPURLResponse* httpResponse = (NSHTTPURLResponse*)urlResponse;
            outResponse.setStatusCode((int)httpResponse.statusCode);

            // Copy response headers
            NSDictionary* headers = httpResponse.allHeaderFields;
            for (NSString* key in headers) {
                NSString* value = headers[key];
                outResponse.setHeader(
                    [key UTF8String],
                    [value UTF8String]
                );
            }
        }

        // Copy response data
        if (responseData && responseData.length > 0) {
            outData = Data((const char*)responseData.bytes, responseData.length);
        }

        return Error::none();
    }
}

void URLSession::processPendingEvents() {
    // No-op — Foundation handles networking asynchronously
}

} // namespace Net
