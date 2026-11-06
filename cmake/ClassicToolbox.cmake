# Lets a plain Retro68 project written for Apple's Universal Interfaces build
# with the open Multiversal interfaces, without using the rest of the SDK.
# Code Beige passes it as CMAKE_PROJECT_INCLUDE, so it runs after the project's
# own project() call and changes nothing in the project's files: it adds the
# SDK's stand-in headers (MacTCP.h, Threads.h, Folders.h...) and the
# compatibility header (missing types, const overloads, Apple's two-argument
# calls) to every C and C++ compile, glue for calls with no trap, and Rez
# includes with the definitions Apple's add.
#
# The compatibility header goes in the per-configuration flags: projects set
# CMAKE_C_FLAGS and targets' COMPILE_OPTIONS themselves, but rarely these.
# Their optimization level is left out, so the project's own -O flag stands.

get_filename_component(_classic_sdk "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
if(CMAKE_SYSTEM_NAME STREQUAL "Retro68" AND NOT TARGET classic_toolbox_glue)
  include_directories(BEFORE "${_classic_sdk}/Runtime/MultiversalHeaders")
  list(PREPEND REZ_INCLUDE_PATH "${_classic_sdk}/Runtime/MultiversalRIncludes")
  set(_classic_compat "-include ${_classic_sdk}/Runtime/MultiversalCompat.h")
  foreach(lang C CXX)
    set(CMAKE_${lang}_FLAGS_DEBUG "-g ${_classic_compat}")
    foreach(config RELEASE MINSIZEREL RELWITHDEBINFO)
      set(CMAKE_${lang}_FLAGS_${config} "-DNDEBUG ${_classic_compat}")
    endforeach()
  endforeach()
  add_library(classic_toolbox_glue STATIC "${_classic_sdk}/Runtime/MultiversalGlue.cpp")
  link_libraries(classic_toolbox_glue)
endif()
