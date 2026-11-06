/*
 * PersonFields.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "PersonFields.generated.h"

namespace StarWars {

std::optional<PersonFields::Homeworld> PersonFields::Homeworld::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    PersonFields::Homeworld result;
    result.id = getString(json, "id").value_or("");
    result.name = getString(json, "name");
    return result;
}

bool PersonFields::Homeworld::operator==(const PersonFields::Homeworld& other) const {
    return id == other.id
        && name == other.name;
}

std::optional<PersonFields::FilmConnection::Films> PersonFields::FilmConnection::Films::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    PersonFields::FilmConnection::Films result;
    result.id = getString(json, "id").value_or("");
    result.title = getString(json, "title");
    return result;
}

bool PersonFields::FilmConnection::Films::operator==(const PersonFields::FilmConnection::Films& other) const {
    return id == other.id
        && title == other.title;
}

std::optional<PersonFields::FilmConnection> PersonFields::FilmConnection::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    PersonFields::FilmConnection result;
    if (const JSON::Value* list = json->get("films"); list && list->isArray()) {
        for (size_t i = 0; i < list->size(); ++i) {
            if (auto item = Films::fromCache(GraphQL::resolve(list->at(i), cache), cache)) result.films.push_back(*item);
        }
    }
    return result;
}

bool PersonFields::FilmConnection::operator==(const PersonFields::FilmConnection& other) const {
    return films == other.films;
}

std::optional<PersonFields> PersonFields::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json) return std::nullopt;

    using namespace GraphQL::JSONHelpers;
    (void)cache;

    PersonFields result;

    // Required: id
    auto idField = getString(json, "id");
    if (!idField.has_value()) return std::nullopt;
    result.id = *idField;

    result.name = getString(json, "name");
    result.birthYear = getString(json, "birthYear");
    result.eyeColor = getString(json, "eyeColor");
    result.hairColor = getString(json, "hairColor");
    result.height = getInt(json, "height");
    result.mass = getDouble(json, "mass");
    result.gender = getString(json, "gender");
    result.homeworld = Homeworld::fromCache(GraphQL::resolve(json->get("homeworld"), cache), cache);
    result.filmConnection = FilmConnection::fromCache(GraphQL::resolve(json->get("filmConnection"), cache), cache);

    // Connection references
    {
        const JSON::Value* conn = getObject(json, "filmConnection");
        if (conn) {
            result.filmsRefs = getStringArray(conn, "films");
        } else {
            result.filmsRefs = getStringArray(json, "films");
        }
    }

    // Object references
    {
        const JSON::Value* obj = json->get("homeworld");
        if (obj && obj->isString()) {
            result.homeworldRef = obj->stringValue;
        }
    }

    return result;
}

JSON::Value PersonFields::toVariables() const {
    JSON::Value vars = JSON::Value::object();
    vars.set("id", new JSON::Value(JSON::Value::string(id)));
    if (name.has_value()) {
        vars.set("name", new JSON::Value(JSON::Value::string(*name)));
    }
    if (birthYear.has_value()) {
        vars.set("birthYear", new JSON::Value(JSON::Value::string(*birthYear)));
    }
    if (eyeColor.has_value()) {
        vars.set("eyeColor", new JSON::Value(JSON::Value::string(*eyeColor)));
    }
    if (hairColor.has_value()) {
        vars.set("hairColor", new JSON::Value(JSON::Value::string(*hairColor)));
    }
    if (height.has_value()) {
        vars.set("height", new JSON::Value(JSON::Value::number(*height)));
    }
    if (mass.has_value()) {
        vars.set("mass", new JSON::Value(JSON::Value::number(*mass)));
    }
    if (gender.has_value()) {
        vars.set("gender", new JSON::Value(JSON::Value::string(*gender)));
    }
    return vars;
}

bool PersonFields::operator==(const PersonFields& other) const {
    return id == other.id &&
           name == other.name &&
           birthYear == other.birthYear &&
           eyeColor == other.eyeColor &&
           hairColor == other.hairColor &&
           height == other.height &&
           mass == other.mass &&
           gender == other.gender &&
           homeworld == other.homeworld &&
           filmConnection == other.filmConnection &&
           filmsRefs == other.filmsRefs &&
           homeworldRef == other.homeworldRef;
}

} // namespace StarWars
