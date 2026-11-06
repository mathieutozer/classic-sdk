/*
 * Operations.generated.h
 * Generated query and mutation strings - DO NOT EDIT
 */

#pragma once

namespace StarWars {
namespace Queries {

const char* const allFilms = R"(
query AllFilms {
    allFilms {
        films {
            __typename
            id
            title
            episodeID
            openingCrawl
            director
            releaseDate
            characterConnection {
                characters {
                    __typename
                    id
                    name
                }
            }
            planetConnection {
                planets {
                    __typename
                    id
                    name
                }
            }
        }
    }
})";

const char* const filmDetail = R"(
query FilmDetail($id: ID!) {
    film(id: $id) {
        __typename
        id
        title
        episodeID
        openingCrawl
        director
        releaseDate
        characterConnection {
            characters {
                __typename
                id
                name
            }
        }
        planetConnection {
            planets {
                __typename
                id
                name
            }
        }
    }
})";

const char* const personDetail = R"(
query PersonDetail($id: ID!) {
    person(id: $id) {
        __typename
        id
        name
        birthYear
        eyeColor
        hairColor
        height
        mass
        gender
        homeworld {
            __typename
            id
            name
        }
        filmConnection {
            films {
                __typename
                id
                title
            }
        }
    }
})";

const char* const planetDetail = R"(
query PlanetDetail($id: ID!) {
    planet(id: $id) {
        __typename
        id
        name
        population
        climate
        terrain
        diameter
        gravity
        orbitalPeriod
        rotationPeriod
        surfaceWater
        residentConnection {
            residents {
                __typename
                id
                name
            }
        }
    }
})";

const char* const searchPeople = R"(
query SearchPeople($first: Int) {
    allPeople(first: $first) {
        people {
            __typename
            id
            name
            birthYear
            homeworld {
                __typename
                id
                name
            }
        }
    }
})";

} // namespace Queries

} // namespace StarWars
