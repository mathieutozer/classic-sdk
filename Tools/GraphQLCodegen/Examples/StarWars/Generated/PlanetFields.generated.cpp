/*
 * PlanetFields.generated.cpp
 * Generated from operations.graphql - DO NOT EDIT
 */

#include "PlanetFields.generated.h"

namespace StarWars {

std::optional<PlanetFields::ResidentConnection::Residents> PlanetFields::ResidentConnection::Residents::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    PlanetFields::ResidentConnection::Residents result;
    result.id = getString(json, "id").value_or("");
    result.name = getString(json, "name");
    return result;
}

bool PlanetFields::ResidentConnection::Residents::operator==(const PlanetFields::ResidentConnection::Residents& other) const {
    return id == other.id
        && name == other.name;
}

std::optional<PlanetFields::ResidentConnection> PlanetFields::ResidentConnection::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json || !json->isObject()) return std::nullopt;
    using namespace GraphQL::JSONHelpers;
    (void)cache;
    PlanetFields::ResidentConnection result;
    if (const JSON::Value* list = json->get("residents"); list && list->isArray()) {
        for (size_t i = 0; i < list->size(); ++i) {
            if (auto item = Residents::fromCache(GraphQL::resolve(list->at(i), cache), cache)) result.residents.push_back(*item);
        }
    }
    return result;
}

bool PlanetFields::ResidentConnection::operator==(const PlanetFields::ResidentConnection& other) const {
    return residents == other.residents;
}

std::optional<PlanetFields> PlanetFields::fromCache(const JSON::Value* json, const GraphQL::GraphQLCache* cache) {
    if (!json) return std::nullopt;

    using namespace GraphQL::JSONHelpers;
    (void)cache;

    PlanetFields result;

    // Required: id
    auto idField = getString(json, "id");
    if (!idField.has_value()) return std::nullopt;
    result.id = *idField;

    result.name = getString(json, "name");
    result.population = getDouble(json, "population");
    result.climate = getString(json, "climate");
    result.terrain = getString(json, "terrain");
    result.diameter = getInt(json, "diameter");
    result.gravity = getString(json, "gravity");
    result.orbitalPeriod = getInt(json, "orbitalPeriod");
    result.rotationPeriod = getInt(json, "rotationPeriod");
    result.surfaceWater = getDouble(json, "surfaceWater");
    result.residentConnection = ResidentConnection::fromCache(GraphQL::resolve(json->get("residentConnection"), cache), cache);

    // Connection references
    {
        const JSON::Value* conn = getObject(json, "residentConnection");
        if (conn) {
            result.residentsRefs = getStringArray(conn, "residents");
        } else {
            result.residentsRefs = getStringArray(json, "residents");
        }
    }

    return result;
}

JSON::Value PlanetFields::toVariables() const {
    JSON::Value vars = JSON::Value::object();
    vars.set("id", new JSON::Value(JSON::Value::string(id)));
    if (name.has_value()) {
        vars.set("name", new JSON::Value(JSON::Value::string(*name)));
    }
    if (population.has_value()) {
        vars.set("population", new JSON::Value(JSON::Value::number(*population)));
    }
    if (climate.has_value()) {
        vars.set("climate", new JSON::Value(JSON::Value::string(*climate)));
    }
    if (terrain.has_value()) {
        vars.set("terrain", new JSON::Value(JSON::Value::string(*terrain)));
    }
    if (diameter.has_value()) {
        vars.set("diameter", new JSON::Value(JSON::Value::number(*diameter)));
    }
    if (gravity.has_value()) {
        vars.set("gravity", new JSON::Value(JSON::Value::string(*gravity)));
    }
    if (orbitalPeriod.has_value()) {
        vars.set("orbitalPeriod", new JSON::Value(JSON::Value::number(*orbitalPeriod)));
    }
    if (rotationPeriod.has_value()) {
        vars.set("rotationPeriod", new JSON::Value(JSON::Value::number(*rotationPeriod)));
    }
    if (surfaceWater.has_value()) {
        vars.set("surfaceWater", new JSON::Value(JSON::Value::number(*surfaceWater)));
    }
    return vars;
}

bool PlanetFields::operator==(const PlanetFields& other) const {
    return id == other.id &&
           name == other.name &&
           population == other.population &&
           climate == other.climate &&
           terrain == other.terrain &&
           diameter == other.diameter &&
           gravity == other.gravity &&
           orbitalPeriod == other.orbitalPeriod &&
           rotationPeriod == other.rotationPeriod &&
           surfaceWater == other.surfaceWater &&
           residentConnection == other.residentConnection &&
           residentsRefs == other.residentsRefs;
}

} // namespace StarWars
