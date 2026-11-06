/*
 * AsyncGraphQLClient - Async GraphQL client using a single worker thread
 *
 * Uses a command-based pattern:
 * 1. Queue a command (query, mutation)
 * 2. Worker thread processes it (HTTP POST to GraphQL endpoint)
 * 3. Poll for completion in event loop
 *
 * This avoids crashes from creating new threads for each operation.
 *
 * Usage:
 *
 *   // Initialize (call once at startup)
 *   GraphQL::AsyncGraphQLClient::initialize("http://proxy.example.com/starwars/graphql");
 *
 *   // Queue a query
 *   GraphQL::AsyncGraphQLClient::queryAsync(
 *       "query { allFilms { films { id title } } }",
 *       {},  // no variables
 *       ActionType::FilmsLoaded
 *   );
 *
 *   // In event loop
 *   while (window.processEvent()) {
 *       Thread::yield();
 *       GraphQL::AsyncGraphQLClient::processCompletions(store, cache);
 *   }
 *
 *   // Shutdown
 *   GraphQL::AsyncGraphQLClient::shutdown();
 */

#pragma once

#include "GraphQLCache.h"
#include "ComposableArchitecture.h"
#include <Threads.h>
#include <string>
#include <functional>
#include <map>

namespace GraphQL {

// Command types for the worker thread
enum class GraphQLCommand {
    None,
    Query,
    Mutation
};

// Shared state between main thread and worker thread
// Uses fixed-size buffers to avoid memory allocation issues in worker thread
struct GraphQLAsyncState {
    // Command (set by main thread, read by worker)
    volatile GraphQLCommand command = GraphQLCommand::None;
    volatile bool resultReady = false;
    volatile bool hasError = false;

    // Input parameters
    char endpoint[256];
    char authHeader[512];        // Authorization header value (e.g. "Bearer xxx")
    char queryString[8192];      // GraphQL query string
    char variables[2048];        // JSON string of variables
    bool variablesAreJSON = false;  // variables holds typed JSON (sendAsync), not strings
    char rootKey[256];           // Where the response is kept in the cache, or empty

    // Output
    char* responseBody = nullptr;  // Raw JSON response: responseCapacity bytes, allocated once
    int responseCapacity = 0;
    int responseLength;
    char errorMessage[256];

    // Which action type to dispatch on completion
    // This maps to an enum in the app
    int completionActionType;

    GraphQLAsyncState() {
        endpoint[0] = 0;
        rootKey[0] = 0;
        authHeader[0] = 0;
        queryString[0] = 0;
        variables[0] = 0;
        responseLength = 0;
        errorMessage[0] = 0;
        completionActionType = 0;
    }
};

class AsyncGraphQLClient {
public:
    // The largest response kept, and the worker thread's stack, unless an
    // app says otherwise: an app with small replies and a small partition
    // (Chonky on a 1.25 MB Mac) can ask for less.
    static const int kDefaultResponseCapacity = 128 * 1024;
    static const long kDefaultWorkerStack = 64 * 1024;

    // Initialize - creates worker thread and sets GraphQL endpoint
    static bool initialize(const std::string& endpoint, int responseCapacity = kDefaultResponseCapacity,
                           long workerStack = kDefaultWorkerStack);

    // Initialize in synchronous-only mode - sets endpoint, no thread creation
    // Use this when you only need querySynchronous() and don't want threading
    static void initializeSyncOnly(const std::string& endpoint, int responseCapacity = kDefaultResponseCapacity);

    // Set authorization header (e.g. "Bearer <token>")
    // Must be called after initialize/initializeSyncOnly
    static void setAuthorizationHeader(const std::string& value);

    // Shutdown - terminates worker thread
    static void shutdown();

    // Queue a GraphQL query (async - returns immediately)
    // completionActionType is used by processCompletions to know which action to dispatch
    static void queryAsync(const std::string& query,
                           const std::map<std::string, std::string>& variables,
                           int completionActionType);

    // Queue a query or mutation with typed JSON variables (numbers stay
    // numbers), keeping its normalized response in the cache under rootKey.
    // The generated Operations::<Name>::send uses this. While another
    // operation is running it waits its turn (processCompletions starts it);
    // the same request already waiting isn't queued twice.
    static void sendAsync(GraphQLCommand command, const std::string& document,
                          const std::string& variablesJSON, int completionActionType,
                          const std::string& rootKey);

    // Queue a GraphQL mutation (async - returns immediately)
    static void mutationAsync(const std::string& mutation,
                              const std::map<std::string, std::string>& variables,
                              int completionActionType);

    // Check if an operation is pending
    static bool isOperationPending();

    // Operations sent with sendAsync that are waiting for the one running.
    static int queuedCount();

    // Get the pending operation type (for debugging)
    static GraphQLCommand pendingOperationType();

    // Drain a completed result without dispatching to the store.
    // Use when waiting for a fire-and-forget mutation to finish so we can
    // send the next one. Returns true if a result was drained.
    static bool drainPendingResult();

    // Process completions - call from event loop
    // Parses JSON, normalizes into cache, returns true if completed
    // Template so it can dispatch appropriate action types
    template<typename State, typename Action>
    static bool processCompletions(TCA::Store<State, Action>& store,
                                   GraphQLCache& cache,
                                   std::function<Action(int, bool, const std::string&)> actionBuilder);

    // The same for an app with its own event loop and no store: once a
    // response is in the cache, onComplete gets the completion action's
    // number, whether it succeeded, and the error if not. Read what came back
    // with the generated Operations::<Name>::read(cache, variables).
    static bool processCompletions(GraphQLCache& cache,
                                   const std::function<void(int action, bool ok, const std::string& error)>& onComplete);

    // Synchronous query - blocks until complete
    // Use for simpler cases or when threading isn't available
    static bool querySynchronous(const std::string& query,
                                 const std::map<std::string, std::string>& variables,
                                 GraphQLCache& cache,
                                 std::string& outError);

    // Get raw response (for debugging or custom parsing)
    static const char* getLastResponse();
    static int getLastResponseLength();

private:
    struct Completion {
        int actionType = 0;
        bool ok = false;
        std::string error;
    };
    // A finished operation's result, its data normalized into the cache (or
    // the error); false while none has finished. The caller reports it, then
    // calls finishCompletion().
    static bool takeCompletion(GraphQLCache& cache, Completion& done);
    static void finishCompletion();
    static GraphQLAsyncState& getState();
    static void workerThreadMain();
    static void* workerThreadEntry(void* param);
    static void wakeWorkerThread();
    static void startQueued();

    static std::string buildRequestBodyJSON(const char* query, const char* variablesJSON);
    static std::string buildRequestBody(const std::string& query,
                                        const std::map<std::string, std::string>& variables);

    static bool executeHTTPPost(const char* endpoint,
                                const char* body,
                                char* outResponse,
                                int maxResponseLen,
                                int& outResponseLen,
                                char* outError,
                                int maxErrorLen);
};

// Template implementation
template<typename State, typename Action>
bool AsyncGraphQLClient::processCompletions(
    TCA::Store<State, Action>& store,
    GraphQLCache& cache,
    std::function<Action(int, bool, const std::string&)> actionBuilder)
{
    Completion done;
    if (!takeCompletion(cache, done)) return false;
    // Dispatched before the buffer is cleared: the reducer may read the raw
    // response through getLastResponse().
    store.send(actionBuilder(done.actionType, done.ok, done.error));
    finishCompletion();
    return true;
}

} // namespace GraphQL
