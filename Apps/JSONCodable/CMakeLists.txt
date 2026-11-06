# JSONCodable - Codable-like JSON library for Classic Mac OS
cmake_minimum_required(VERSION 3.13)
project(JSONCodable C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Main library
add_library(jsoncod STATIC
    JSONParser.cpp
    JSONSerializer.cpp
)

target_include_directories(jsoncod
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(jsoncod PRIVATE
    -O1
    -fno-strict-aliasing
    -fexceptions
    -frtti
    -ffunction-sections
    -fdata-sections
)

# Tests subdirectory
# Build tests if this is the main project OR if BUILD_TESTS is ON
option(BUILD_JSONCOD_TESTS "Build JSONCodable tests" OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR OR BUILD_JSONCOD_TESTS)
    add_subdirectory(tests)
endif()
