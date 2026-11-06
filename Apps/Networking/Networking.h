/*
 * Networking - A Foundation-inspired networking library for Classic Mac OS
 *
 * This library provides a modern, Foundation-like API for making HTTP requests
 * on Classic Mac OS, built on top of Open Transport.
 *
 * Key types (modeled after Apple's Foundation):
 *   - URL: Represents a URL with host, port, path components
 *   - URLRequest: Configures an HTTP request (method, headers, body)
 *   - URLResponse: Contains response status, headers
 *   - HTTPURLResponse: HTTP-specific response with status code
 *   - URLSession: Executes requests and delivers results
 *   - Data: Simple byte buffer for request/response bodies
 *
 * Example usage:
 *
 *   URL url("http://numbersapi.com/42");
 *   URLRequest request(url);
 *
 *   URLSession session;
 *   session.dataTask(request, [](Data data, URLResponse response, Error error) {
 *       if (!error) {
 *           std::string body(data.bytes(), data.length());
 *           // Use the response...
 *       }
 *   });
 *
 * Integration with TCA:
 *
 *   return Effect<Action>::run([request](auto send) {
 *       URLSession::shared().dataTask(request, [send](Data data, auto, auto error) {
 *           if (error) {
 *               send(Action::RequestFailed(error));
 *           } else {
 *               send(Action::RequestSucceeded(data.string()));
 *           }
 *       });
 *   });
 */

#pragma once

#include <string>
#include <functional>
#include <vector>
#include <memory>
#include <map>

// Forward declare PowerPlant types we'll use internally
// (Users of this library don't need PowerPlant headers)

namespace Net {

// ============================================================================
// Error - Represents network errors
// ============================================================================

class Error {
public:
    enum Code {
        None = 0,
        InvalidURL,
        ConnectionFailed,
        Timeout,
        DNSLookupFailed,
        RequestCancelled,
        InvalidResponse,
        Unknown
    };

    Error() : mCode(None) {}
    explicit Error(Code code, const std::string& message = "")
        : mCode(code), mMessage(message) {}

    explicit operator bool() const { return mCode != None; }
    Code code() const { return mCode; }
    const std::string& message() const { return mMessage; }

    static Error none() { return Error(); }

private:
    Code mCode;
    std::string mMessage;
};

// ============================================================================
// Data - Simple byte buffer (like Foundation's Data)
// ============================================================================

class Data {
public:
    Data() = default;

    Data(const char* bytes, size_t length)
        : mBytes(bytes, bytes + length) {}

    explicit Data(const std::string& str)
        : mBytes(str.begin(), str.end()) {}

    const char* bytes() const {
        return mBytes.empty() ? nullptr : mBytes.data();
    }

    size_t length() const { return mBytes.size(); }
    bool empty() const { return mBytes.empty(); }

    std::string string() const {
        return std::string(mBytes.begin(), mBytes.end());
    }

    void append(const char* bytes, size_t length) {
        mBytes.insert(mBytes.end(), bytes, bytes + length);
    }

    void clear() { mBytes.clear(); }

private:
    std::vector<char> mBytes;
};

// ============================================================================
// URL - Represents a URL (like Foundation's URL)
// ============================================================================

class URL {
public:
    URL() : mPort(80) {}

    explicit URL(const std::string& urlString) {
        parse(urlString);
    }

    // Components
    const std::string& scheme() const { return mScheme; }
    const std::string& host() const { return mHost; }
    int port() const { return mPort; }
    const std::string& path() const { return mPath; }
    const std::string& query() const { return mQuery; }

    // Full URL string
    std::string absoluteString() const;

    // Validation
    bool isValid() const { return !mHost.empty(); }

private:
    void parse(const std::string& urlString);

    std::string mScheme;
    std::string mHost;
    int mPort;
    std::string mPath;
    std::string mQuery;
};

// ============================================================================
// URLRequest - Configures an HTTP request (like Foundation's URLRequest)
// ============================================================================

class URLRequest {
public:
    enum class HTTPMethod {
        GET,
        POST,
        PUT,
        DELETE,
        HEAD
    };

    explicit URLRequest(const URL& url)
        : mURL(url)
        , mMethod(HTTPMethod::GET)
        , mTimeoutInterval(30)
    {}

    // URL
    const URL& url() const { return mURL; }
    void setURL(const URL& url) { mURL = url; }

    // HTTP Method
    HTTPMethod httpMethod() const { return mMethod; }
    void setHTTPMethod(HTTPMethod method) { mMethod = method; }

    // Headers
    void setValue(const std::string& value, const std::string& field) {
        mHeaders[field] = value;
    }
    std::string value(const std::string& field) const {
        auto it = mHeaders.find(field);
        return it != mHeaders.end() ? it->second : "";
    }
    const std::map<std::string, std::string>& allHTTPHeaderFields() const {
        return mHeaders;
    }

    // Body
    void setHTTPBody(const Data& body) { mBody = body; }
    const Data& httpBody() const { return mBody; }

    // Timeout
    int timeoutInterval() const { return mTimeoutInterval; }
    void setTimeoutInterval(int seconds) { mTimeoutInterval = seconds; }

private:
    URL mURL;
    HTTPMethod mMethod;
    std::map<std::string, std::string> mHeaders;
    Data mBody;
    int mTimeoutInterval;
};

// ============================================================================
// URLResponse - Base response class (like Foundation's URLResponse)
// ============================================================================

class URLResponse {
public:
    URLResponse() = default;
    explicit URLResponse(const URL& url) : mURL(url) {}

    const URL& url() const { return mURL; }
    int64_t expectedContentLength() const { return mExpectedContentLength; }
    const std::string& mimeType() const { return mMIMEType; }

protected:
    URL mURL;
    int64_t mExpectedContentLength = -1;
    std::string mMIMEType;
};

// ============================================================================
// HTTPURLResponse - HTTP-specific response (like Foundation's HTTPURLResponse)
// ============================================================================

class HTTPURLResponse : public URLResponse {
public:
    HTTPURLResponse() : mStatusCode(0) {}

    int statusCode() const { return mStatusCode; }
    void setStatusCode(int code) { mStatusCode = code; }

    const std::map<std::string, std::string>& allHeaderFields() const {
        return mHeaders;
    }
    void setHeader(const std::string& field, const std::string& value) {
        mHeaders[field] = value;
    }

    // Convenience
    bool isSuccess() const { return mStatusCode >= 200 && mStatusCode < 300; }

private:
    int mStatusCode;
    std::map<std::string, std::string> mHeaders;
};

// ============================================================================
// URLSessionDataTask - Represents an in-progress request
// ============================================================================

class URLSessionDataTask {
public:
    using TaskIdentifier = uint32_t;

    enum class State {
        Suspended,
        Running,
        Canceling,
        Completed
    };

    TaskIdentifier taskIdentifier() const { return mIdentifier; }
    State state() const { return mState; }

    void cancel();
    void resume();
    void suspend();

private:
    friend class URLSession;

    URLSessionDataTask(TaskIdentifier id) : mIdentifier(id), mState(State::Suspended) {}

    TaskIdentifier mIdentifier;
    State mState;
    bool mCancelled = false;
};

// ============================================================================
// URLSession - Executes requests (like Foundation's URLSession)
// ============================================================================

class URLSession {
public:
    using CompletionHandler = std::function<void(Data, HTTPURLResponse, Error)>;

    URLSession();
    ~URLSession();

    // Singleton for convenience
    static URLSession& shared();

    // Create and start a data task
    std::shared_ptr<URLSessionDataTask> dataTask(
        const URLRequest& request,
        CompletionHandler completionHandler
    );

    // Synchronous request (blocks until complete)
    // Use this for simpler integration in single-threaded Classic Mac apps
    Error sendSynchronousRequest(
        const URLRequest& request,
        Data& outData,
        HTTPURLResponse& outResponse
    );

    // Process pending network events (call from event loop)
    void processPendingEvents();

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;

    // Lazy initialization of Impl
    Impl& getImpl();

    uint32_t mNextTaskId = 1;
};

// ============================================================================
// Convenience functions
// ============================================================================

// Simple GET request returning string body
inline std::string fetchString(const URL& url, Error& outError) {
    URLRequest request(url);
    Data data;
    HTTPURLResponse response;
    outError = URLSession::shared().sendSynchronousRequest(request, data, response);
    if (outError) return "";
    return data.string();
}

} // namespace Net
