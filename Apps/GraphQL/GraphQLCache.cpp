/*
 * GraphQLCache.cpp - Implementation of Relay-style normalized cache
 */

#include "GraphQLCache.h"

namespace GraphQL {

std::string GraphQLCache::buildKey(const std::string& typename_, const std::string& id) {
    return typename_ + ":" + id;
}

void GraphQLCache::write(const std::string& typename_, const std::string& id, const JSON::Value& data) {
    std::string key = buildKey(typename_, id);

    // Merge into what's cached, as Apollo and Relay do: queries select
    // different fields of the same object (a list's summary, a detail view),
    // and whichever arrives last mustn't drop the fields the others brought.
    auto existing = entities_.find(key);
    if (existing != entities_.end() && existing->second.isObject() && data.isObject()) {
        for (JSON::ObjectNode* node = data.objectBegin(); node; node = node->next) {
            if (!node->key || !node->value) continue;
            JSON::Value* copy = new JSON::Value();
            node->value->deepCopyInto(*copy);
            existing->second.set(node->key, copy);
        }
        ++version_;
        return;
    }

    entities_.erase(key);
    auto result = entities_.emplace(std::piecewise_construct,
                                     std::forward_as_tuple(key),
                                     std::forward_as_tuple());
    data.deepCopyInto(result.first->second);
    ++version_;
}

const JSON::Value* GraphQLCache::read(const std::string& cacheKey) const {
    auto it = entities_.find(cacheKey);
    if (it != entities_.end()) {
        return &it->second;
    }
    return nullptr;
}

const JSON::Value* GraphQLCache::read(const std::string& typename_, const std::string& id) const {
    return read(buildKey(typename_, id));
}

std::vector<std::string> GraphQLCache::keysForType(const std::string& typename_) const {
    std::vector<std::string> keys;
    std::string prefix = typename_ + ":";

    for (const auto& pair : entities_) {
        if (pair.first.compare(0, prefix.length(), prefix) == 0) {
            keys.push_back(pair.first);
        }
    }
    return keys;
}

void GraphQLCache::normalize(JSON::Value& response, const std::string& rootKey) {
    normalize(response);
    if (!rootKey.empty()) write("ROOT", rootKey, response);
}

void GraphQLCache::normalize(JSON::Value& response) {
    if (response.isObject()) {
        JSON::ObjectNode* node = response.objectBegin();
        while (node) {
            if (node->value) {
                normalizeValue(*node->value, &response, node->key);
            }
            node = node->next;
        }
    } else if (response.isArray()) {
        JSON::ArrayNode* node = response.arrayBegin();
        while (node) {
            if (node->value) {
                normalizeValue(*node->value, &response, "");
            }
            node = node->next;
        }
    }
}

std::string GraphQLCache::normalizeValue(JSON::Value& value, JSON::Value* parent, const std::string& key) {
    if (value.isObject()) {
        // Check if this is an entity (has __typename and id)
        const JSON::Value* typenameField = value.get("__typename");
        const JSON::Value* idField = value.get("id");

        if (typenameField && typenameField->isString() &&
            idField && idField->isString()) {

            std::string typename_ = typenameField->stringValue;
            std::string id = idField->stringValue;
            std::string cacheKey = buildKey(typename_, id);

            // First, recursively normalize nested objects within this entity
            JSON::ObjectNode* node = value.objectBegin();
            while (node) {
                if (node->value) {
                    normalizeValue(*node->value, &value, node->key);
                }
                node = node->next;
            }

            // Store the normalized entity (with nested objects now replaced by refs)
            write(typename_, id, value);

            // Replace this object in parent with a string reference
            if (parent && !key.empty() && parent->isObject()) {
                parent->set(key.c_str(), new JSON::Value(JSON::Value::string(cacheKey)));
            }

            return cacheKey;
        }

        // Not an entity, but still process children
        JSON::ObjectNode* node = value.objectBegin();
        while (node) {
            if (node->value) {
                normalizeValue(*node->value, &value, node->key);
            }
            node = node->next;
        }
    } else if (value.isArray()) {
        // Handle arrays - normalize each item
        std::vector<std::string> refs;
        bool allEntities = true;

        JSON::ArrayNode* arrNode = value.arrayBegin();
        while (arrNode) {
            JSON::Value* item = arrNode->value;
            if (item && item->isObject()) {
                const JSON::Value* typenameField = item->get("__typename");
                const JSON::Value* idField = item->get("id");

                if (typenameField && typenameField->isString() &&
                    idField && idField->isString()) {
                    std::string ref = normalizeValue(*item, nullptr, "");
                    if (!ref.empty()) {
                        refs.push_back(ref);
                    } else {
                        allEntities = false;
                    }
                } else {
                    // Not an entity object, still normalize nested values
                    normalizeValue(*item, &value, "");
                    allEntities = false;
                }
            } else {
                allEntities = false;
            }
            arrNode = arrNode->next;
        }

        // If all items were entities, replace array with array of refs
        if (allEntities && !refs.empty() && parent && !key.empty() && parent->isObject()) {
            JSON::Value* refArray = new JSON::Value(JSON::Value::array());
            for (const auto& ref : refs) {
                refArray->push(new JSON::Value(JSON::Value::string(ref)));
            }
            parent->set(key.c_str(), refArray);
        }
    }

    return "";
}

void GraphQLCache::clear() {
    entities_.clear();
}

void GraphQLCache::clearType(const std::string& typename_) {
    std::string prefix = typename_ + ":";
    bool erased = false;
    auto it = entities_.begin();
    while (it != entities_.end()) {
        if (it->first.compare(0, prefix.length(), prefix) == 0) {
            it = entities_.erase(it);
            erased = true;
        } else {
            ++it;
        }
    }
    if (erased) {
        ++version_;
    }
}

bool GraphQLCache::contains(const std::string& cacheKey) const {
    return entities_.find(cacheKey) != entities_.end();
}

size_t GraphQLCache::size() const {
    return entities_.size();
}

bool GraphQLCache::operator==(const GraphQLCache& other) const {
    if (entities_.size() != other.entities_.size()) {
        return false;
    }

    for (const auto& pair : entities_) {
        auto it = other.entities_.find(pair.first);
        if (it == other.entities_.end()) {
            return false;
        }
        // Compare JSON content by serializing
        std::string this_str = JSON::serialize(pair.second);
        std::string other_str = JSON::serialize(it->second);
        if (this_str != other_str) {
            return false;
        }
    }
    return true;
}

std::string GraphQLCache::toJSON() const {
    std::string out = "{";
    bool first = true;
    for (const auto& entry : entities_) {
        if (!first) out += ',';
        first = false;
        out += JSON::serialize(JSON::Value::string(entry.first));
        out += ':';
        out += JSON::serialize(entry.second);
    }
    out += '}';
    return out;
}

bool GraphQLCache::loadJSON(const std::string& json) {
    auto result = JSON::parse(json);
    if (result.hasError() || !result.value.isObject()) return false;
    for (JSON::ObjectNode* node = result.value.objectHead; node; node = node->next) {
        if (!node->key || !node->value) continue;
        entities_[node->key] = std::move(*node->value);
    }
    ++version_;
    return true;
}

void GraphQLCache::remove(const std::string& cacheKey) {
    if (entities_.erase(cacheKey)) ++version_;
}

} // namespace GraphQL
