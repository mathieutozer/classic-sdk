/*
 * PersonFields.generated.h
 * Generated from operations.graphql - DO NOT EDIT
 */

#pragma once

#include "GraphQLCache.h"
#include "GraphQLFragment.h"
#include <string>
#include <vector>
#include <optional>

namespace StarWars {

struct PersonFields {
    // GraphQL typename for cache keys
    static constexpr const char* __typename = "Person";

    std::string id;
    std::optional<std::string> name;
    std::optional<std::string> birthYear;
    std::optional<std::string> eyeColor;
    std::optional<std::string> hairColor;
    std::optional<int> height;
    std::optional<double> mass;
    std::optional<std::string> gender;
    struct Homeworld {
        std::string id;
        std::optional<std::string> name;

        static std::optional<Homeworld> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
        bool operator==(const Homeworld& other) const;
        bool operator!=(const Homeworld& other) const { return !(*this == other); }
    };

    std::optional<Homeworld> homeworld;
    struct FilmConnection {
        struct Films {
            std::string id;
            std::optional<std::string> title;

            static std::optional<Films> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
            bool operator==(const Films& other) const;
            bool operator!=(const Films& other) const { return !(*this == other); }
        };

        std::vector<Films> films;

        static std::optional<FilmConnection> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
        bool operator==(const FilmConnection& other) const;
        bool operator!=(const FilmConnection& other) const { return !(*this == other); }
    };

    std::optional<FilmConnection> filmConnection;

    // Connection references (cache keys)
    std::vector<std::string> filmsRefs;

    // Object references (cache keys)
    std::optional<std::string> homeworldRef;

    // Parse from cache
    // With a cache, nested objects stored as cache keys are read too.
    static std::optional<PersonFields> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);

    // Convert to mutation variables
    JSON::Value toVariables() const;

    // Equality
    bool operator==(const PersonFields& other) const;
    bool operator!=(const PersonFields& other) const { return !(*this == other); }
};

} // namespace StarWars
