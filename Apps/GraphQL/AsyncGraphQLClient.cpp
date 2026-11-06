/*
 * AsyncGraphQLClient.cpp - Worker thread implementation for GraphQL queries
 *
 * Uses semaphore-based blocking similar to PowerPlant's LThread/LSemaphore.
 */

#include "AsyncGraphQLClient.h"
#include "Networking.h"
#include "Semaphore.h"
#include "Thread.h"
#include "JSONCodable.h"
#include <cstring>
#include <cstdio>
#include <deque>

namespace GraphQL {

// Static state
// NOTE: GraphQLAsyncState is ~13KB of fixed-size buffers (queryString[8192],
// etc) plus the response buffer, 128KB unless initialize() asks for less. It's
// heap-allocated so apps that never make a request don't pay for it in their
// memory partition.
static GraphQLAsyncState* gAsyncState = nullptr;
static int gResponseCapacity = AsyncGraphQLClient::kDefaultResponseCapacity;
static long gWorkerStack = AsyncGraphQLClient::kDefaultWorkerStack;
static ThreadID gWorkerThreadId = kNoThreadID;
static volatile bool gWorkerRunning = false;
static volatile bool gShutdownRequested = false;

// Semaphore for waking the worker thread
static Thread::Semaphore* gWorkSemaphore = nullptr;

// sendAsync operations waiting for the running one, oldest first.
struct QueuedOperation {
    GraphQLCommand command;
    std::string document;
    std::string variablesJSON;
    int completionActionType;
    std::string rootKey;
};
static std::deque<QueuedOperation> gQueue;

// Stack size for worker thread (64KB)

// The endpoint and Authorization header, kept here until the first request:
// the state holds a 128 KB response buffer, which an app that never sends a
// GraphQL request (Notion SE talking to Notion directly) shouldn't pay for.
static char gEndpoint[256];
static char gAuthHeader[512];

GraphQLAsyncState& AsyncGraphQLClient::getState() {
    if (!gAsyncState) {
        gAsyncState = new GraphQLAsyncState();
        gAsyncState->responseCapacity = gResponseCapacity;
        gAsyncState->responseBody = new char[gResponseCapacity];
        gAsyncState->responseBody[0] = 0;
        std::strcpy(gAsyncState->endpoint, gEndpoint);
        std::strcpy(gAsyncState->authHeader, gAuthHeader);
    }
    return *gAsyncState;
}

// Worker thread entry point
void* AsyncGraphQLClient::workerThreadEntry(void* /*param*/) {
    workerThreadMain();
    gWorkerRunning = false;
    return nullptr;
}

// Worker thread main loop
void AsyncGraphQLClient::workerThreadMain() {
    auto& state = getState();

    while (!gShutdownRequested) {
        // Wait for work using semaphore
        if (gWorkSemaphore) {
            OSErr err = gWorkSemaphore->wait(Thread::kWaitForever);
            if (err != noErr || gShutdownRequested) {
                continue;
            }
        }

        // Process the command
        switch (state.command) {
            case GraphQLCommand::Query:
            case GraphQLCommand::Mutation: {
                // Build request body - parse variables from JSON string if present
                std::map<std::string, std::string> vars;
                if (state.variablesAreJSON) {
                    // Typed variables go in as they are.
                } else if (state.variables[0] != 0) {
                    // Parse the JSON variables string back to a map
                    auto varsResult = JSON::parse(state.variables);
                    if (!varsResult.hasError() && varsResult.value.isObject()) {
                        JSON::ObjectNode* node = varsResult.value.objectBegin();
                        while (node) {
                            if (node->value && node->value->isString()) {
                                vars[node->key] = node->value->stringValue;
                            }
                            node = node->next;
                        }
                    }
                }

                std::string body = state.variablesAreJSON
                    ? buildRequestBodyJSON(state.queryString, state.variables)
                    : buildRequestBody(state.queryString, vars);

                // Execute HTTP POST
                bool ok = executeHTTPPost(
                    state.endpoint,
                    body.c_str(),
                    state.responseBody,
                    state.responseCapacity,
                    state.responseLength,
                    state.errorMessage,
                    sizeof(state.errorMessage)
                );

                state.hasError = !ok;
                state.resultReady = true;
                break;
            }

            case GraphQLCommand::None:
            default:
                break;
        }
    }
}

// Build JSON request body for GraphQL
std::string AsyncGraphQLClient::buildRequestBody(
    const std::string& query,
    const std::map<std::string, std::string>& variables)
{
    JSON::Value root = JSON::Value::object();
    root.set("query", new JSON::Value(JSON::Value::string(query)));

    if (!variables.empty()) {
        JSON::Value* varsObj = new JSON::Value(JSON::Value::object());
        for (const auto& pair : variables) {
            // Detect boolean values and convert appropriately
            if (pair.second == "true") {
                varsObj->set(pair.first.c_str(), new JSON::Value(JSON::Value::boolean(true)));
            } else if (pair.second == "false") {
                varsObj->set(pair.first.c_str(), new JSON::Value(JSON::Value::boolean(false)));
            } else {
                varsObj->set(pair.first.c_str(), new JSON::Value(JSON::Value::string(pair.second)));
            }
        }
        root.set("variables", varsObj);
    }

    return JSON::serialize(root);
}


// Execute HTTP POST using the Networking library
bool AsyncGraphQLClient::executeHTTPPost(
    const char* endpoint,
    const char* body,
    char* outResponse,
    int maxResponseLen,
    int& outResponseLen,
    char* outError,
    int maxErrorLen)
{
    Net::URL url(endpoint);
    Net::URLRequest request(url);
    request.setHTTPMethod(Net::URLRequest::HTTPMethod::POST);
    request.setValue("application/json", "Content-Type");
    request.setValue("application/json", "Accept");
    if (getState().authHeader[0] != 0) {
        request.setValue(getState().authHeader, "Authorization");
    }
    request.setHTTPBody(Net::Data(body));

    Net::Data responseData;
    Net::HTTPURLResponse response;
    Net::Error error = Net::URLSession::shared().sendSynchronousRequest(
        request, responseData, response
    );

    if (error) {
        std::strncpy(outError, error.message().c_str(), maxErrorLen - 1);
        outError[maxErrorLen - 1] = 0;
        outResponseLen = 0;
        return false;
    }

    if (!response.isSuccess()) {
        char buf[128];
        std::sprintf(buf, "HTTP error: %d", response.statusCode());
        std::strncpy(outError, buf, maxErrorLen - 1);
        outError[maxErrorLen - 1] = 0;
        outResponseLen = 0;
        return false;
    }

    // Copy response
    int len = responseData.length();
    if (len > maxResponseLen - 1) {
        len = maxResponseLen - 1;
    }
    std::memcpy(outResponse, responseData.bytes(), len);
    outResponse[len] = 0;
    outResponseLen = len;

    return true;
}

void AsyncGraphQLClient::setAuthorizationHeader(const std::string& value) {
    std::strncpy(gAuthHeader, value.c_str(), sizeof(gAuthHeader) - 1);
    gAuthHeader[sizeof(gAuthHeader) - 1] = 0;
    if (gAsyncState) std::strcpy(gAsyncState->authHeader, gAuthHeader);
}

// Initialize (sync-only mode - no thread creation)
void AsyncGraphQLClient::initializeSyncOnly(const std::string& endpoint, int responseCapacity) {
    // Takes effect when the buffer is made, at the first request.
    if (!gAsyncState && responseCapacity > 0) gResponseCapacity = responseCapacity;
    std::strncpy(gEndpoint, endpoint.c_str(), sizeof(gEndpoint) - 1);
    gEndpoint[sizeof(gEndpoint) - 1] = 0;
    if (gAsyncState) std::strcpy(gAsyncState->endpoint, gEndpoint);
}

// Initialize
bool AsyncGraphQLClient::initialize(const std::string& endpoint, int responseCapacity, long workerStack) {
    if (gWorkerRunning) {
        return true;
    }

    initializeSyncOnly(endpoint, responseCapacity);
    if (workerStack > 0) gWorkerStack = workerStack;

    if (!Thread::isAvailable()) {
        // Thread Manager not available, will run synchronously
        return false;
    }

    gShutdownRequested = false;

    // Create semaphore
    gWorkSemaphore = new Thread::Semaphore(0);

    // Create worker thread
    OSErr err = NewThread(
        kCooperativeThread,
        NewThreadEntryUPP(workerThreadEntry),
        nullptr,
        gWorkerStack,
        kCreateIfNeeded,
        nullptr,
        &gWorkerThreadId
    );

    if (err != noErr || gWorkerThreadId == kNoThreadID) {
        delete gWorkSemaphore;
        gWorkSemaphore = nullptr;
        return false;
    }

    gWorkerRunning = true;
    Thread::incrementActiveCount();
    return true;
}

void AsyncGraphQLClient::shutdown() {
    gQueue.clear();
    if (!gWorkerRunning) {
        return;
    }

    gShutdownRequested = true;

    // Wake worker thread so it can see shutdown flag
    if (gWorkSemaphore) {
        gWorkSemaphore->signal();
    }

    // Give worker thread a chance to exit
    for (int i = 0; i < 100 && gWorkerRunning; i++) {
        YieldToAnyThread();
    }

    if (gWorkerThreadId != kNoThreadID) {
        DisposeThread(gWorkerThreadId, nullptr, false);
        gWorkerThreadId = kNoThreadID;
    }

    delete gWorkSemaphore;
    gWorkSemaphore = nullptr;

    Thread::decrementActiveCount();
    gWorkerRunning = false;
}

void AsyncGraphQLClient::wakeWorkerThread() {
    if (gWorkSemaphore) {
        gWorkSemaphore->signal();
    }
}

std::string AsyncGraphQLClient::buildRequestBodyJSON(const char* query, const char* variablesJSON) {
    JSON::Value root = JSON::Value::object();
    root.set("query", new JSON::Value(JSON::Value::string(query)));
    if (variablesJSON && variablesJSON[0]) {
        auto parsed = JSON::parse(variablesJSON);
        if (!parsed.hasError() && parsed.value.isObject()) {
            root.set("variables", new JSON::Value(std::move(parsed.value)));
        }
    }
    return JSON::serialize(root);
}

void AsyncGraphQLClient::sendAsync(GraphQLCommand command, const std::string& document,
                                   const std::string& variablesJSON, int completionActionType,
                                   const std::string& rootKey) {
    auto& state = getState();
    if (state.command != GraphQLCommand::None) {
        // One at a time: wait for the running operation.
        for (const auto& queued : gQueue) {
            if (queued.document == document && queued.variablesJSON == variablesJSON &&
                queued.rootKey == rootKey && queued.completionActionType == completionActionType) return;
        }
        gQueue.push_back({command, document, variablesJSON, completionActionType, rootKey});
        return;
    }

    std::strncpy(state.queryString, document.c_str(), sizeof(state.queryString) - 1);
    state.queryString[sizeof(state.queryString) - 1] = 0;
    std::strncpy(state.variables, variablesJSON.c_str(), sizeof(state.variables) - 1);
    state.variables[sizeof(state.variables) - 1] = 0;
    state.variablesAreJSON = true;
    std::strncpy(state.rootKey, rootKey.c_str(), sizeof(state.rootKey) - 1);
    state.rootKey[sizeof(state.rootKey) - 1] = 0;
    state.completionActionType = completionActionType;

    if (!gWorkerRunning) {
        std::string body = buildRequestBodyJSON(state.queryString, state.variables);
        bool ok = executeHTTPPost(state.endpoint, body.c_str(), state.responseBody, state.responseCapacity,
                                  state.responseLength, state.errorMessage, sizeof(state.errorMessage));
        state.hasError = !ok;
        state.command = command;
        state.resultReady = true;
        return;
    }
    state.hasError = false;
    state.resultReady = false;
    state.command = command;
    wakeWorkerThread();
}

void AsyncGraphQLClient::queryAsync(
    const std::string& query,
    const std::map<std::string, std::string>& variables,
    int completionActionType)
{
    auto& state = getState();

    if (state.command != GraphQLCommand::None) {
        // Operation already pending
        return;
    }

    // Copy query
    std::strncpy(state.queryString, query.c_str(), sizeof(state.queryString) - 1);
    state.queryString[sizeof(state.queryString) - 1] = 0;

    // Build variables JSON if provided
    if (!variables.empty()) {
        JSON::Value varsObj = JSON::Value::object();
        for (const auto& pair : variables) {
            varsObj.set(pair.first.c_str(), new JSON::Value(JSON::Value::string(pair.second)));
        }
        std::string varsStr = JSON::serialize(varsObj);
        std::strncpy(state.variables, varsStr.c_str(), sizeof(state.variables) - 1);
        state.variables[sizeof(state.variables) - 1] = 0;
    } else {
        state.variables[0] = 0;
    }

    state.completionActionType = completionActionType;
    state.variablesAreJSON = false;
    state.rootKey[0] = 0;

    if (!gWorkerRunning) {
        // Run synchronously
        std::string body = buildRequestBody(query, variables);
        bool ok = executeHTTPPost(
            state.endpoint,
            body.c_str(),
            state.responseBody,
            state.responseCapacity,
            state.responseLength,
            state.errorMessage,
            sizeof(state.errorMessage)
        );
        state.hasError = !ok;
        state.command = GraphQLCommand::Query;
        state.resultReady = true;
        return;
    }

    state.hasError = false;
    state.resultReady = false;
    state.command = GraphQLCommand::Query;
    wakeWorkerThread();
}

void AsyncGraphQLClient::mutationAsync(
    const std::string& mutation,
    const std::map<std::string, std::string>& variables,
    int completionActionType)
{
    auto& state = getState();

    if (state.command != GraphQLCommand::None) {
        return;
    }

    std::strncpy(state.queryString, mutation.c_str(), sizeof(state.queryString) - 1);
    state.queryString[sizeof(state.queryString) - 1] = 0;

    if (!variables.empty()) {
        JSON::Value varsObj = JSON::Value::object();
        for (const auto& pair : variables) {
            varsObj.set(pair.first.c_str(), new JSON::Value(JSON::Value::string(pair.second)));
        }
        std::string varsStr = JSON::serialize(varsObj);
        std::strncpy(state.variables, varsStr.c_str(), sizeof(state.variables) - 1);
        state.variables[sizeof(state.variables) - 1] = 0;
    } else {
        state.variables[0] = 0;
    }

    state.completionActionType = completionActionType;
    state.variablesAreJSON = false;
    state.rootKey[0] = 0;

    if (!gWorkerRunning) {
        std::string body = buildRequestBody(mutation, variables);
        bool ok = executeHTTPPost(
            state.endpoint,
            body.c_str(),
            state.responseBody,
            state.responseCapacity,
            state.responseLength,
            state.errorMessage,
            sizeof(state.errorMessage)
        );
        state.hasError = !ok;
        state.command = GraphQLCommand::Mutation;
        state.resultReady = true;
        return;
    }

    state.hasError = false;
    state.resultReady = false;
    state.command = GraphQLCommand::Mutation;
    wakeWorkerThread();
}

bool AsyncGraphQLClient::takeCompletion(GraphQLCache& cache, Completion& done) {
    // Nothing running (or nothing ever sent, so no state yet): start the
    // next queued operation, if there is one.
    if (!isOperationPending()) {
        startQueued();
        return false;
    }
    auto& state = getState();
    if (!state.resultReady) return false;
    state.resultReady = false;
    state.command = GraphQLCommand::None;
    done.actionType = state.completionActionType;
    if (state.hasError) {
        done.ok = false;
        done.error = state.errorMessage;
        state.hasError = false;
        state.errorMessage[0] = 0;
        return true;
    }
    // Parse JSON and normalize into cache
    std::string responseStr(state.responseBody, state.responseLength);
    auto result = JSON::parse(responseStr);
    if (result.hasError()) {
        done.ok = false;
        done.error = "Failed to parse GraphQL response: " + result.error.message;
        return true;
    }
    JSON::Value* data = result.value.get("data");
    if (data) cache.normalize(*data, std::string(state.rootKey));
    state.rootKey[0] = 0;
    // GraphQL errors
    const JSON::Value* errors = result.value.get("errors");
    if (errors && errors->isArray() && errors->size() > 0) {
        const JSON::Value* firstError = errors->at(0);
        const JSON::Value* message = firstError ? firstError->get("message") : nullptr;
        if (message && message->isString()) {
            done.ok = false;
            done.error = message->stringValue;
            return true;
        }
    }
    done.ok = true;
    done.error.clear();
    return true;
}

void AsyncGraphQLClient::finishCompletion() {
    auto& state = getState();
    state.responseBody[0] = 0;
    state.responseLength = 0;
}

bool AsyncGraphQLClient::processCompletions(
    GraphQLCache& cache, const std::function<void(int, bool, const std::string&)>& onComplete) {
    Completion done;
    if (!takeCompletion(cache, done)) return false;
    onComplete(done.actionType, done.ok, done.error);
    finishCompletion();
    return true;
}

bool AsyncGraphQLClient::isOperationPending() {
    return gAsyncState && gAsyncState->command != GraphQLCommand::None;
}

int AsyncGraphQLClient::queuedCount() {
    return static_cast<int>(gQueue.size());
}

void AsyncGraphQLClient::startQueued() {
    if (gQueue.empty() || isOperationPending()) return;
    QueuedOperation next = std::move(gQueue.front());
    gQueue.pop_front();
    sendAsync(next.command, next.document, next.variablesJSON, next.completionActionType, next.rootKey);
}

bool AsyncGraphQLClient::drainPendingResult() {
    if (!gAsyncState) return false;
    auto& state = *gAsyncState;
    if (state.resultReady) {
        state.resultReady = false;
        state.command = GraphQLCommand::None;
        state.responseBody[0] = 0;
        state.responseLength = 0;
        return true;
    }
    return false;
}

GraphQLCommand AsyncGraphQLClient::pendingOperationType() {
    return gAsyncState ? gAsyncState->command : GraphQLCommand::None;
}

bool AsyncGraphQLClient::querySynchronous(
    const std::string& query,
    const std::map<std::string, std::string>& variables,
    GraphQLCache& cache,
    std::string& outError)
{
    std::string body = buildRequestBody(query, variables);

    // Use Net::URLSession directly with heap-allocated Net::Data
    // (avoids 32KB stack buffer which is dangerous on 68k)
    Net::URL url(getState().endpoint);
    Net::URLRequest request(url);
    request.setHTTPMethod(Net::URLRequest::HTTPMethod::POST);
    request.setValue("application/json", "Content-Type");
    request.setValue("application/json", "Accept");
    if (getState().authHeader[0] != 0) {
        request.setValue(getState().authHeader, "Authorization");
    }
    request.setHTTPBody(Net::Data(body));

    Net::Data responseData;
    Net::HTTPURLResponse response;
    Net::Error error = Net::URLSession::shared().sendSynchronousRequest(
        request, responseData, response);

    if (error) {
        outError = error.message();
        return false;
    }

    if (!response.isSuccess()) {
        char buf[64];
        std::sprintf(buf, "HTTP %d", response.statusCode());
        outError = buf;
        return false;
    }

    // Parse and normalize (response is heap-allocated in Net::Data)
    auto result = JSON::parse(std::string(responseData.bytes(), responseData.length()));
    if (result.hasError()) {
        outError = "Failed to parse JSON response: " + result.error.message;
        return false;
    }

    JSON::Value* data = result.value.get("data");
    if (data) {
        cache.normalize(*data);
    }

    // Check for GraphQL errors
    const JSON::Value* errors = result.value.get("errors");
    if (errors && errors->isArray() && errors->size() > 0) {
        const JSON::Value* firstError = errors->at(0);
        if (firstError) {
            const JSON::Value* message = firstError->get("message");
            if (message && message->isString()) {
                outError = message->stringValue;
                return false;
            }
        }
    }

    return true;
}

const char* AsyncGraphQLClient::getLastResponse() {
    return gAsyncState ? gAsyncState->responseBody : "";
}

int AsyncGraphQLClient::getLastResponseLength() {
    return gAsyncState ? gAsyncState->responseLength : 0;
}

} // namespace GraphQL
