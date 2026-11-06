cmake_minimum_required(VERSION 3.20)
project(ClassicPreview LANGUAGES C CXX)
set(CLASSIC_SDK_NATIVE ON CACHE BOOL "Build native preview" FORCE)
set(PREVIEW_APP_DIR "" CACHE PATH "External application source directory")
set(PREVIEW_EXTRA_SOURCES "" CACHE STRING "Additional application sources for preview")
if(NOT EXISTS "${PREVIEW_APP_DIR}/preview_main.cpp")
  message(FATAL_ERROR "Set PREVIEW_APP_DIR to an app containing preview_main.cpp")
endif()
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.." "${CMAKE_CURRENT_BINARY_DIR}/classic-sdk")
classic_sdk_add_preview(classicpreview SOURCES
  "${PREVIEW_APP_DIR}/preview_main.cpp"
  "${PREVIEW_APP_DIR}/Generated/ResourceData.cpp"
  ${PREVIEW_EXTRA_SOURCES})
target_include_directories(classicpreview PRIVATE "${PREVIEW_APP_DIR}" "${PREVIEW_APP_DIR}/Generated")
