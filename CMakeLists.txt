cmake_minimum_required(VERSION 3.25)

project(libsbx VERSION 0.3.0 LANGUAGES CXX)

get_property(SBX_IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)

if(NOT SBX_IS_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

if(APPLE)
  set(CMAKE_INSTALL_RPATH "@loader_path")
elseif(UNIX)
  set(CMAKE_INSTALL_RPATH "$ORIGIN")
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake/modules")

# Build type

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(SBX_BUILD_TYPE "DEBUG")
else()
  set(SBX_BUILD_TYPE "RELEASE")
endif()

# Operating system

if(WIN32)
  set(SBX_PLATFORM "WIN32")
elseif(APPLE)
  set(SBX_PLATFORM "APPLE")
elseif(UNIX)
  set(SBX_PLATFORM "LINUX")
else()
  message(FATAL_ERROR "Unsupported operating system")
endif()

message(STATUS "SBX_PLATFORM: ${SBX_PLATFORM}")

# Compiler

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
  set(SBX_COMPILER "CLANG")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  set(SBX_COMPILER "GNU")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  set(SBX_COMPILER "MSC")
else()
  message(FATAL_ERROR "Unsupported compiler: ${CMAKE_CXX_COMPILER_ID}")
endif()

message(STATUS "SBX_COMPILER: ${SBX_COMPILER}")

set(_SBX_ENABLE_PROFILING_DEFAULT OFF)

if(SBX_BUILD_TYPE STREQUAL "DEBUG")
  set(_SBX_ENABLE_PROFILING_DEFAULT ON)
endif()

# Options

option(SBX_BUILD_RUNTIME "Build runtime" ON)
option(SBX_BUILD_EDITOR "Build editor" ON)
option(SBX_BUILD_LAUNCHER "Build launcher" ON)
option(SBX_BUILD_TESTS "Build tests" ON)
option(SBX_ENABLE_PROFILING "Enable tracy profiling" ${_SBX_ENABLE_PROFILING_DEFAULT})
option(SBX_TRACK_MEMORY "Track global new/delete allocation statistics" OFF)
option(SBX_PREFER_CPU_DEVICE "Prefer CPU device" OFF)

message(STATUS "SBX_BUILD_RUNTIME: ${SBX_BUILD_RUNTIME}")
message(STATUS "SBX_BUILD_EDITOR: ${SBX_BUILD_EDITOR}")
message(STATUS "SBX_BUILD_LAUNCHER: ${SBX_BUILD_LAUNCHER}")
message(STATUS "SBX_BUILD_TESTS: ${SBX_BUILD_TESTS}")
message(STATUS "SBX_ENABLE_PROFILING: ${SBX_ENABLE_PROFILING}")
message(STATUS "SBX_TRACK_MEMORY: ${SBX_TRACK_MEMORY}")
message(STATUS "SBX_PREFER_CPU_DEVICE: ${SBX_PREFER_CPU_DEVICE}")

# Build metadata

set(SBX_COMMIT_HASH "unknown")

find_package(Git QUIET)

if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
  execute_process(
    COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    OUTPUT_VARIABLE SBX_COMMIT_HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
endif()

message(STATUS "Git commit: ${SBX_COMMIT_HASH}")

set(SBX_DATA_OUT_DIR ${PROJECT_BINARY_DIR}/share/${PROJECT_NAME})

set(SBX_SHADER_SRC_DIR ${PROJECT_SOURCE_DIR}/shaders)
set(SBX_SHADER_OUT_DIR ${SBX_DATA_OUT_DIR}/shaders)

set(SBX_DOTNET_OUT_DIR ${SBX_DATA_OUT_DIR}/dotnet)

set(SBX_DATA_MANIFEST ${SBX_DATA_OUT_DIR}/manifest.txt)
file(WRITE ${SBX_DATA_MANIFEST} "libsbx ${PROJECT_VERSION} (${SBX_COMMIT_HASH})\n")

# External dependencies

# System packages
find_package(Nethost REQUIRED MODULE)
find_package(slang REQUIRED MODULE)
find_package(Vulkan REQUIRED)

# Conan packages
find_package(dr_libs CONFIG REQUIRED)
find_package(fastgltf CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(imgui-node-editor CONFIG REQUIRED)
find_package(imguizmo CONFIG REQUIRED)
find_package(implot CONFIG REQUIRED)
find_package(lz4 CONFIG REQUIRED)
find_package(meshoptimizer CONFIG REQUIRED)
find_package(OpenAL CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(stb CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(yaml-cpp CONFIG REQUIRED)
find_package(zstd CONFIG REQUIRED)

if(SBX_ENABLE_PROFILING)
  find_package(Tracy CONFIG REQUIRED)
endif()

if(SBX_BUILD_TESTS)
  find_package(GTest CONFIG REQUIRED)
endif()

include(Warnings)

# Engine data and library

add_subdirectory(shaders)
add_subdirectory(dotnet)
add_subdirectory(libsbx)

# Install

install(
  EXPORT libsbxTargets
  NAMESPACE libsbx::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libsbx
)

write_basic_package_version_file(
  libsbxConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

configure_package_config_file(
  ${PROJECT_SOURCE_DIR}/cmake/config/libsbxConfig.cmake.in
  ${PROJECT_BINARY_DIR}/libsbxConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libsbx
)

install(
  FILES
    ${PROJECT_BINARY_DIR}/libsbxConfig.cmake
    ${PROJECT_BINARY_DIR}/libsbxConfigVersion.cmake
  DESTINATION
    ${CMAKE_INSTALL_LIBDIR}/cmake/libsbx
)

install(
  DIRECTORY ${PROJECT_SOURCE_DIR}/cmake/modules/
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libsbx/modules
  FILES_MATCHING PATTERN "Find*.cmake"
)

install(CODE "
  if(NOT EXISTS \"${SBX_DATA_OUT_DIR}/manifest.txt\")
    message(FATAL_ERROR \"Engine data not staged. Run 'cmake --build' before 'cmake --install'.\")
  endif()
")

install(
  FILES ${SBX_DATA_MANIFEST}
  DESTINATION ${CMAKE_INSTALL_DATADIR}/libsbx
)

install(
  FILES $<TARGET_FILE:slang::slang>
  DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Demo

if(SBX_BUILD_RUNTIME AND EXISTS "${PROJECT_SOURCE_DIR}/runtime")
  add_subdirectory(runtime)
endif()

if (SBX_BUILD_EDITOR AND EXISTS "${PROJECT_SOURCE_DIR}/editor")
  add_subdirectory(editor)
endif()

if (SBX_BUILD_LAUNCHER AND EXISTS "${PROJECT_SOURCE_DIR}/launcher")
  add_subdirectory(launcher)
endif()

# Tests

if(SBX_BUILD_TESTS AND EXISTS "${PROJECT_SOURCE_DIR}/tests")
  enable_testing()
  add_subdirectory(tests)
endif()
