include(CMakeParseArguments)
include("${CMAKE_CURRENT_LIST_DIR}/ClassicPackages.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/ClassicVersion.cmake")

# Keep generation and compilation artifacts in the consuming project's build tree.
function(classic_sdk_add_application name)
  cmake_parse_arguments(APP "" "DOCUMENT;CREATOR" "SOURCES" ${ARGN})
  if(CLASSIC_SDK_NATIVE OR NOT APP_DOCUMENT OR NOT APP_SOURCES)
    message(FATAL_ERROR "classic_sdk_add_application requires a Classic build, DOCUMENT, and SOURCES")
  endif()
  find_program(CLASSIC_SWIFT_EXECUTABLE swift REQUIRED)
  get_filename_component(document "${APP_DOCUMENT}" ABSOLUTE)
  classic_sdk_check_document_version("${document}")
  set(generated "${CMAKE_CURRENT_BINARY_DIR}/Generated")
  set(converter "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Tools/classicui2rez.swift")
  add_custom_command(OUTPUT "${generated}/${name}.r" "${generated}/ResourceIDs.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated}"
    COMMAND "${CLASSIC_SWIFT_EXECUTABLE}" "${converter}" "${document}"
      "${generated}/${name}.r" --header "${generated}/ResourceIDs.h"
    DEPENDS "${document}" "${converter}"
    VERBATIM)
  add_application(${name} CREATOR "${APP_CREATOR}" ${APP_SOURCES} "${generated}/${name}.r")
  # Without hasBundle the Finder ignores the BNDL the document's icons make.
  find_program(CLASSIC_PYTHON_EXECUTABLE python3)
  if(CLASSIC_PYTHON_EXECUTABLE AND TARGET ${name}_APPL)
    add_custom_command(TARGET ${name}_APPL POST_BUILD
      COMMAND "${CLASSIC_PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Tools/set-bundle-bit.py"
        "${CMAKE_CURRENT_BINARY_DIR}/${name}.APPL" "${CMAKE_CURRENT_BINARY_DIR}/${name}.bin"
        "${CMAKE_CURRENT_BINARY_DIR}/%${name}.ad"
      VERBATIM)
  endif()
  target_link_libraries(${name} PRIVATE ClassicSDK::UI)
  target_include_directories(${name} PRIVATE "${generated}")
  classic_sdk_apply_build_settings(${name} "${document}")
  classic_sdk_link_libraries(${name} "${document}")
  classic_sdk_add_packages(${name} "${APP_CREATOR}" "${document}")
endfunction()

# The SDK libraries the document's `libraries` list names, such as "Emoji"
# or "AsyncGraphQL", linked as ClassicSDK::<name>. Packages are for other
# people's code; these come with the SDK.
function(classic_sdk_link_libraries name document)
  cmake_parse_arguments(LINK "PREVIEW" "" "" ${ARGN})
  file(READ "${document}" json)
  string(JSON count ERROR_VARIABLE missing LENGTH "${json}" libraries)
  if(missing OR count EQUAL 0)
    return()
  endif()
  math(EXPR last "${count} - 1")
  foreach(index RANGE ${last})
    string(JSON library GET "${json}" libraries ${index})
    if(NOT TARGET ClassicSDK::${library})
      # The preview has the libraries the macOS Toolbox stand-in can run.
      if(LINK_PREVIEW)
        message(STATUS "ClassicSDK::${library} isn't in the preview yet; left out.")
        continue()
      endif()
      message(FATAL_ERROR "The document asks for ClassicSDK::${library}, which this SDK doesn't have.")
    endif()
    target_link_libraries(${name} PRIVATE ClassicSDK::${library})
  endforeach()
endfunction()

# Applies the document's buildSettings (see Chicago's BuildSettings) to the app
# and every Classic SDK library it may link. Unset values keep the defaults:
# Release at -Os, exceptions and RTTI on, logging off. Flags a project adds
# itself after classic_sdk_add_application still win.
function(classic_sdk_apply_build_settings name document)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${document}")
  file(READ "${document}" json)
  string(TOLOWER "${CMAKE_BUILD_TYPE}" build_type)
  if(build_type STREQUAL "debug" OR build_type STREQUAL "")
    set(config debug)
  else()
    set(config release)
  endif()

  set(options "")
  string(JSON optimization ERROR_VARIABLE missing GET "${json}" buildSettings optimization ${config})
  if(NOT missing)
    list(APPEND options "-${optimization}")
  elseif(config STREQUAL "release")
    list(APPEND options -Os)
  endif()
  string(JSON exceptions ERROR_VARIABLE missing GET "${json}" buildSettings cppExceptions)
  if(NOT missing)
    if(exceptions)
      list(APPEND options -fexceptions)
    else()
      list(APPEND options -fno-exceptions)
    endif()
  endif()
  string(JSON runtime_types ERROR_VARIABLE missing GET "${json}" buildSettings cppRuntimeTypes)
  if(NOT missing)
    if(runtime_types)
      list(APPEND options -frtti)
    else()
      list(APPEND options -fno-rtti)
    endif()
  endif()

  foreach(target ${name} classicui classic_sdk_yoga classic_sdk_atomics classic_sdk_graphql
      classic_sdk_networking classic_sdk_threading classic_sdk_async_graphql)
    if(TARGET ${target} AND options)
      target_compile_options(${target} PRIVATE ${options})
    endif()
  endforeach()

  string(JSON logging ERROR_VARIABLE missing GET "${json}" buildSettings debugLogging ${config})
  if(NOT missing AND TARGET classicui)
    set_target_properties(classicui PROPERTIES CLASSIC_SDK_DEBUG_LOG ${logging})
  endif()
  message(STATUS "Classic SDK build settings (${config}): ${options}")
endfunction()

function(classic_sdk_add_preview name)
  cmake_parse_arguments(APP "" "" "SOURCES" ${ARGN})
  if(NOT CLASSIC_SDK_NATIVE OR NOT APP_SOURCES)
    message(FATAL_ERROR "classic_sdk_add_preview requires CLASSIC_SDK_NATIVE and SOURCES")
  endif()
  set(preview "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Preview")
  add_library(${name} SHARED ${APP_SOURCES}
    "${preview}/ClassicPreviewSession.cpp" "${preview}/ClassicPreviewEngine.cpp" "${preview}/PreviewMain.cpp")
  target_link_libraries(${name} PRIVATE ClassicSDK::UI)
  target_include_directories(${name} PUBLIC "${preview}")
  target_compile_definitions(${name} PRIVATE CLASSIC_PREVIEW=1)
  # The SDK libraries the app's document names, where the preview has them
  # (the generated GraphQL operations need AsyncGraphQL, for one).
  if(NOT CODE_BEIGE_DOCUMENT AND CHICAGO_DOCUMENT)
    set(CODE_BEIGE_DOCUMENT "${CHICAGO_DOCUMENT}")  # its name before the rename
  endif()
  if(CODE_BEIGE_DOCUMENT AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${CODE_BEIGE_DOCUMENT}")
    set(document "${CMAKE_CURRENT_SOURCE_DIR}/${CODE_BEIGE_DOCUMENT}")
    classic_sdk_check_document_version("${document}")
    classic_sdk_link_libraries(${name} "${document}" PREVIEW)
    # Packages, by their preview versions (the app's own code calls them).
    file(READ "${document}" json)
    string(JSON creator ERROR_VARIABLE no_creator GET "${json}" appInfo creator)
    classic_sdk_add_packages(${name} "${creator}" "${document}" PREVIEW)
  endif()
  # Generated GraphQL operations call the async client whether or not the
  # app does. The 68K linker drops them unused before it looks; the macOS
  # one wants every symbol found first.
  file(GLOB _generated_operations "${CMAKE_CURRENT_SOURCE_DIR}/Generated/*.generated.cpp")
  if(_generated_operations AND TARGET ClassicSDK::AsyncGraphQL)
    target_link_libraries(${name} PRIVATE ClassicSDK::AsyncGraphQL)
  endif()
  # Only the engine's C API leaves the library. Chicago loads one preview
  # library per open project into the same process, and dyld merges the weak
  # symbols every C++ library exports (inline functions, their statics,
  # templates) across all of them: a second preview would run on the first
  # one's statics (its window registry, say) and draw nothing.
  target_link_options(${name} PRIVATE "LINKER:-exported_symbol,_cp_*")
  add_custom_command(TARGET ${name} POST_BUILD
    COMMAND /usr/bin/codesign -f -s - "$<TARGET_FILE:${name}>" VERBATIM)
endfunction()

# Snapshot tests: each scene plays against the preview library and compares
# the screens it names with PNGs under REFERENCES (default Tests/References).
# Run them with ctest; CLASSIC_SNAPSHOT_RECORD=1 ctest rewrites the references.
#   classic_sdk_add_snapshot_tests(classicpreview SCENES Tests/main.scene)
# A macro, because enable_testing() only takes effect in the caller's scope.
macro(classic_sdk_add_snapshot_tests)
  enable_testing()
  _classic_sdk_add_snapshot_tests(${ARGN})
endmacro()
function(_classic_sdk_add_snapshot_tests preview)
  cmake_parse_arguments(TEST "" "REFERENCES" "SCENES" ${ARGN})
  if(NOT CLASSIC_SDK_NATIVE OR NOT TEST_SCENES)
    message(FATAL_ERROR "classic_sdk_add_snapshot_tests requires CLASSIC_SDK_NATIVE and SCENES")
  endif()
  if(NOT TEST_REFERENCES)
    set(TEST_REFERENCES "${CMAKE_CURRENT_SOURCE_DIR}/Tests/References")
  endif()
  get_filename_component(references "${TEST_REFERENCES}" ABSOLUTE)
  add_dependencies(${preview} classic_snapshot)
  set(mac_fonts)
  if(CLASSIC_SDK_PREVIEW_MAC_FONTS)
    set(mac_fonts --mac-fonts "${CLASSIC_SDK_PREVIEW_MAC_FONTS}")
  endif()
  foreach(scene IN LISTS TEST_SCENES)
    get_filename_component(path "${scene}" ABSOLUTE)
    get_filename_component(scene_name "${scene}" NAME_WE)
    add_test(NAME snapshot.${scene_name}
      COMMAND classic_snapshot run "$<TARGET_FILE:${preview}>" "${path}"
        --font "${CLASSIC_SDK_PREVIEW_FONT}" ${mac_fonts} --references "${references}"
        --output "${CMAKE_CURRENT_BINARY_DIR}/Snapshots")
  endforeach()
endfunction()
