/*
 * PersonDetailOperation.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "PersonDetailOperation.generated.h"
#include "AsyncGraphQLClient.h"

namespace StarWars {

std::string Operations::PersonDetail::Variables::toJSON() const {
    JSON::Value vars = JSON::Value::object();
    vars.set("id", new JSON::Value(JSON::Value::string(id)));
    return JSON::serialize(vars);
}

std::optional<Operations::PersonDetail::Data> Operations::PersonDetail::Data::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::PersonDetail::Data result;
    result.person = PersonFields::fromCache(GraphQL::resolve(json->get("person"), cache), cache);
    return result;
}

bool Operations::PersonDetail::Data::operator==(const Operations::PersonDetail::Data& other) const {
    return person == other.person;
}

void Operations::PersonDetail::send(const Variables& variables, int completionAction) {
    GraphQL::AsyncGraphQLClient::sendAsync(GraphQL::GraphQLCommand::Query, Queries::personDetail,
                                           variables.toJSON(), completionAction, variables.cacheKey());
}

std::optional<Operations::PersonDetail::Data> Operations::PersonDetail::read(const GraphQL::GraphQLCache& cache, const Variables& variables) {
    return Data::fromCache(cache.read("ROOT", variables.cacheKey()), &cache);
}

} // namespace StarWars
