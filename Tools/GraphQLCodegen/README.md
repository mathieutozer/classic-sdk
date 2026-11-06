# GraphQL Codegen for Classic Mac C++

A Swift-based code generator that produces 68k-compatible C++ types from GraphQL schema and operations.

## Features

- **Fragment-based model generation**: Write GraphQL fragments, get C++ structs
- **Query string generation**: Operations become `const char*` strings
- **Bidirectional**: Generated types include `fromCache()` and `toVariables()` methods
- **Watch mode**: Automatically regenerate when files change (IDE integration)
- **68k compatible**: Generates code compatible with Retro68 toolchain

## Installation

```bash
cd Tools/GraphQLCodegen
swift build -c release
cp .build/release/graphql-codegen /usr/local/bin/
```

## Usage

### Basic Usage

```bash
graphql-codegen \
  --schema path/to/schema.graphql \
  --input path/to/operations/ \
  --output path/to/Generated/ \
  --namespace StarWars
```

### Watch Mode (IDE Integration)

```bash
graphql-codegen \
  --schema schema.graphql \
  --input . \
  --output Generated/ \
  --namespace StarWars \
  --watch
```

## Writing GraphQL Operations

### Fragments Define Model Types

Each fragment becomes a C++ struct:

```graphql
# Film.graphql
fragment FilmFields on Film {
  id
  title
  episodeID
  director
  releaseDate
  characterConnection {
    characters {
      id
      name
    }
  }
}
```

Generates:

```cpp
// FilmFields.generated.h
struct FilmFields {
    static constexpr const char* __typename = "Film";

    std::string id;
    std::optional<std::string> title;
    std::optional<int> episodeID;
    std::optional<std::string> director;
    std::optional<std::string> releaseDate;
    std::vector<std::string> characterRefs;

    static std::optional<FilmFields> fromCache(const JSON::Value* json);
    JSON::Value toVariables() const;

    bool operator==(const FilmFields& other) const;
};
```

### Operations Become Query Strings

```graphql
query AllFilms {
  allFilms {
    films {
      ...FilmFields
    }
  }
}

query FilmDetail($id: ID!) {
  film(id: $id) {
    ...FilmFields
  }
}
```

Generates:

```cpp
// Operations.generated.h — fragments are inlined into each operation
namespace StarWars {
namespace Queries {
    const char* const allFilms = R"(query AllFilms { ... })";
    const char* const filmDetail = R"(query FilmDetail($id: ID!) { ... })";
}
}
```

### Each Operation Gets a Typed Wrapper

Every query and mutation also becomes a struct in `Operations`, in
`<Name>Operation.generated.h`:

```cpp
namespace StarWars::Operations {
struct FilmDetail {
    struct Variables { std::string id; std::string toJSON() const; std::string cacheKey() const; };
    struct Data {                     // the selection, with fragment types
        std::optional<FilmFields> film;
        static std::optional<Data> fromCache(const JSON::Value*, const GraphQL::GraphQLCache*);
    };
    static void send(const Variables&, int completionAction);   // queue it
    static std::optional<Data> read(const GraphQL::GraphQLCache&, const Variables&);
};
}
```

`send` encodes the variables as typed JSON (numbers and booleans stay what
they are) and has the response kept in the cache under `ROOT:<cacheKey>`,
so `read` gives back exactly what the query returned, in order, typed:
after the completion action arrives, or from a cache saved to disk.

```cpp
// Send
StarWars::Operations::FilmDetail::send({filmId}, ActionType::FilmLoaded);

// When ActionType::FilmLoaded arrives
if (auto data = StarWars::Operations::FilmDetail::read(cache, {filmId}); data && data->film) {
    std::string title = data->film->title.value_or("Unknown");
}
```

Object fields are nested structs (or the fragment's type, when the field
selects just one fragment), and lists of them are `std::vector`s. Objects
the cache normalized are read through it, so `homeworld { id name }` comes
back as a struct with its `name`, not just a cache key.

### Client Directives

`@utf8` on a string field reads it as UTF-8 instead of converting it to
Mac OS Roman, for text the app passes on rather than shows, like an emoji
for Classic Emoji. On a string variable, `$text: String! @utf8`, it sends
the string as the UTF-8 it already is, such as text read from the cache
with `getUTF8String()`, instead of converting it from Mac OS Roman. Client
directives never reach the server; others, like `@include(if: $x)`, are
sent as written.

### Using Generated Code by Hand

```cpp
#include "StarWars.generated.h"
#include "AsyncGraphQLClient.h"

// Fetch films
GraphQL::AsyncGraphQLClient::queryAsync(
    StarWars::Queries::allFilms,
    {},
    ActionType::FilmsLoaded
);

// In completion handler, parse into model
const JSON::Value* data = cache.read("Film:" + filmId);
if (auto film = FilmFields::fromCache(data)) {
    // Use typed film object
    std::string title = film->title.value_or("Unknown");
}

// For mutations, use toVariables()
FilmFields updatedFilm;
updatedFilm.id = "abc123";
updatedFilm.title = "New Title";

GraphQL::AsyncGraphQLClient::mutationAsync(
    StarWars::Queries::updateFilm,
    updatedFilm.toVariables(),
    ActionType::FilmUpdated
);
```

## CMake Integration

Add to your CMakeLists.txt:

```cmake
# Find or build the codegen tool
set(GRAPHQL_CODEGEN "${CLASSIC_SDK_ROOT}/Tools/GraphQLCodegen/.build/release/graphql-codegen")

# Define generated files
set(GRAPHQL_SCHEMA "${CMAKE_CURRENT_SOURCE_DIR}/schema.graphql")
set(GRAPHQL_OPERATIONS "${CMAKE_CURRENT_SOURCE_DIR}/operations")
set(GRAPHQL_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Generated")

# Create output directory
file(MAKE_DIRECTORY ${GRAPHQL_OUTPUT})

# Custom command to generate code
add_custom_command(
    OUTPUT
        ${GRAPHQL_OUTPUT}/StarWars.generated.h
        ${GRAPHQL_OUTPUT}/FilmFields.generated.h
        ${GRAPHQL_OUTPUT}/FilmFields.generated.cpp
        # ... other generated files
    COMMAND ${GRAPHQL_CODEGEN}
        --schema ${GRAPHQL_SCHEMA}
        --input ${GRAPHQL_OPERATIONS}
        --output ${GRAPHQL_OUTPUT}
        --namespace StarWars
    DEPENDS
        ${GRAPHQL_SCHEMA}
        ${GRAPHQL_OPERATIONS}/operations.graphql
    COMMENT "Generating GraphQL types"
)

# Add generated files to your target
add_application(StarWars
    main.cpp
    ${GRAPHQL_OUTPUT}/FilmFields.generated.cpp
    ${GRAPHQL_OUTPUT}/PersonFields.generated.cpp
    # ...
)

target_include_directories(StarWars PRIVATE ${GRAPHQL_OUTPUT})
target_link_libraries(StarWars PRIVATE ClassicSDK::GraphQL ClassicSDK::Networking)
```

## IDE Integration

### VS Code

Add to `.vscode/tasks.json`:

```json
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "GraphQL Codegen Watch",
      "type": "shell",
      "command": "graphql-codegen",
      "args": [
        "--schema", "schema.graphql",
        "--input", ".",
        "--output", "Generated",
        "--namespace", "StarWars",
        "--watch"
      ],
      "isBackground": true,
      "problemMatcher": []
    }
  ]
}
```

### Xcode (for the Swift tool development)

The tool can be developed in Xcode:

```bash
swift package generate-xcodeproj
open GraphQLCodegen.xcodeproj
```

## Architecture

```
┌─────────────────────────────────────────────────────────┐
│                  graphql-codegen                         │
├─────────────────────────────────────────────────────────┤
│  ┌─────────────┐    ┌──────────────┐    ┌───────────┐  │
│  │ SDL Parser  │    │  Operations  │    │    Cpp    │  │
│  │   (schema)  │───▶│    Parser    │───▶│ Generator │  │
│  └─────────────┘    └──────────────┘    └───────────┘  │
│         │                  │                   │        │
│         ▼                  ▼                   ▼        │
│  GraphQLSchema      GraphQLDocument      .h/.cpp files │
└─────────────────────────────────────────────────────────┘
```

## Limitations

- Subscriptions are parsed but not fully supported
- Union types generate a single struct (no polymorphism)
- Input types are not yet generated: input-object and list variables are
  `std::string`s holding JSON
- No custom scalar mapping (all become `std::string`)

## Future Improvements

- [ ] Generate input types for mutations
- [ ] Custom scalar type mapping
- [ ] Better connection/edge handling
- [ ] Generate TypeScript types (for full-stack)
- [ ] LSP integration for real-time diagnostics
