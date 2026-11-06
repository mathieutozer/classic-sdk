/*
 * GraphQLSubscription.h - Polling-based subscription client for Classic Mac
 *
 * Provides a subscription abstraction that uses polling behind the scenes.
 * The client writes standard GraphQL subscription syntax, and this infrastructure
 * handles polling at configurable intervals.
 *
 * Usage:
 *
 *   // Register a subscription
 *   GraphQL::SubscriptionClient::subscribe(
 *       "ListsUpdated",
 *       "query ListsUpdatedPoll($since: Date!) { listsUpdatedSince(since: $since) { ... } }",
 *       {},  // base variables
 *       static_cast<int>(CompletionType::ListsSubscriptionUpdate),
 *       5000  // poll every 5 seconds
 *   );
 *
 *   // In idle loop, call processTick to fire pending polls
 *   GraphQL::SubscriptionClient::processTick(store, cache, actionBuilder);
 *
 *   // On shutdown
 *   GraphQL::SubscriptionClient::unsubscribeAll();
 */

#pragma once

#include "GraphQLCache.h"
#include "AsyncGraphQLClient.h"
#include <string>
#include <map>
#include <vector>
#include <functional>

namespace GraphQL {

struct SubscriptionInfo {
    std::string name;
    std::string pollingQuery;
    std::map<std::string, std::string> variables;
    int completionActionType;
    unsigned long pollIntervalMs;
    unsigned long lastPollTick;
    std::string lastSince;  // ISO8601 timestamp
    bool isPending;
};

class SubscriptionClient {
public:
    // Register a subscription with polling query
    // Returns the subscription name for reference
    static std::string subscribe(
        const std::string& name,
        const std::string& pollingQuery,
        const std::map<std::string, std::string>& variables,
        int completionActionType,
        unsigned long pollIntervalMs = 5000
    );

    // Unsubscribe by name
    static void unsubscribe(const std::string& name);

    // Unsubscribe all
    static void unsubscribeAll();

    // Check if a subscription is active
    static bool isSubscribed(const std::string& name);

    // Update poll interval for a subscription
    static void setPollInterval(const std::string& name, unsigned long intervalMs);

    // Get number of active subscriptions
    static size_t activeCount();

    // Call from idle loop - checks timers and fires one polling query per tick
    // Only fires if no other async operation is pending
    template<typename State, typename Action>
    static void processTick(
        TCA::Store<State, Action>& store,
        GraphQLCache& cache,
        std::function<Action(int, bool, const std::string&)> actionBuilder
    );

    // Get current timestamp in ISO8601 format
    static std::string currentTimestamp();

    // Mark a subscription as no longer pending (called after completion)
    static void markCompleted(int completionActionType);

private:
    static std::map<std::string, SubscriptionInfo>& subscriptions();
    static unsigned long getCurrentTicks();  // TickCount() on Mac
    static unsigned long ticksToMs(unsigned long ticks);
};

// Template implementation
template<typename State, typename Action>
void SubscriptionClient::processTick(
    TCA::Store<State, Action>& store,
    GraphQLCache& cache,
    std::function<Action(int, bool, const std::string&)> actionBuilder)
{
    // Don't start a new poll if an async operation is already in progress
    if (AsyncGraphQLClient::isOperationPending()) {
        return;
    }

    auto& subs = subscriptions();
    if (subs.empty()) {
        return;
    }

    unsigned long currentTicks = getCurrentTicks();

    for (auto& [name, sub] : subs) {
        // Skip if this subscription has a pending request
        if (sub.isPending) {
            continue;
        }

        unsigned long elapsed = ticksToMs(currentTicks - sub.lastPollTick);
        if (elapsed >= sub.pollIntervalMs) {
            // Time to poll
            sub.lastPollTick = currentTicks;
            sub.isPending = true;

            // Build variables with the "since" parameter
            auto vars = sub.variables;
            vars["since"] = sub.lastSince;

            // Update lastSince to now for the next poll
            sub.lastSince = currentTimestamp();

            // Fire the polling query
            AsyncGraphQLClient::queryAsync(sub.pollingQuery, vars, sub.completionActionType);

            // Only fire one query per tick to avoid overwhelming the network
            break;
        }
    }
}

} // namespace GraphQL
