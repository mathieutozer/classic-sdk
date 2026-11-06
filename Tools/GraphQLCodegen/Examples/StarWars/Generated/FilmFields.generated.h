/*
 * FilmFields.generated.h
 * Generated from operations.graphql - DO NOT EDIT
 */

#pragma once

#include "GraphQLCache.h"
#include "GraphQLFragment.h"
#include <string>
#include <vector>
#include <optional>

namespace StarWars {

struct FilmFields {
    // GraphQL typename for cache keys
    static constexpr const char* __typename = "Film";

    std::string id;
    std::optional<std::string> title;
    std::optional<int> episodeID;
    std::optional<std::string> openingCrawl;
    std::optional<std::string> director;
    std::optional<std::string> releaseDate;
    struct CharacterConnection {
        struct Characters {
            std::string id;
            std::optional<std::string> name;

            static std::optional<Characters> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
            bool operator==(const Characters& other) const;
            bool operator!=(const Characters& other) const { return !(*this == other); }
        };

        std::vector<Characters> characters;

        static std::optional<CharacterConnection> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
        bool operator==(const CharacterConnection& other) const;
        bool operator!=(const CharacterConnection& other) const { return !(*this == other); }
    };

    std::optional<CharacterConnection> characterConnection;
    struct PlanetConnection {
        struct Planets {
            std::string id;
            std::optional<std::string> name;

            static std::optional<Planets> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
            bool operator==(const Planets& other) const;
            bool operator!=(const Planets& other) const { return !(*this == other); }
        };

        std::vector<Planets> planets;

        static std::optional<PlanetConnection> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
        bool operator==(const PlanetConnection& other) const;
        bool operator!=(const PlanetConnection& other) const { return !(*this == other); }
    };

    std::optional<PlanetConnection> planetConnection;

    // Connection references (cache keys)
    std::vector<std::string> charactersRefs;
    std::vector<std::string> planetsRefs;

    // Parse from cache
    // With a cache, nested objects stored as cache keys are read too.
    static std::optional<FilmFields> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);

    // Convert to mutation variables
    JSON::Value toVariables() const;

    // Equality
    bool operator==(const FilmFields& other) const;
    bool operator!=(const FilmFields& other) const { return !(*this == other); }
};

} // namespace StarWars
