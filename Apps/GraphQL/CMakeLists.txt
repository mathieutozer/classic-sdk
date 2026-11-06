# GraphQL - Relay-style GraphQL client library for Classic Mac OS
#
# This builds:
#   graphql - Static library for GraphQL queries with normalized caching
#
# To use in your own project:
#   add_subdirectory(path/to/GraphQL)
#   target_link_libraries(YourApp graphql)

cmake_minimum_required(VERSION 3.13)
project(GraphQL C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================================
# graphql - The GraphQL library
# ============================================================================

add_library(graphql STATIC
    GraphQLCache.cpp
    AsyncGraphQLClient.cpp
    GraphQLSubscription.cpp
)

target_include_directories(graphql
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

# Link to dependencies - these paths are set by the including project
# Expected variables:
#   TCA_ROOT - ComposableArchitecture headers
#   NETWORKING_ROOT - Networking library headers
#   THREADING_ROOT - Threading library headers
#   CJSON_ROOT - cJSON headers
target_include_directories(graphql
    PRIVATE
    ${TCA_ROOT}
    ${NETWORKING_ROOT}
    ${THREADING_ROOT}
    ${CJSON_ROOT}
)

target_compile_options(graphql PRIVATE
    -O1
    -fno-strict-aliasing
    -fexceptions
    -frtti
    -ffunction-sections
    -fdata-sections
    -Wno-error
)
