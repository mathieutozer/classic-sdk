/*
 * FilmFields.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "FilmFields.generated.h"

namespace StarWars {

std::optional<FilmFields::CharacterConnection::Characters> FilmFields::CharacterConnection::Characters::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    FilmFields::CharacterConnection::Characters result;
    result.id = getString(json, "id").value_or("");
    result.name = getString(json, "name");
    return result;
}

bool FilmFields::CharacterConnection::Characters::operator==(const FilmFields::CharacterConnection::Characters& other) const {
    return id == other.id
        && name == other.name;
}

std::optional<FilmFields::CharacterConnection> FilmFields::CharacterConnection::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    FilmFields::CharacterConnection result;
    if (const JSON::Value* list = json->get("characters"); list && list->isArray()) {
        for (size_t i = 0; i < list->size(); ++i) {
            if (auto item = Characters::fromCache(GraphQL::resolve(list->at(i), cache), cache)) result.characters.push_back(*item);
        }
    }
    return result;
}

bool FilmFields::CharacterConnection::operator==(const FilmFields::CharacterConnection& other) const {
    return characters == other.characters;
}

std::optional<FilmFields::PlanetConnection::Planets> FilmFields::PlanetConnection::Planets::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    FilmFields::PlanetConnection::Planets result;
    result.id = getString(json, "id").value_or("");
    result.name = getString(json, "name");
    return result;
}

bool FilmFields::PlanetConnection::Planets::operator==(const FilmFields::PlanetConnection::Planets& other) const {
    return id == other.id
        && name == other.name;
}

std::optional<FilmFields::PlanetConnection> FilmFields::PlanetConnection::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    FilmFields::PlanetConnection result;
    if (const JSON::Value* list = json->get("planets"); list && list->isArray()) {
        for (size_t i = 0; i < list->size(); ++i) {
            if (auto item = Planets::fromCache(GraphQL::resolve(list->at(i), cache), cache)) result.planets.push_back(*item);
        }
    }
    return result;
}

bool FilmFields::PlanetConnection::operator==(const FilmFields::PlanetConnection& other) const {
    return planets == other.planets;
}

std::optional<FilmFields> FilmFields::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json) return std::nullopt;

    using namespace GraphQL::JSONHelpers;
    (void)cache;

    FilmFields result;

    // Required: id
    auto idField = getString(json, "id");
    if (!idField.has_value()) return std::nullopt;
    result.id = *idField;

    result.title = getString(json, "title");
    result.episodeID = getInt(json, "episodeID");
    result.openingCrawl = getString(json, "openingCrawl");
    result.director = getString(json, "director");
    result.releaseDate = getString(json, "releaseDate");
    result.characterConnection = CharacterConnection::fromCache(GraphQL::resolve(json->get("characterConnection"), cache), cache);
    result.planetConnection = PlanetConnection::fromCache(GraphQL::resolve(json->get("planetConnection"), cache), cache);

    // Connection references
    {
        const JSON::Value* conn = getObject(json, "characterConnection");
        if (conn) {
            result.charactersRefs = getStringArray(conn, "characters");
        } else {
            result.charactersRefs = getStringArray(json, "characters");
        }
    }
    {
        const JSON::Value* conn = getObject(json, "planetConnection");
        if (conn) {
            result.planetsRefs = getStringArray(conn, "planets");
        } else {
            result.planetsRefs = getStringArray(json, "planets");
        }
    }

    return result;
}

JSON::Value FilmFields::toVariables() const {
    JSON::Value vars = JSON::Value::object();
    vars.set("id", new JSON::Value(JSON::Value::string(id)));
    if (title.has_value()) {
        vars.set("title", new JSON::Value(JSON::Value::string(*title)));
    }
    if (episodeID.has_value()) {
        vars.set("episodeID", new JSON::Value(JSON::Value::number(*episodeID)));
    }
    if (openingCrawl.has_value()) {
        vars.set("openingCrawl", new JSON::Value(JSON::Value::string(*openingCrawl)));
    }
    if (director.has_value()) {
        vars.set("director", new JSON::Value(JSON::Value::string(*director)));
    }
    if (releaseDate.has_value()) {
        vars.set("releaseDate", new JSON::Value(JSON::Value::string(*releaseDate)));
    }
    return vars;
}

bool FilmFields::operator==(const FilmFields& other) const {
    return id == other.id &&
           title == other.title &&
           episodeID == other.episodeID &&
           openingCrawl == other.openingCrawl &&
           director == other.director &&
           releaseDate == other.releaseDate &&
           characterConnection == other.characterConnection &&
           planetConnection == other.planetConnection &&
           charactersRefs == other.charactersRefs &&
           planetsRefs == other.planetsRefs;
}

} // namespace StarWars
