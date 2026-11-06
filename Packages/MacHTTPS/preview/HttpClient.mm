/*
 * HttpClient.mm - MacHTTPS's client for the native preview, over NSURLSession.
 *
 * Same calls, same answers as the engine: a request blocks its caller until
 * the reply is in, then onComplete gets the response. While it waits it
 * yields like any cooperative thread, so the app's other threads (its UI)
 * keep running.
 */

#include "HttpClient.h"

#import <Foundation/Foundation.h>

// The Toolbox stand-in's YieldToAnyThread, under a name of its own: Apple's
// headers, which Foundation brings, declare a different one.
extern "C" void ClassicPreviewYieldToAnyThread(void);

namespace {

// "Name: value" lines, as the engine appends them to its request.
void addHeaders(NSMutableURLRequest* request, const string& lines) {
    size_t at = 0;
    while (at < lines.size()) {
        size_t end = lines.find("\r\n", at);
        if (end == string::npos) end = lines.size();
        string line = lines.substr(at, end - at);
        size_t colon = line.find(':');
        if (colon != string::npos) {
            string name = line.substr(0, colon);
            size_t value = line.find_first_not_of(' ', colon + 1);
            [request setValue:[NSString stringWithUTF8String:(value == string::npos ? "" : line.c_str() + value)]
                forHTTPHeaderField:[NSString stringWithUTF8String:name.c_str()]];
        }
        at = end + 2;
    }
}

}  // namespace

void HttpClient::Send(const string& method, const string& requestUri, const string* content,
                      std::function<void(const char*, int)> onChunk, std::function<void(HttpResponse&)> onComplete) {
    _response.Reset();
    string address = requestUri.find("://") == string::npos ? _baseUri + requestUri : requestUri;
    NSURL* url = [NSURL URLWithString:[NSString stringWithUTF8String:address.c_str()]];
    if (!url) {
        _response.ErrorMsg = "Bad address: " + address;
        if (onComplete) onComplete(_response);
        return;
    }
    NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:url];
    request.HTTPMethod = [NSString stringWithUTF8String:method.c_str()];
    request.timeoutInterval = 60;
    if (!_authorization.empty()) {
        [request setValue:[NSString stringWithUTF8String:_authorization.c_str()] forHTTPHeaderField:@"Authorization"];
    }
    addHeaders(request, _extraHeaders);
    if (content) {
        request.HTTPBody = [NSData dataWithBytes:content->data() length:content->size()];
        if (![request valueForHTTPHeaderField:@"Content-Type"]) {
            [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
        }
    }

    __block NSData* body = nil;
    __block NSHTTPURLResponse* reply = nil;
    __block NSError* failure = nil;
    __block bool done = false;
    NSURLSessionDataTask* task = [NSURLSession.sharedSession
        dataTaskWithRequest:request
          completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
            body = data;
            reply = (NSHTTPURLResponse*)response;
            failure = error;
            __atomic_store_n(&done, true, __ATOMIC_RELEASE);
          }];
    [task resume];
    // The engine blocks its thread; so does this, yielding meanwhile.
    while (!__atomic_load_n(&done, __ATOMIC_ACQUIRE)) {
        if (_yieldHook) _yieldHook();
        ClassicPreviewYieldToAnyThread();
        usleep(2000);
    }

    if (failure) {
        _response.ErrorCode = failure.code == NSURLErrorTimedOut ? ConnectionTimeout : ConnectionError;
        _response.ErrorMsg = failure.localizedDescription.UTF8String ?: "No connection";
    } else {
        _response.Success = true;
        _response.MessageComplete = true;
        _response.StatusCode = (unsigned int)reply.statusCode;
        if (NSString* location = [reply valueForHTTPHeaderField:@"Location"]) _response.LocationHeader = location.UTF8String;
        if (body.length) {
            if (onChunk) onChunk(static_cast<const char*>(body.bytes), (int)body.length);
            else _response.Content.assign(static_cast<const char*>(body.bytes), body.length);
        }
    }
    if (onComplete) onComplete(_response);
}

void HttpClient::Get(const string& requestUri, std::function<void(HttpResponse&)> onComplete) {
    Send("GET", requestUri, nullptr, nullptr, std::move(onComplete));
}

void HttpClient::Post(const string& requestUri, const string& content, std::function<void(HttpResponse&)> onComplete) {
    Send("POST", requestUri, &content, nullptr, std::move(onComplete));
}

void HttpClient::PostStream(const string& requestUri, const string& content, std::function<void(const char*, int)> onChunk,
                            std::function<void(HttpResponse&)> onComplete) {
    Send("POST", requestUri, &content, std::move(onChunk), std::move(onComplete));
}

void HttpClient::Patch(const string& requestUri, const string& content, std::function<void(HttpResponse&)> onComplete) {
    Send("PATCH", requestUri, &content, nullptr, std::move(onComplete));
}

void HttpClient::PatchWithBody(const string& requestUri, const string& content,
                               std::function<void(HttpResponse&)> onComplete) {
    Send("PATCH", requestUri, &content, nullptr, std::move(onComplete));
}
