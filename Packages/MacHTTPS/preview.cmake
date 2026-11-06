# MacHTTPS in the native preview: the same HttpClient, made over Foundation's
# NSURLSession, which does the TLS itself. Nothing is fetched from upstream:
# the engine is 68K code, with prebuilt 68K libraries.
set(recipe "${CMAKE_CURRENT_LIST_DIR}")
if(NOT TARGET machttps_preview)
  add_library(machttps_preview STATIC "${recipe}/preview/HttpClient.mm")
  # Objective-C++, compiled as C++: the app's directory hasn't the OBJCXX
  # language, and a recipe can't enable it from inside a function.
  set_source_files_properties("${recipe}/preview/HttpClient.mm" PROPERTIES LANGUAGE CXX)
  target_compile_options(machttps_preview PRIVATE -x objective-c++ -fobjc-arc)
  set_target_properties(machttps_preview PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_include_directories(machttps_preview PUBLIC "${recipe}/preview/include")
  target_compile_features(machttps_preview PUBLIC cxx_std_20)
  target_link_libraries(machttps_preview PUBLIC "-framework Foundation")
  add_library(MacHTTPS::Client ALIAS machttps_preview)
endif()
