# Networking - Foundation-inspired networking library for Classic Mac OS
#
# This builds:
#   networking - Static library for HTTP requests via Open Transport
#
# To use in your own project:
#   add_subdirectory(path/to/Networking)
#   target_link_libraries(YourApp networking)

cmake_minimum_required(VERSION 3.13)
project(Networking C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================================
# networking - The networking library
# ============================================================================

add_library(networking STATIC
    Networking.cpp
)

target_include_directories(networking
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(networking PRIVATE
    -fexceptions
    -frtti
    -ffunction-sections
    -fdata-sections
)
