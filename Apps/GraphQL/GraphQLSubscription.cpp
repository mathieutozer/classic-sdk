/*
 * GraphQLSubscription.cpp - Polling-based subscription client implementation
 */

#include "GraphQLSubscription.h"
#include <Timer.h>  // For TickCount()
#include <time.h>
#include <stdio.h>

namespace GraphQL {

// Static storage for subscriptions
std::map<std::string, SubscriptionInfo>& SubscriptionClient::subscriptions() {
    static std::map<std::string, SubscriptionInfo> subs;
    return subs;
}

std::string SubscriptionClient::subscribe(
    const std::string& name,
    const std::string& pollingQuery,
    const std::map<std::string, std::string>& variables,
    int completionActionType,
    unsigned long pollIntervalMs)
{
    SubscriptionInfo info;
    info.name = name;
    info.pollingQuery = pollingQuery;
    info.variables = variables;
    info.completionActionType = completionActionType;
    info.pollIntervalMs = pollIntervalMs;
    info.lastPollTick = getCurrentTicks();
    info.lastSince = currentTimestamp();  // Start from now
    info.isPending = false;

    subscriptions()[name] = info;
    return name;
}

void SubscriptionClient::unsubscribe(const std::string& name) {
    auto& subs = subscriptions();
    auto it = subs.find(name);
    if (it != subs.end()) {
        subs.erase(it);
    }
}

void SubscriptionClient::unsubscribeAll() {
    subscriptions().clear();
}

bool SubscriptionClient::isSubscribed(const std::string& name) {
    return subscriptions().find(name) != subscriptions().end();
}

void SubscriptionClient::setPollInterval(const std::string& name, unsigned long intervalMs) {
    auto& subs = subscriptions();
    auto it = subs.find(name);
    if (it != subs.end()) {
        it->second.pollIntervalMs = intervalMs;
    }
}

size_t SubscriptionClient::activeCount() {
    return subscriptions().size();
}

void SubscriptionClient::markCompleted(int completionActionType) {
    auto& subs = subscriptions();
    for (auto& [name, sub] : subs) {
        if (sub.completionActionType == completionActionType) {
            sub.isPending = false;
            break;
        }
    }
}

std::string SubscriptionClient::currentTimestamp() {
    // Get current time
    time_t now = time(NULL);
    struct tm* utc = gmtime(&now);

    // Format as ISO8601: "2024-01-15T12:30:45Z"
    char buffer[32];
    sprintf(buffer, "%04d-%02d-%02dT%02d:%02d:%02dZ",
            utc->tm_year + 1900,
            utc->tm_mon + 1,
            utc->tm_mday,
            utc->tm_hour,
            utc->tm_min,
            utc->tm_sec);

    return std::string(buffer);
}

unsigned long SubscriptionClient::getCurrentTicks() {
    // TickCount returns ticks since system boot
    // On Classic Mac, this is approximately 60 ticks per second
    return TickCount();
}

unsigned long SubscriptionClient::ticksToMs(unsigned long ticks) {
    // Classic Mac: ~60 ticks per second
    // ticks * 1000 / 60 = milliseconds
    // Using integer math: (ticks * 50) / 3 is equivalent and avoids overflow for reasonable values
    return (ticks * 1000) / 60;
}

} // namespace GraphQL
