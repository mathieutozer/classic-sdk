cmake_minimum_required(VERSION 3.20)
project(ChicagoLink LANGUAGES C CXX)
set(CODE_BEIGE_DOCUMENT [=[Beige Link.beige]=])

set(CLASSIC_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "Managed SDK or local SDK checkout")
option(CLASSIC_SDK_NATIVE "Build the macOS live preview" OFF)
option(CLASSIC_SDK_MULTIVERSAL "Use open Toolbox interfaces" ON)
if(NOT EXISTS "${CLASSIC_SDK_ROOT}/cmake/ClassicApplications.cmake")
  message(FATAL_ERROR "Set CLASSIC_SDK_ROOT to your Classic SDK checkout or installation")
endif()
add_subdirectory("${CLASSIC_SDK_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/classic-sdk")

if(CLASSIC_SDK_NATIVE)
  message(FATAL_ERROR "Beige Link has no live preview: it serves a real Mac's screen and files.")
endif()

classic_sdk_add_application(ChicagoLink
  CREATOR [=[ChLk]=]
  DOCUMENT "${CMAKE_CURRENT_SOURCE_DIR}/${CODE_BEIGE_DOCUMENT}"
  SOURCES main.cpp LinkServer.cpp LinkHost.cpp LinkFiles.cpp)

# -DLINK_TRACE=ON writes MacTCP calls to "Beige Link Trace" beside the app.
option(LINK_TRACE "Trace MacTCP calls to a file on the Mac" OFF)
if(LINK_TRACE)
  target_compile_definitions(ChicagoLink PRIVATE LINK_TRACE=1)
endif()
