cmake_minimum_required(VERSION 3.20)
project(ClassicEmoji LANGUAGES C)

# The Classic Emoji extension: Noto Emoji's emoji as 16x16 icon families,
# for apps linking ClassicSDK::Emoji. Resources only, no code: put it in the
# Extensions folder and apps find it at once, without a restart. The icons
# are Apps/Emoji/ClassicEmoji.r, made by Tools/make-classic-emoji.swift.
set(CLASSIC_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "Classic SDK checkout or installation")

set(_out "${CMAKE_BINARY_DIR}/Classic Emoji")
add_custom_command(
  OUTPUT "${_out}.bin"
  COMMAND ${REZ} "${CLASSIC_SDK_ROOT}/Apps/Emoji/ClassicEmoji.r"
    -t INIT -c Emj! -o "${_out}.bin" --cc "${_out}"
  DEPENDS "${CLASSIC_SDK_ROOT}/Apps/Emoji/ClassicEmoji.r"
  COMMENT "Building the Classic Emoji extension"
  VERBATIM)
add_custom_target(ClassicEmoji ALL DEPENDS "${_out}.bin")
