# JSONCodable Tests

cmake_minimum_required(VERSION 3.13)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Test sources
set(TEST_SOURCES
    test_main.cpp
    test_json_parser.cpp
    test_json_codable.cpp
)

# TestFramework.h lives alongside the tests
set(TESTFRAMEWORK_PATH ${CMAKE_CURRENT_SOURCE_DIR})

# Test compile options - Release build
set(TEST_OPTIONS
    -O2
    -DRELEASE_BUILD
    -fno-strict-aliasing
    -fexceptions
    -frtti
    -ffunction-sections
    -fdata-sections
    -Wno-error
)

# Build test application
add_application(TestJSONCodable
    ${TEST_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/../JSONParser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../JSONSerializer.cpp
)

target_include_directories(TestJSONCodable PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${TESTFRAMEWORK_PATH}
)

target_compile_options(TestJSONCodable PRIVATE ${TEST_OPTIONS})
target_link_options(TestJSONCodable PRIVATE -Wl,-gc-sections)

# Copy to shared folder after build
add_custom_command(TARGET TestJSONCodable_APPL POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
        ${CMAKE_CURRENT_BINARY_DIR}/TestJSONCodable.APPL
        $ENV{HOME}/68kShared/TestJSONCodable.APPL
    COMMENT "Copying TestJSONCodable.APPL to shared folder"
)
