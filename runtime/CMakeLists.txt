project(runtime VERSION 0.1.0 LANGUAGES CXX)

message(STATUS "Configuring ${PROJECT_NAME}...")

add_executable(${PROJECT_NAME})

target_sources(
  ${PROJECT_NAME}
  PRIVATE
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/runtime.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/application.cpp"
    "${PROJECT_SOURCE_DIR}/${PROJECT_NAME}/memory.cpp"
)

target_include_directories(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE libsbx::libsbx)

sbx_target_set_compiler_warnings(${PROJECT_NAME})

# A game runs on machines without our compiler, so the C++ runtime is linked in; the other non-system libraries ship next to it (see cmake/StageRuntimeTemplate.cmake).
if(MINGW)
  target_link_options(${PROJECT_NAME} PRIVATE -static)

  # GCC 16's <stdexcept> defines logic_error's defaulted copy constructor inline, without gnu_inline, while the static libstdc++ also defines it in cow-stdexcept.o; both are the same, so the PE linker may keep either.
  # Remove once libstdc++ marks that constructor gnu_inline.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16)
    target_link_options(${PROJECT_NAME} PRIVATE -Wl,--allow-multiple-definition)
  endif()
elseif(SBX_COMPILER STREQUAL "GNU" OR SBX_COMPILER STREQUAL "CLANG")
  target_link_options(${PROJECT_NAME} PRIVATE -static-libstdc++ -static-libgcc)
endif()

# The runtime template the editor's build step copies, named like the editor's build_pipeline::host_platform(): <os>-<arch>.
string(TOLOWER "${CMAKE_SYSTEM_NAME}" sbx_template_os)
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" sbx_template_arch)

if(sbx_template_arch MATCHES "^(amd64|x64)$")
  set(sbx_template_arch "x86_64")
endif()

set(SBX_RUNTIME_TEMPLATE_DIR "${SBX_DATA_OUT_DIR}/templates/${sbx_template_os}-${sbx_template_arch}")

find_program(SBX_DOTNET_EXECUTABLE dotnet REQUIRED)
file(REAL_PATH "${SBX_DOTNET_EXECUTABLE}" sbx_dotnet_executable)
get_filename_component(sbx_dotnet_default_root "${sbx_dotnet_executable}" DIRECTORY)

set(SBX_DOTNET_ROOT "${sbx_dotnet_default_root}" CACHE PATH "The .NET install whose runtime the runtime template bundles; point it at an extracted runtime for another platform when cross-building")

add_custom_command(
  OUTPUT "${SBX_RUNTIME_TEMPLATE_DIR}.stamp"
  COMMAND ${CMAKE_COMMAND}
    "-DRUNTIME_FILE=$<TARGET_FILE:${PROJECT_NAME}>"
    "-DDATA_DIR=${SBX_DATA_OUT_DIR}"
    "-DTEMPLATE_DIR=${SBX_RUNTIME_TEMPLATE_DIR}"
    "-DDOTNET_ROOT=${SBX_DOTNET_ROOT}"
    "-DDOTNET_MAJOR=9"
    "-DSOURCE_DIR=${libsbx_SOURCE_DIR}"
    "-DSEARCH_DIRECTORIES=$<TARGET_FILE_DIR:slang::slang>$<SEMICOLON>$<TARGET_FILE_DIR:Nethost::nethost>"
    -P "${libsbx_SOURCE_DIR}/cmake/StageRuntimeTemplate.cmake"
  COMMAND ${CMAKE_COMMAND} -E touch "${SBX_RUNTIME_TEMPLATE_DIR}.stamp"
  DEPENDS
    ${PROJECT_NAME}
    "${libsbx_SOURCE_DIR}/cmake/StageRuntimeTemplate.cmake"
    "${SBX_SHADER_OUT_DIR}/.stamp"
    "${libsbx_BINARY_DIR}/dotnet.stamp"
  COMMENT "Staging the ${sbx_template_os}-${sbx_template_arch} runtime template -> ${SBX_RUNTIME_TEMPLATE_DIR}"
  VERBATIM
)

add_custom_target(sbx_runtime_template ALL DEPENDS "${SBX_RUNTIME_TEMPLATE_DIR}.stamp")

# The stamps above belong to custom commands in other directories, which not every generator tracks, so order the targets too.
add_dependencies(sbx_runtime_template sbx_shaders sbx_dotnet)

install(
  DIRECTORY "${SBX_RUNTIME_TEMPLATE_DIR}"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/libsbx/templates"
  USE_SOURCE_PERMISSIONS
)

nethost_copy_runtime(${PROJECT_NAME})

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
