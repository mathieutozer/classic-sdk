/*
 * SearchPeopleOperation.generated.h
 * Generated from operations.graphql - DO NOT EDIT
 */

#pragma once

#include "GraphQLCache.h"
#include "GraphQLFragment.h"
#include "Operations.generated.h"
#include <optional>
#include <string>
#include <vector>

namespace StarWars {
namespace Operations {

struct SearchPeople {
    struct Variables {
        std::optional<int> first;

        std::string toJSON() const;
        // Where the response is kept in the cache: the operation and its variables.
        std::string cacheKey() const { return std::string("SearchPeople") + toJSON(); }
    };

    struct Data {
        struct AllPeople {
            struct People {
                std::string id;
                std::optional<std::string> name;
                std::optional<std::string> birthYear;
                struct Homeworld {
                    std::string id;
                    std::optional<std::string> name;

                    static std::optional<Homeworld> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
                    bool operator==(const Homeworld& other) const;
                    bool operator!=(const Homeworld& other) const { return !(*this == other); }
                };

                std::optional<Homeworld> homeworld;

                static std::optional<People> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
                bool operator==(const People& other) const;
                bool operator!=(const People& other) const { return !(*this == other); }
            };

            std::vector<People> people;

            static std::optional<AllPeople> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
            bool operator==(const AllPeople& other) const;
            bool operator!=(const AllPeople& other) const { return !(*this == other); }
        };

        std::optional<AllPeople> allPeople;

        static std::optional<Data> fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache = nullptr);
        bool operator==(const Data& other) const;
        bool operator!=(const Data& other) const { return !(*this == other); }
    };

    // Queues the query. Its response lands in the cache, under the
    // variables' cacheKey, and completionAction is sent to the store.
    static void send(const Variables& variables, int completionAction);
    // What it returned, from the cache: after send completes, or from a saved cache.
    static std::optional<Data> read(const GraphQL::GraphQLCache& cache, const Variables& variables);
};

} // namespace Operations
} // namespace StarWars
