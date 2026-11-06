/*
 * PlanetFields.generated.h
 * Generated from operations.graphql - DO NOT EDIT
 */

#pragma once

#include "GraphQLCache.h"
#include "GraphQLFragment.h"
#include <string>
#include <vector>
#include <optional>

namespace StarWars {

struct PlanetFields {
    // GraphQL typename for cache keys
    static constexpr const char* __typename = "Planet";

    std::string id;
    std::optional<std::string> name;
    std::optional<double> population;
    std::optional<std::string> climate;
    std::optional<std::string> terrain;
    std::optional<int> diameter;
    std::optional<std::string> gravity;
    std::optional<int> orbitalPeriod;
    std::optional<int> rotationPeriod;
    std::optional<double> surfaceWater;
    struct ResidentConnection {
        struct Residents {
            std::string id;
            std::optional<std::string> name;

            static std::optional<Residents> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
            bool operator==(const Residents& other) const;
            bool operator!=(const Residents& other) const { return !(*this == other); }
        };

        std::vector<Residents> residents;

        static std::optional<ResidentConnection> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
        bool operator==(const ResidentConnection& other) const;
        bool operator!=(const ResidentConnection& other) const { return !(*this == other); }
    };

    std::optional<ResidentConnection> residentConnection;

    // Connection references (cache keys)
    std::vector<std::string> residentsRefs;

    // Parse from cache
    // With a cache, nested objects stored as cache keys are read too.
    static std::optional<PlanetFields> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);

    // Convert to mutation variables
    JSON::Value toVariables() const;

    // Equality
    bool operator==(const PlanetFields& other) const;
    bool operator!=(const PlanetFields& other) const { return !(*this == other); }
};

} // namespace StarWars
