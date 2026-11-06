/*
 * GraphQLCache - Relay-style normalized cache for GraphQL data
 *
 * This cache stores normalized GraphQL entities by "Type:id" keys,
 * similar to Apollo/Relay's cache normalization strategy.
 *
 * Features:
 *   - Store entities by type:id key
 *   - Normalize GraphQL responses (extract entities with __typename and id)
 *   - Read raw entities or typed fragments
 *   - Replace nested objects with string references for efficient updates
 *
 * Example usage:
 *
 *   GraphQLCache cache;
 *
 *   // Normalize a GraphQL response
 *   auto result = JSON::parse(jsonString);
 *   if (!result.hasError()) {
 *       auto* data = result.value.get("data");
 *       if (data) cache.normalize(*data);
 *   }
 *
 *   // Read a specific entity
 *   const JSON::Value* film = cache.read("Film:ZmlsbXM6MQ==");
 *
 *   // Get all films
 *   auto filmKeys = cache.keysForType("Film");
 */

#pragma once

#include "JSONCodable.h"
#include <string>
#include <map>
#include <vector>
#include <optional>

namespace GraphQL {

class GraphQLCache {
public:
    GraphQLCache() = default;
    ~GraphQLCache() = default;

    // Store entity by type:id key (makes a copy), merging its fields into any
    // cached copy so different selections of one object add up
    void write(const std::string& typename_, const std::string& id, const JSON::Value& data);

    // Read raw entity by cache key (typename:id)
    // Returns nullptr if not found. Caller does NOT own the returned pointer.
    const JSON::Value* read(const std::string& cacheKey) const;

    // Read raw entity by typename and id separately
    const JSON::Value* read(const std::string& typename_, const std::string& id) const;

    // Get all cache keys for a given typename
    std::vector<std::string> keysForType(const std::string& typename_) const;

    // Normalize a GraphQL response (recursive entity extraction)
    void normalize(JSON::Value& response);

    // Normalize, then keep the response itself (its entities now cache keys)
    // under ROOT:<rootKey>, so what a query returned, in order, can be read
    // back: the generated Operations::<Name>::read does. The key is the
    // operation's name and variables.
    void normalize(JSON::Value& response, const std::string& rootKey);

    // Clear all cached entities
    void clear();

    // Remove one entry by cache key, e.g. "ROOT:<operation and variables>"
    // once the app has read what a mutation returned.
    void remove(const std::string& cacheKey);

    // The whole cache as one JSON object, cache key to entity, for saving
    // it to disk; strings keep their UTF-8, emoji included.
    std::string toJSON() const;

    // Adds what toJSON wrote, replacing entities with the same keys, e.g. to
    // show the last session's data at launch. False if the text isn't a
    // JSON object, leaving the cache as it was.
    bool loadJSON(const std::string& json);

    // Clear all cached entities of a specific type
    void clearType(const std::string& typename_);

    // Check if cache contains a key
    bool contains(const std::string& cacheKey) const;

    // Get total number of cached entities
    size_t size() const;

    // Get cache version (increments on any write/normalize/touch)
    size_t version() const { return version_; }

    // Bump version without changing data (triggers UI rebuild)
    void touch() { ++version_; }

    // Equality comparison (for TCA state diffing)
    bool operator==(const GraphQLCache& other) const;
    bool operator!=(const GraphQLCache& other) const { return !(*this == other); }

    // Move constructors (copy deleted since JSON::Value has no copy)
    GraphQLCache(const GraphQLCache& other) = delete;
    GraphQLCache& operator=(const GraphQLCache& other) = delete;
    GraphQLCache(GraphQLCache&& other) = default;
    GraphQLCache& operator=(GraphQLCache&& other) = default;

private:
    std::map<std::string, JSON::Value> entities_;
    size_t version_ = 0;

    // Recursive normalization helper
    // Returns the cache key if this value was an entity, empty string otherwise
    std::string normalizeValue(JSON::Value& value, JSON::Value* parent, const std::string& key);

    // Helper to build cache key
    static std::string buildKey(const std::string& typename_, const std::string& id);
};

// Helper function to extract id from a cache key
inline std::string extractIdFromKey(const std::string& cacheKey) {
    auto colonPos = cacheKey.find(':');
    if (colonPos == std::string::npos) return cacheKey;
    return cacheKey.substr(colonPos + 1);
}

// Helper function to extract typename from a cache key
inline std::string extractTypenameFromKey(const std::string& cacheKey) {
    auto colonPos = cacheKey.find(':');
    if (colonPos == std::string::npos) return "";
    return cacheKey.substr(0, colonPos);
}

// A cache key stands in for an entity in normalized data: the entity it names
// when a cache is given, otherwise nothing. Anything else is returned as is.
inline const JSON::Value* resolve(const JSON::Value* value, const GraphQLCache* cache) {
    if (!value || !value->isString()) return value;
    return cache ? cache->read(value->stringValue) : nullptr;
}

} // namespace GraphQL
