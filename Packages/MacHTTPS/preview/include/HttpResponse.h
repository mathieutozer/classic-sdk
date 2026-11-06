/*
 * HttpResponse.h - MacHTTPS's response, for the native preview: the fields
 * of the engine's own (src/core/net/HttpResponse.h) that apps read.
 */
#ifndef __HTTP_RESPONSE__
#define __HTTP_RESPONSE__

#include <functional>
#include <string>

using namespace std;

enum HttpResponseErrorCode { ConnectionError, ConnectionTimeout, SSLError };

class HttpResponse {
public:
    HttpResponse() { Reset(); }
    void Reset(bool keepDiscardBody = false) {
        Success = false;
        MessageComplete = false;
        StatusCode = 0;
        ErrorCode = ConnectionError;
        ErrorMsg.clear();
        Content.clear();
        LocationHeader.clear();
        ConnectionHeader.clear();
        CurrentHeader.clear();
        if (!keepDiscardBody) discardBody = false;
        skipBody = false;
        bodyLogged = false;
    }
    bool Success;
    bool MessageComplete;
    unsigned int StatusCode;
    HttpResponseErrorCode ErrorCode;
    string ErrorMsg;
    string Content;
    string LocationHeader;
    string ConnectionHeader;
    string CurrentHeader;
    bool discardBody = false;
    bool skipBody = false;
    bool bodyLogged = false;
    std::function<void(const char*, int)> onChunk;
};

#endif
