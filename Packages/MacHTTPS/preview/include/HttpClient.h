/*
 * HttpClient.h - MacHTTPS's client, for the native preview.
 *
 * The engine's public interface (src/core/net/HttpClient.h, less the Uri
 * overloads), made over Foundation's NSURLSession in HttpClient.mm, so an
 * app's own networking code runs unchanged in Code Beige's preview. Requests
 * block until answered, as the engine's do; while one waits, other
 * cooperative threads run.
 */
#ifndef __HTTP_CLIENT__
#define __HTTP_CLIENT__

#include "HttpResponse.h"

#include <functional>
#include <string>

using namespace std;

class HttpClient {
public:
    enum RequestStatus { Idle, Waiting, Running };

    HttpClient() {}
    explicit HttpClient(string baseUri) : _baseUri(std::move(baseUri)) {}
    void Get(const string& requestUri, std::function<void(HttpResponse&)> onComplete);
    void Post(const string& requestUri, const string& content, std::function<void(HttpResponse&)> onComplete);
    void PostStream(const string& requestUri, const string& content, std::function<void(const char*, int)> onChunk,
                    std::function<void(HttpResponse&)> onComplete);
    void Patch(const string& requestUri, const string& content, std::function<void(HttpResponse&)> onComplete);
    void PatchWithBody(const string& requestUri, const string& content, std::function<void(HttpResponse&)> onComplete);
    void SetAuthorization(string authorization) { _authorization = std::move(authorization); }
    void SetExtraHeaders(const char* headers) { _extraHeaders = headers ? headers : ""; }
    void SetYieldHook(void (*hook)()) { _yieldHook = hook; }
    void ProcessRequests() {}
    void InitThread() {}
    bool WarmUp(const string&) { return true; }
    bool ResumeRejected() const { return false; }
    void CancelStream() {}
    long TicketAgeSeconds() { return -1; }
    void SslFreeAll() {}
    void ForceReconnect() {}
    void ReleaseContent() { string().swap(_response.Content); }

private:
    void Send(const string& method, const string& requestUri, const string* content,
              std::function<void(const char*, int)> onChunk, std::function<void(HttpResponse&)> onComplete);

    string _baseUri;
    string _authorization;
    string _extraHeaders;
    void (*_yieldHook)() = nullptr;
    HttpResponse _response;
};

#endif
