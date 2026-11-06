/*
 * GraphQLFragment - Helper types and functions for typed GraphQL fragments
 *
 * A fragment represents a typed view of a cached GraphQL entity.
 * Each fragment type must provide:
 *   - static constexpr const char* __typename;  // e.g., "Film", "Person"
 *   - static std::optional<T> fromCache(const JSON::Value* json);  // Parser
 *
 * Example:
 *
 *   struct Film {
 *       static constexpr const char* __typename = "Film";
 *       std::string id;
 *       std::optional<std::string> title;
 *       std::optional<int> episodeID;
 *
 *       static std::optional<Film> fromCache(const JSON::Value* json);
 *   };
 *
 *   // Read a single film
 *   auto film = readFragment<Film>(cache, "ZmlsbXM6MQ==");
 *
 *   // Read all films
 *   auto allFilms = readAllFragments<Film>(cache);
 */

#pragma once

#include "GraphQLCache.h"
#include <string>
#include <vector>
#include <optional>

namespace GraphQL {

// Helper to read a typed fragment from the cache by id
template<typename T>
std::optional<T> readFragment(const GraphQLCache& cache, const std::string& id) {
    std::string key = std::string(T::__typename) + ":" + id;
    const JSON::Value* data = cache.read(key);
    if (!data) return std::nullopt;
    return T::fromCache(data);
}

// Helper to read all fragments of a type from the cache
template<typename T>
std::vector<T> readAllFragments(const GraphQLCache& cache) {
    std::vector<T> results;
    auto keys = cache.keysForType(T::__typename);
    for (const auto& key : keys) {
        const JSON::Value* data = cache.read(key);
        if (data) {
            auto entity = T::fromCache(data);
            if (entity.has_value()) {
                results.push_back(*entity);
            }
        }
    }
    return results;
}

// Helper to resolve a cache reference to a fragment
// Used when a field contains a cache key string (e.g., "Person:abc123")
template<typename T>
std::optional<T> resolveRef(const GraphQLCache& cache, const std::string& ref) {
    const JSON::Value* data = cache.read(ref);
    if (!data) return std::nullopt;
    return T::fromCache(data);
}

// Helper to resolve an array of cache references
template<typename T>
std::vector<T> resolveRefs(const GraphQLCache& cache, const std::vector<std::string>& refs) {
    std::vector<T> results;
    for (const auto& ref : refs) {
        auto entity = resolveRef<T>(cache, ref);
        if (entity.has_value()) {
            results.push_back(*entity);
        }
    }
    return results;
}

// Helpers for parsing JSON::Value objects
namespace JSONHelpers {

inline std::optional<std::string> getString(const JSON::Value* json, const char* key) {
    if (!json || !json->isObject()) return std::nullopt;
    const JSON::Value* field = json->get(key);
    if (field && field->isString()) {
        return field->stringValue;
    }
    return std::nullopt;
}

// The field as UTF-8, for text Mac OS Roman can't hold, such as emoji.
inline std::optional<std::string> getUTF8String(const JSON::Value* json, const char* key) {
    if (!json || !json->isObject()) return std::nullopt;
    const JSON::Value* field = json->get(key);
    if (field && field->isString()) {
        return field->getUTF8String();
    }
    return std::nullopt;
}

inline std::optional<int> getInt(const JSON::Value* json, const char* key) {
    if (!json || !json->isObject()) return std::nullopt;
    const JSON::Value* field = json->get(key);
    if (field && field->isNumber()) {
        return static_cast<int>(field->numberValue);
    }
    return std::nullopt;
}

inline std::optional<double> getDouble(const JSON::Value* json, const char* key) {
    if (!json || !json->isObject()) return std::nullopt;
    const JSON::Value* field = json->get(key);
    if (field && field->isNumber()) {
        return field->numberValue;
    }
    return std::nullopt;
}

inline std::optional<bool> getBool(const JSON::Value* json, const char* key) {
    if (!json || !json->isObject()) return std::nullopt;
    const JSON::Value* field = json->get(key);
    if (field && field->isBool()) {
        return field->boolValue;
    }
    return std::nullopt;
}

// Get array of strings (e.g., cache references)
inline std::vector<std::string> getStringArray(const JSON::Value* json, const char* key) {
    std::vector<std::string> result;
    if (!json || !json->isObject()) return result;
    const JSON::Value* arr = json->get(key);
    if (arr && arr->isArray()) {
        JSON::ArrayNode* node = arr->arrayBegin();
        while (node) {
            const JSON::Value* item = node->value;
            if (item && item->isString()) {
                result.push_back(item->stringValue);
            }
            node = node->next;
        }
    }
    return result;
}

// Get required string (returns empty string if missing)
inline std::string requireString(const JSON::Value* json, const char* key) {
    auto val = getString(json, key);
    return val.value_or("");
}

// Get a nested object
inline const JSON::Value* getObject(const JSON::Value* json, const char* key) {
    if (!json || !json->isObject()) return nullptr;
    const JSON::Value* field = json->get(key);
    if (field && field->isObject()) {
        return field;
    }
    return nullptr;
}

} // namespace JSONHelpers

} // namespace GraphQL
