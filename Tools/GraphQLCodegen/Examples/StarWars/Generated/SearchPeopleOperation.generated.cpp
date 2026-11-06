/*
 * SearchPeopleOperation.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "SearchPeopleOperation.generated.h"
#include "AsyncGraphQLClient.h"

namespace StarWars {

std::string Operations::SearchPeople::Variables::toJSON() const {
    JSON::Value vars = JSON::Value::object();
    if (first) vars.set("first", new JSON::Value(JSON::Value::number(*first)));
    return JSON::serialize(vars);
}

std::optional<Operations::SearchPeople::Data::AllPeople::People::Homeworld> Operations::SearchPeople::Data::AllPeople::People::Homeworld::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::SearchPeople::Data::AllPeople::People::Homeworld result;
    result.id = getString(json, "id").value_or("");
    result.name = getString(json, "name");
    return result;
}

bool Operations::SearchPeople::Data::AllPeople::People::Homeworld::operator==(const Operations::SearchPeople::Data::AllPeople::People::Homeworld& other) const {
    return id == other.id
        && name == other.name;
}

std::optional<Operations::SearchPeople::Data::AllPeople::People> Operations::SearchPeople::Data::AllPeople::People::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::SearchPeople::Data::AllPeople::People result;
    result.id = getString(json, "id").value_or("");
    result.name = getString(json, "name");
    result.birthYear = getString(json, "birthYear");
    result.homeworld = Homeworld::fromCache(GraphQL::resolve(json->get("homeworld"), cache), cache);
    return result;
}

bool Operations::SearchPeople::Data::AllPeople::People::operator==(const Operations::SearchPeople::Data::AllPeople::People& other) const {
    return id == other.id
        && name == other.name
        && birthYear == other.birthYear
        && homeworld == other.homeworld;
}

std::optional<Operations::SearchPeople::Data::AllPeople> Operations::SearchPeople::Data::AllPeople::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::SearchPeople::Data::AllPeople result;
    if (const JSON::Value* list = json->get("people"); list && list->isArray()) {
        for (size_t i = 0; i < list->size(); ++i) {
            if (auto item = People::fromCache(GraphQL::resolve(list->at(i), cache), cache)) result.people.push_back(*item);
        }
    }
    return result;
}

bool Operations::SearchPeople::Data::AllPeople::operator==(const Operations::SearchPeople::Data::AllPeople& other) const {
    return people == other.people;
}

std::optional<Operations::SearchPeople::Data> Operations::SearchPeople::Data::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    Operations::SearchPeople::Data result;
    result.allPeople = AllPeople::fromCache(GraphQL::resolve(json->get("allPeople"), cache), cache);
    return result;
}

bool Operations::SearchPeople::Data::operator==(const Operations::SearchPeople::Data& other) const {
    return allPeople == other.allPeople;
}

void Operations::SearchPeople::send(const Variables& variables, int completionAction) {
    GraphQL::AsyncGraphQLClient::sendAsync(GraphQL::GraphQLCommand::Query, Queries::searchPeople,
                                           variables.toJSON(), completionAction, variables.cacheKey());
}

std::optional<Operations::SearchPeople::Data> Operations::SearchPeople::read(const GraphQL::GraphQLCache& cache, const Variables& variables) {
    return Data::fromCache(cache.read("ROOT", variables.cacheKey()), &cache);
}

} // namespace StarWars
