# Stages a runtime template (cmake -P): the runtime executable, its non-system libraries, the engine data without Roslyn, the bundled .NET runtime and the license notices.
# The editor's build step copies a template into a game folder, so a game builds for any platform whose template is present without a compiler.
#
# Inputs (-D): RUNTIME_FILE, DATA_DIR (staged engine data), TEMPLATE_DIR, DOTNET_ROOT, DOTNET_MAJOR, SOURCE_DIR (libsbx), SEARCH_DIRECTORIES (where non-system DLLs live, for Windows).

cmake_minimum_required(VERSION 3.25)

# Normalize the dependency paths before the exclude regexes see them, so system32 DLLs match whatever slashes Windows reports.
if(POLICY CMP0207)
  cmake_policy(SET CMP0207 NEW)
endif()

foreach(input IN ITEMS RUNTIME_FILE DATA_DIR TEMPLATE_DIR DOTNET_ROOT DOTNET_MAJOR SOURCE_DIR)
  if(NOT DEFINED ${input})
    message(FATAL_ERROR "StageRuntimeTemplate.cmake: ${input} is not set")
  endif()
endforeach()

file(REMOVE_RECURSE "${TEMPLATE_DIR}")
file(MAKE_DIRECTORY "${TEMPLATE_DIR}")

# The executable, finding its libraries next to itself instead of where they were at build time.
get_filename_component(runtime_name "${RUNTIME_FILE}" NAME)
file(COPY "${RUNTIME_FILE}" DESTINATION "${TEMPLATE_DIR}")

if(NOT runtime_name MATCHES "\\.exe$")
  file(RPATH_SET FILE "${TEMPLATE_DIR}/${runtime_name}" NEW_RPATH "$ORIGIN")
endif()

# Libraries the OS or the GPU driver provides are never shipped: a game must use the driver's Vulkan loader and the system's C library and windowing.
file(GET_RUNTIME_DEPENDENCIES
  EXECUTABLES "${RUNTIME_FILE}"
  RESOLVED_DEPENDENCIES_VAR resolved
  UNRESOLVED_DEPENDENCIES_VAR unresolved
  DIRECTORIES ${SEARCH_DIRECTORIES}
  PRE_EXCLUDE_REGEXES
    "^api-ms-" "^ext-ms-"
    "^vulkan-1\\.dll$" "^libvulkan\\.so"
    "^libGL" "^libEGL" "^libX" "^libxcb" "^libwayland"
    "^libc\\.so" "^libm\\.so" "^libdl\\.so" "^librt\\.so" "^libpthread\\.so" "^ld-linux"
  POST_EXCLUDE_REGEXES
    "^/lib/" "^/lib64/" "^/usr/lib/" "^/usr/lib64/"
    "[Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32"
)

foreach(library IN LISTS resolved)
  get_filename_component(library_name "${library}" NAME)
  # configure_file follows symlinks, so a soname link becomes the real library under the name the executable asks for.
  configure_file("${library}" "${TEMPLATE_DIR}/${library_name}" COPYONLY)
endforeach()

foreach(library IN LISTS unresolved)
  message(WARNING "StageRuntimeTemplate.cmake: could not resolve '${library}'; the game may not start where it's missing")
endforeach()

# Engine data, without Roslyn (a game never compiles scripts), debug symbols, or shader graph sources the editor generated.
file(COPY "${DATA_DIR}/manifest.txt" DESTINATION "${TEMPLATE_DIR}/engine")
file(COPY "${DATA_DIR}/shaders" DESTINATION "${TEMPLATE_DIR}/engine" PATTERN "generated" EXCLUDE)
file(COPY "${DATA_DIR}/dotnet" DESTINATION "${TEMPLATE_DIR}/engine"
  PATTERN "*.pdb" EXCLUDE
  PATTERN "Microsoft.CodeAnalysis*" EXCLUDE
  PATTERN "Sbx.Compiler*" EXCLUDE
  PATTERN "System.Collections.Immutable.dll" EXCLUDE
  PATTERN "System.Reflection.Metadata.dll" EXCLUDE
  REGEX "/(cs|de|es|fr|it|ja|ko|pl|pt-BR|ru|tr|zh-Hans|zh-Hant)$" EXCLUDE
)

# The .NET runtime the game hosts: the newest hostfxr and the newest shared framework of the major version the managed assemblies target.
file(GLOB fxr_versions LIST_DIRECTORIES true "${DOTNET_ROOT}/host/fxr/*")
file(GLOB framework_versions LIST_DIRECTORIES true "${DOTNET_ROOT}/shared/Microsoft.NETCore.App/${DOTNET_MAJOR}.*")

if(NOT fxr_versions OR NOT framework_versions)
  message(FATAL_ERROR "StageRuntimeTemplate.cmake: no hostfxr or .NET ${DOTNET_MAJOR} runtime under '${DOTNET_ROOT}'; set SBX_DOTNET_ROOT to a .NET install for the target platform")
endif()

list(SORT fxr_versions COMPARE NATURAL ORDER DESCENDING)
list(SORT framework_versions COMPARE NATURAL ORDER DESCENDING)
list(GET fxr_versions 0 fxr)
list(GET framework_versions 0 framework)

file(COPY "${fxr}" DESTINATION "${TEMPLATE_DIR}/dotnet/host/fxr")
file(COPY "${framework}" DESTINATION "${TEMPLATE_DIR}/dotnet/shared/Microsoft.NETCore.App")

# License notices that must ship with the game.
configure_file("${SOURCE_DIR}/LICENSE" "${TEMPLATE_DIR}/licenses/libsbx.txt" COPYONLY)

foreach(notice IN ITEMS LICENSE.txt ThirdPartyNotices.txt)
  if(EXISTS "${DOTNET_ROOT}/${notice}")
    configure_file("${DOTNET_ROOT}/${notice}" "${TEMPLATE_DIR}/licenses/dotnet-${notice}" COPYONLY)
  endif()
endforeach()

if(IS_DIRECTORY "${SOURCE_DIR}/licenses")
  file(COPY "${SOURCE_DIR}/licenses/" DESTINATION "${TEMPLATE_DIR}/licenses")
endif()
