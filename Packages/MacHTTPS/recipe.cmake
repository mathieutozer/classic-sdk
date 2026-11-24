# MacHTTPS: HTTPS for any app. TLS 1.2 over MacTCP with mbedTLS and 68020
# assembly for the elliptic-curve maths, by Lin van der Slikke (0BSD), from
# the engine in Claude68's repository. Provides MacHTTPS::Client, whose
# HttpClient makes HTTPS requests and streams replies.
#
# Built from the upstream sources, untouched but for one line in its network
# wait (below). The engine is compiled into the
# app rather than a library because its curve code replaces some of
# mbedTLS's own functions, which only works when the objects come first.

set(upstream "${PACKAGE_SOURCE_DIR}/src")
set(recipe "${CMAKE_CURRENT_LIST_DIR}")
set(generated "${PACKAGE_BINARY_DIR}/include")

# MacTCPHelper's headers make bool an int for C, the size its prebuilt library
# uses. Copy them with that kept as a macro, so it doesn't clash with stdbool.
file(GLOB mactcp_headers "${upstream}/core/lib/mactcp/*.h")
foreach(header ${mactcp_headers})
  get_filename_component(header_name "${header}" NAME)
  file(READ "${header}" text)
  string(REPLACE "typedef int bool;" "#undef bool\n#define bool int" text "${text}")
  file(WRITE "${generated}/mactcp/${header_name}.new" "${text}")
  file(COPY_FILE "${generated}/mactcp/${header_name}.new" "${generated}/mactcp/${header_name}" ONLY_IF_DIFFERENT)
endforeach()

# What the engine reads from the app's config.h: where its TLS caches live.
file(CONFIGURE OUTPUT "${generated}/config.h" CONTENT
  "#pragma once\n#define PREFS_FILE \"\\p${PACKAGE_APP} TLS\"\n#define PREFS_FILE_CREATOR '${PACKAGE_APP_CREATOR}'\n")

set(net "${upstream}/core/net")

# While it waits for an answer, the engine calls WaitNextEvent to let the
# emulator's network thread run, and throws away the event it gets: keys
# typed while a request is out never reach the app. Wait for no events
# instead, as the SDK's own networking does; the app's event loop gets them.
file(READ "${net}/net_sockets_mac.c" text)
set(swallows "WaitNextEvent(everyEvent & ~(updateMask | activMask), &_e, 1, nil);")
string(FIND "${text}" "${swallows}" at)
if(at EQUAL -1)
  message(FATAL_ERROR "MacHTTPS: net_sockets_mac.c's network wait has changed; check it still leaves events alone")
endif()
string(REPLACE "${swallows}" "WaitNextEvent(0, &_e, 1, nil);" text "${text}")
file(WRITE "${generated}/net_sockets_mac.c.new" "${text}")
file(COPY_FILE "${generated}/net_sockets_mac.c.new" "${generated}/net_sockets_mac.c" ONLY_IF_DIFFERENT)

set(engine_sources
  ${net}/HttpClient.cpp ${net}/HttpResponse.cpp ${net}/Uri.cpp ${net}/RootCert.cpp ${net}/gason.cpp
  ${net}/http_parser.c ${net}/yuarel.c ${generated}/net_sockets_mac.c ${net}/fast_alloc.c ${net}/mac_entropy.c
  ${net}/uECC.c ${net}/uecc_alt.c ${net}/curve25519_sat.c
  ${upstream}/core/helpers/prefs_io.cpp
  ${recipe}/MacHTTPSGlue.cpp)

add_library(machttps INTERFACE)
add_library(MacHTTPS::Client ALIAS machttps)
target_sources(machttps INTERFACE ${engine_sources})
target_include_directories(machttps INTERFACE
  "${recipe}/include" "${generated}" "${net}" "${upstream}/core" "${upstream}/core/helpers"
  "${upstream}/core/lib" "${upstream}/core/lib/mbedtls/include")
target_compile_definitions(machttps INTERFACE SSL_ENABLED)
# The engine's C predates C23, where bool is a keyword.
target_compile_options(machttps INTERFACE $<$<COMPILE_LANGUAGE:C>:-std=gnu99>)
target_link_libraries(machttps INTERFACE
  "${upstream}/core/lib/mbedtls/libmbedtls.a" "${upstream}/core/lib/mbedtls/libmbedx509.a"
  "${upstream}/core/lib/mbedtls/libmbedcrypto.a" "${upstream}/core/lib/mactcp/libMacTCPHelper.a")
target_link_options(machttps INTERFACE -Wl,--allow-multiple-definition)

# The curve code's assembly, assembled for the 68020 by the compiler driver,
# so the app needn't enable CMake's ASM language.
foreach(assembly vli_mult_comba_m68k vli_square_comba_m68k solinas_p256_m68k)
  set(object "${PACKAGE_BINARY_DIR}/${assembly}.o")
  add_custom_command(OUTPUT "${object}"
    COMMAND "${CMAKE_C_COMPILER}" -m68020 -c "${net}/${assembly}.s" -o "${object}"
    DEPENDS "${net}/${assembly}.s" VERBATIM)
  set_source_files_properties("${object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(machttps INTERFACE "${object}")
endforeach()

# Per-file flags from upstream's CMakeLists: the curve code needs the 68020's
# 32-bit multiply.
set(uecc_flags -m68020 -O3 -Dasm_mult=1 -Dasm_square=1 -Dasm_solinas_p256=1
  -DuECC_OPTIMIZATION_LEVEL=2 -DuECC_SQUARE_FUNC=1 -DuECC_WORD_SIZE=4 -DuECC_SUPPORTS_secp256r1=1
  -DuECC_SUPPORTS_secp160r1=0 -DuECC_SUPPORTS_secp192r1=0 -DuECC_SUPPORTS_secp224r1=0
  -DuECC_SUPPORTS_secp256k1=0 -DuECC_VLI_NATIVE_LITTLE_ENDIAN=0)
set_source_files_properties(${net}/uECC.c ${net}/uecc_alt.c PROPERTIES COMPILE_OPTIONS "${uecc_flags}")
set_source_files_properties(${net}/curve25519_sat.c PROPERTIES COMPILE_OPTIONS "-m68020;-O3;-Dsat_vli_asm=1")
