cmake_minimum_required(VERSION 3.20)
# The SDK's version (VERSION; CHANGELOG.md says what each one changed). A
# project's document pins one with "sdk", checked by cmake/ClassicVersion.cmake.
set(_classic_sdk_version 0.1.0)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
  file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" _classic_sdk_version LIMIT_COUNT 1)
endif()
project(ClassicSDK VERSION ${_classic_sdk_version} LANGUAGES C CXX)
# In the cache: apps call the SDK's functions from their own scope.
set(CLASSIC_SDK_VERSION ${_classic_sdk_version} CACHE INTERNAL "The Classic SDK's version")

option(CLASSIC_SDK_NATIVE "Build the macOS preview runtime instead of a Classic target" OFF)
option(CLASSIC_SDK_MULTIVERSAL "Use open Toolbox interfaces for the Classic target" OFF)
option(CLASSIC_SDK_DEBUG_LOG "Keep SerialDebug logging, written to Unix:serial_debug.log" OFF)
set(CLASSIC_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
include(cmake/ClassicSources.cmake)

add_library(classic_sdk_yoga STATIC ${CLASSIC_YOGA_SOURCES})
target_include_directories(classic_sdk_yoga PUBLIC Apps/yoga)
target_compile_features(classic_sdk_yoga PUBLIC cxx_std_20)
target_compile_definitions(classic_sdk_yoga PUBLIC YG_ENABLE_EVENTS=0)

add_library(classicui STATIC ${CLASSIC_UI_SOURCES} Runtime/AsyncImageOffline.cpp)
add_library(ClassicSDK::UI ALIAS classicui)
target_include_directories(classicui PUBLIC
  Apps/ClassicUI Apps/ComposableArchitecture Apps/Networking)
target_compile_features(classicui PUBLIC cxx_std_20)
# A target property, so a project's build settings can turn logging on or off.
set_target_properties(classicui PROPERTIES CLASSIC_SDK_DEBUG_LOG ${CLASSIC_SDK_DEBUG_LOG})
set(_classic_sdk_quiet "$<NOT:$<BOOL:$<TARGET_PROPERTY:classicui,CLASSIC_SDK_DEBUG_LOG>>>")
target_compile_definitions(classicui PUBLIC
  $<${_classic_sdk_quiet}:SERIALDEBUG_DISABLE=1> $<${_classic_sdk_quiet}:RELEASE_BUILD=1>
  CLASSICUI_HAS_GA_CONTROLS=1 CLASSICUI_HAS_COLUMN_LIST_VIEW=1)
target_link_libraries(classicui PUBLIC classic_sdk_yoga)

if(CLASSIC_SDK_NATIVE)
  if(NOT APPLE OR CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "Native previews require the macOS host compiler in a separate build directory")
  endif()
  enable_language(OBJCXX)
  target_compile_definitions(classicui PUBLIC CLASSIC_PREVIEW=1)
  # Yoga's static constructors log to the Mac's "Unix:boot.log" (a 68K
  # start-up aid), which here would be a file of that name wherever the
  # preview's working directory is.
  target_compile_definitions(classic_sdk_yoga PRIVATE RELEASE_BUILD=1)
  set_target_properties(classicui classic_sdk_yoga PROPERTIES POSITION_INDEPENDENT_CODE ON)
  set(RETRO68_CINCLUDES "" CACHE PATH "Multiversal CIncludes directory for native preview")
  if(NOT EXISTS "${RETRO68_CINCLUDES}/Multiverse.h")
    message(FATAL_ERROR "Set RETRO68_CINCLUDES to the directory containing Multiverse.h")
  endif()
  target_include_directories(classicui BEFORE PUBLIC Tests/ToolboxShim "${RETRO68_CINCLUDES}")
  target_sources(classicui PRIVATE Tests/ToolboxShim/ToolboxStubs.cpp Tests/ToolboxShim/FrameBuffer.cpp
    Tests/ToolboxShim/MacFonts.cpp Tests/ToolboxShim/TextEditStandIn.cpp)
  target_compile_options(classicui PUBLIC
    -fpascal-strings -include "${CMAKE_CURRENT_SOURCE_DIR}/Tests/ToolboxShim/ToolboxCompat.h"
    -Wno-deprecated-declarations -Wno-deprecated-anon-enum-enum-conversion
    -Wno-int-to-pointer-cast)
  # The Mac's TrueType fonts (Charcoal, and sizes with no bitmap) drawn as
  # Mac OS's scaler draws them: FreeType's classic (v35) hinting, in black
  # and white. A pinned release, TrueType only, fetched once per build
  # directory; without it the preview's TrueType text falls back to CoreText.
  option(CLASSIC_SDK_PREVIEW_TRUETYPE "Draw the Mac's TrueType fonts in the preview with FreeType" ON)
  if(CLASSIC_SDK_PREVIEW_TRUETYPE)
    include(FetchContent)
    foreach(feature ZLIB BZIP2 PNG HARFBUZZ BROTLI)
      set(FT_DISABLE_${feature} ON CACHE BOOL "" FORCE)
    endforeach()
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(freetype
      GIT_REPOSITORY https://github.com/freetype/freetype.git
      GIT_TAG VER-2-13-3
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(freetype)
    set_target_properties(freetype PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(classicui PRIVATE freetype)
    set_source_files_properties(Tests/ToolboxShim/MacFonts.cpp PROPERTIES COMPILE_DEFINITIONS CLASSIC_PREVIEW_FREETYPE=1)
  endif()
  add_library(classic_sdk_text STATIC Tests/ToolboxShim/CoreTextRenderer.mm)
  target_include_directories(classic_sdk_text PRIVATE Tests/ToolboxShim)
  target_link_libraries(classic_sdk_text PUBLIC
    "-framework CoreText" "-framework CoreGraphics" "-framework CoreFoundation")
  target_link_libraries(classicui PUBLIC classic_sdk_text)
  # Snapshot tests (classic_sdk_add_snapshot_tests) play scenes against an
  # app's preview library with this tool, and render with this font.
  add_executable(classic_snapshot EXCLUDE_FROM_ALL Tests/Snapshot/SnapshotRunner.cpp)
  set_target_properties(classic_snapshot PROPERTIES OUTPUT_NAME classic-snapshot)
  target_compile_features(classic_snapshot PRIVATE cxx_std_17)
  target_link_libraries(classic_snapshot PRIVATE
    "-framework CoreFoundation" "-framework CoreGraphics" "-framework ImageIO")
  set(_classic_sdk_font "${CMAKE_CURRENT_SOURCE_DIR}/../Package/ChicagoKit/Sources/ClassicRendering/Resources/ChicagoFLF.ttf")
  if(NOT EXISTS "${_classic_sdk_font}")
    set(_classic_sdk_font "")
  endif()
  set(CLASSIC_SDK_PREVIEW_FONT "${_classic_sdk_font}" CACHE FILEPATH "TrueType font the preview draws text with")
  # The Mac's own bitmap fonts, where Code Beige has copied them from the
  # user's system disk (scripts/extract-mac-fonts.py): snapshots then draw text
  # as the Mac does. Before the rename the workspace was ~/.chicago.
  set(_classic_sdk_mac_fonts "$ENV{HOME}/.codebeige/fonts/Mac Fonts.rsrc")
  if(NOT EXISTS "${_classic_sdk_mac_fonts}")
    set(_classic_sdk_mac_fonts "$ENV{HOME}/.chicago/fonts/Mac Fonts.rsrc")
  endif()
  if(NOT EXISTS "${_classic_sdk_mac_fonts}")
    set(_classic_sdk_mac_fonts "")
  endif()
  set(CLASSIC_SDK_PREVIEW_MAC_FONTS "${_classic_sdk_mac_fonts}" CACHE FILEPATH
    "Resource file of the Mac's bitmap fonts for the preview, or empty")
else()
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Retro68")
    message(FATAL_ERROR "Select the Retro68 toolchain, or use -DCLASSIC_SDK_NATIVE=ON for preview")
  endif()
  add_library(classic_sdk_atomics STATIC Apps/ClassicUI/atomic_compat.c)
  if(CLASSIC_SDK_MULTIVERSAL)
    target_sources(classicui PRIVATE Runtime/MultiversalGlue.cpp)
    if(NOT RETRO68_CINCLUDES)
      get_filename_component(_retro_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
      get_filename_component(_retro_root "${_retro_bin}" DIRECTORY)
      set(RETRO68_CINCLUDES "${_retro_root}/multiversal/CIncludes")
    endif()
    if(NOT EXISTS "${RETRO68_CINCLUDES}/Multiverse.h")
      message(FATAL_ERROR "Set RETRO68_CINCLUDES to the open interface headers")
    endif()
    target_include_directories(classicui BEFORE PUBLIC
      Runtime/MultiversalHeaders "${RETRO68_CINCLUDES}")
    target_compile_options(classicui PUBLIC
      -include "${CMAKE_CURRENT_SOURCE_DIR}/Runtime/MultiversalCompat.h")
  endif()
  target_link_libraries(classicui PUBLIC classic_sdk_atomics)
  # On 68K, size matters more than speed: Release's -O3 makes Yoga and the
  # libstdc++ templates about 60% bigger than -Os. Scoped to the SDK's targets;
  # classic_sdk_add_application does the same for the app.
  foreach(lang C CXX)
    string(REPLACE "-O3" "-Os" CMAKE_${lang}_FLAGS_RELEASE "${CMAKE_${lang}_FLAGS_RELEASE}")
  endforeach()
  target_compile_options(classicui PUBLIC -ffunction-sections -fdata-sections)
  target_compile_options(classic_sdk_yoga PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(classicui INTERFACE -Wl,-gc-sections)
endif()

include(cmake/ClassicApplications.cmake)

# Optional data libraries. UI-only projects do not initialize a network stack.
add_library(classic_sdk_graphql STATIC EXCLUDE_FROM_ALL
  Apps/JSONCodable/JSONParser.cpp Apps/JSONCodable/JSONSerializer.cpp
  Apps/GraphQL/GraphQLCache.cpp)
add_library(ClassicSDK::GraphQL ALIAS classic_sdk_graphql)
target_include_directories(classic_sdk_graphql PUBLIC Apps/JSONCodable Apps/GraphQL)
target_link_libraries(classic_sdk_graphql PUBLIC ClassicSDK::UI)

if(NOT CLASSIC_SDK_NATIVE)
  add_library(classic_sdk_networking STATIC EXCLUDE_FROM_ALL Apps/Networking/MacTCPNetworking.cpp)
  add_library(ClassicSDK::Networking ALIAS classic_sdk_networking)
  target_link_libraries(classic_sdk_networking PUBLIC ClassicSDK::UI)

  # Cooperative threads on the Thread Manager, for TCAApp and background work.
  add_library(classic_sdk_threading STATIC EXCLUDE_FROM_ALL
    Apps/Threading/Thread.cpp Apps/Threading/Semaphore.cpp)
  add_library(ClassicSDK::Threading ALIAS classic_sdk_threading)
  target_include_directories(classic_sdk_threading PUBLIC Apps/Threading)
  target_link_libraries(classic_sdk_threading PUBLIC ClassicSDK::UI)

  # An app's settings in a file in the Preferences folder (Preferences.h).
  add_library(classic_sdk_preferences STATIC EXCLUDE_FROM_ALL Apps/Preferences/Preferences.cpp)
  add_library(ClassicSDK::Preferences ALIAS classic_sdk_preferences)
  target_include_directories(classic_sdk_preferences PUBLIC Apps/Preferences)
  target_link_libraries(classic_sdk_preferences PUBLIC ClassicSDK::UI)

  # Emoji drawn from the Classic Emoji extension, when the Mac has it.
  add_library(classic_sdk_emoji STATIC EXCLUDE_FROM_ALL Apps/Emoji/ClassicEmoji.cpp)
  add_library(ClassicSDK::Emoji ALIAS classic_sdk_emoji)
  target_include_directories(classic_sdk_emoji PUBLIC Apps/Emoji)
  target_link_libraries(classic_sdk_emoji PUBLIC ClassicSDK::UI)

  # The Classic Emoji extension itself: a resource file of icon families to
  # put in the Extensions folder. Build it with the ClassicEmojiExtension target.
  set(_emoji_out "${CMAKE_BINARY_DIR}/Classic Emoji")
  add_custom_command(
    OUTPUT "${_emoji_out}.bin"
    COMMAND ${REZ} "${CMAKE_CURRENT_SOURCE_DIR}/Apps/Emoji/ClassicEmoji.r"
      -t INIT -c Emj! -o "${_emoji_out}.bin" --cc "${_emoji_out}" --cc "${CMAKE_BINARY_DIR}/%Classic Emoji.ad"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Apps/Emoji/ClassicEmoji.r"
    COMMENT "Building the Classic Emoji extension"
    VERBATIM)
  add_custom_target(ClassicEmojiExtension DEPENDS "${_emoji_out}.bin")

else()
  # The preview's networking and threading: real HTTP through Foundation's
  # NSURLSession, and no Thread Manager (Thread::initialize says so).
  # Networking.h is plain C++: built without the Toolbox stand-in, whose
  # types clash with Foundation's.
  add_library(classic_sdk_networking STATIC EXCLUDE_FROM_ALL Preview/NetworkingFoundation.mm)
  add_library(ClassicSDK::Networking ALIAS classic_sdk_networking)
  target_include_directories(classic_sdk_networking PUBLIC Apps/Networking)
  target_compile_features(classic_sdk_networking PUBLIC cxx_std_20)
  target_link_libraries(classic_sdk_networking PUBLIC "-framework Foundation")
  target_compile_options(classic_sdk_networking PRIVATE -fobjc-arc)

  add_library(classic_sdk_threading STATIC EXCLUDE_FROM_ALL Preview/ThreadStubs.cpp)
  add_library(ClassicSDK::Threading ALIAS classic_sdk_threading)
  target_include_directories(classic_sdk_threading PUBLIC Apps/Threading)
  target_link_libraries(classic_sdk_threading PUBLIC ClassicSDK::UI)

  # Settings and files kept on this Mac, and no Classic Emoji extension.
  add_library(classic_sdk_preferences STATIC EXCLUDE_FROM_ALL Preview/PreferencesHost.cpp)
  add_library(ClassicSDK::Preferences ALIAS classic_sdk_preferences)
  target_include_directories(classic_sdk_preferences PUBLIC Apps/Preferences)
  target_link_libraries(classic_sdk_preferences PUBLIC ClassicSDK::UI)

  add_library(classic_sdk_emoji STATIC EXCLUDE_FROM_ALL Preview/ClassicEmojiHost.cpp)
  add_library(ClassicSDK::Emoji ALIAS classic_sdk_emoji)
  target_include_directories(classic_sdk_emoji PUBLIC Apps/Emoji)
  target_link_libraries(classic_sdk_emoji PUBLIC ClassicSDK::UI)
endif()

# GraphQL requests on a worker thread, so the UI keeps running while they wait.
# In the preview, over Foundation with no worker: what the generated
# operations link against, so an app with GraphQL previews too.
add_library(classic_sdk_async_graphql STATIC EXCLUDE_FROM_ALL Apps/GraphQL/AsyncGraphQLClient.cpp)
add_library(ClassicSDK::AsyncGraphQL ALIAS classic_sdk_async_graphql)
target_link_libraries(classic_sdk_async_graphql PUBLIC
  ClassicSDK::GraphQL ClassicSDK::Networking ClassicSDK::Threading)
if(CLASSIC_SDK_NATIVE)
  # Linked into the preview's shared library.
  set_target_properties(classic_sdk_graphql classic_sdk_networking classic_sdk_threading
    classic_sdk_async_graphql classic_sdk_preferences classic_sdk_emoji PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
