/*
 * PlanetDetailOperation.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "PlanetDetailOperation.generated.h"
#include "AsyncGraphQLClient.h"

namespace StarWars {

std::string Operations::PlanetDetail::Variables::toJSON() const {
    JSON::Value vars = JSON::Value::object();
    vars.set("id", new JSON::Value(JSON::Value::string(id)));
    return JSON::serialize(vars);
}

std::optional<Operations::PlanetDetail::Data> Operations::PlanetDetail::Data::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::PlanetDetail::Data result;
    result.planet = PlanetFields::fromCache(GraphQL::resolve(json->get("planet"), cache), cache);
    return result;
}

bool Operations::PlanetDetail::Data::operator==(const Operations::PlanetDetail::Data& other) const {
    return planet == other.planet;
}

void Operations::PlanetDetail::send(const Variables& variables, int completionAction) {
    GraphQL::AsyncGraphQLClient::sendAsync(GraphQL::GraphQLCommand::Query, Queries::planetDetail,
                                           variables.toJSON(), completionAction, variables.cacheKey());
}

std::optional<Operations::PlanetDetail::Data> Operations::PlanetDetail::read(const GraphQL::GraphQLCache& cache, const Variables& variables) {
    return Data::fromCache(cache.read("ROOT", variables.cacheKey()), &cache);
}

} // namespace StarWars
