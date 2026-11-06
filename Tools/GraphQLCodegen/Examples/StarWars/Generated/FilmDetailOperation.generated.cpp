/*
 * FilmDetailOperation.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "FilmDetailOperation.generated.h"
#include "AsyncGraphQLClient.h"

namespace StarWars {

std::string Operations::FilmDetail::Variables::toJSON() const {
    JSON::Value vars = JSON::Value::object();
    vars.set("id", new JSON::Value(JSON::Value::string(id)));
    return JSON::serialize(vars);
}

std::optional<Operations::FilmDetail::Data> Operations::FilmDetail::Data::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::FilmDetail::Data result;
    result.film = FilmFields::fromCache(GraphQL::resolve(json->get("film"), cache), cache);
    return result;
}

bool Operations::FilmDetail::Data::operator==(const Operations::FilmDetail::Data& other) const {
    return film == other.film;
}

void Operations::FilmDetail::send(const Variables& variables, int completionAction) {
    GraphQL::AsyncGraphQLClient::sendAsync(GraphQL::GraphQLCommand::Query, Queries::filmDetail,
                                           variables.toJSON(), completionAction, variables.cacheKey());
}

std::optional<Operations::FilmDetail::Data> Operations::FilmDetail::read(const GraphQL::GraphQLCache& cache, const Variables& variables) {
    return Data::fromCache(cache.read("ROOT", variables.cacheKey()), &cache);
}

} // namespace StarWars
