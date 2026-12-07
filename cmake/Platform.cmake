include_guard(GLOBAL)

# sbx_detect_target_platform(BUILD_TYPE <variable> PLATFORM <variable> COMPILER <variable>): sets each variable in the caller's scope to DEBUG/RELEASE, WIN32/APPLE/LINUX and CLANG/GNU/MSC.
function(sbx_detect_target_platform)
  cmake_parse_arguments(PARSE_ARGV 0 arg "" "BUILD_TYPE;PLATFORM;COMPILER" "")

  if(NOT arg_BUILD_TYPE OR NOT arg_PLATFORM OR NOT arg_COMPILER OR arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "sbx_detect_target_platform(BUILD_TYPE <variable> PLATFORM <variable> COMPILER <variable>)")
  endif()

  if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(build_type "DEBUG")
  else()
    set(build_type "RELEASE")
  endif()

  if(WIN32)
    set(platform "WIN32")
  elseif(APPLE)
    set(platform "APPLE")
  elseif(UNIX)
    set(platform "LINUX")
  else()
    message(FATAL_ERROR "Unsupported operating system")
  endif()

  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    set(compiler "CLANG")
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(compiler "GNU")
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(compiler "MSC")
  else()
    message(FATAL_ERROR "Unsupported compiler: ${CMAKE_CXX_COMPILER_ID}")
  endif()

  set(${arg_BUILD_TYPE} ${build_type} PARENT_SCOPE)
  set(${arg_PLATFORM} ${platform} PARENT_SCOPE)
  set(${arg_COMPILER} ${compiler} PARENT_SCOPE)
endfunction()

# sbx_set_install_rpath(): makes installed binaries find libraries next to themselves; must run before any target is created.
function(sbx_set_install_rpath)
  if(APPLE)
    set(CMAKE_INSTALL_RPATH "@loader_path" PARENT_SCOPE)
  elseif(UNIX)
    set(CMAKE_INSTALL_RPATH "$ORIGIN" PARENT_SCOPE)
  endif()
endfunction()
