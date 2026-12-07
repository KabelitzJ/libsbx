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
option(BUILD_SHARED_LIBS "Build shared library" OFF)
option(SBX_ENABLE_PROFILING "Enable tracy profiling" ${_SBX_ENABLE_PROFILING_DEFAULT})
option(SBX_TRACK_MEMORY "Track global new/delete allocation statistics" OFF)
option(SBX_PREFER_CPU_DEVICE "Prefer CPU device" OFF)

message(STATUS "SBX_BUILD_RUNTIME: ${SBX_BUILD_RUNTIME}")
message(STATUS "SBX_BUILD_EDITOR: ${SBX_BUILD_EDITOR}")
message(STATUS "SBX_BUILD_LAUNCHER: ${SBX_BUILD_LAUNCHER}")
message(STATUS "SBX_BUILD_TESTS: ${SBX_BUILD_TESTS}")
message(STATUS "BUILD_SHARED_LIBS: ${BUILD_SHARED_LIBS}")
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

file(GLOB_RECURSE SBX_SHADER_FILES CONFIGURE_DEPENDS "${SBX_SHADER_SRC_DIR}/*.slang")

add_custom_command(
  OUTPUT ${SBX_SHADER_OUT_DIR}/.stamp
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${SBX_SHADER_OUT_DIR}
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${SBX_SHADER_SRC_DIR} ${SBX_SHADER_OUT_DIR}
  COMMAND ${CMAKE_COMMAND} -E touch ${SBX_SHADER_OUT_DIR}/.stamp
  DEPENDS ${SBX_SHADER_FILES}
  COMMENT "Staging engine shaders -> ${SBX_SHADER_OUT_DIR}"
  VERBATIM
)

add_custom_target(sbx_stage_shaders ALL DEPENDS ${SBX_SHADER_OUT_DIR}/.stamp)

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

# Configure version header

configure_file("${PROJECT_SOURCE_DIR}/libsbx/version.hpp.in" "${PROJECT_BINARY_DIR}/generated/libsbx/version.hpp" @ONLY)

# Library target

add_library(libsbx)

add_library(libsbx::libsbx ALIAS libsbx)

target_sources(
  libsbx
  PRIVATE
    "${PROJECT_SOURCE_DIR}/libsbx/animation/animation_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/animation/pose_evaluation.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/audio/audio_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_texture.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_font.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_audio.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_mesh.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_material.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_skeletal.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_particle_effect.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_animation_graph.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_shader_graph.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_graph_codegen.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_reflection.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_loader.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_manifest.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_type.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/import_settings.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_residency.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/assets_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/ibl_baker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/particle_effect.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/primitive_meshes.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/async/async_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/async/worker_pool.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_draw_list.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/component_registration.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/layout_resolve.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/text_layout.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/core/core.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/engine.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/project.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/projects_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/user_data_directory.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/ecs/ecs.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/command_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/command_pool.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/fence.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/mip_chain.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/semaphore.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/allocator.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/debug_messenger.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/extensions.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/features.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/instance.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/layers.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/logical_device.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/physical_device.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/query_pool.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/surface.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/swapchain.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/async_shader_compiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/compute_pipeline.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/compute_pipeline_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/graphics_pipeline.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_binary_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_compiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_disk_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/buffer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/image.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/sampler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/bindless_table.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/frame_context.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/graphics_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/profiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/upload_context.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/validate.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/math/color.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/math/math.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/math/matrix_cast.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/math/random.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/math/ray.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/math/uuid.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/memory/memory.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/particles/components.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/particles/particles_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/particles/spawn.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/physics/collision_cache_io.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/convex_hull_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/epa.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/gjk.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/mesh_collision_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/narrowphase.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/bake_arena.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/compact_heightfield.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/contour.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/crowd.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/heightfield.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/local_boundary.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_settings.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_builder.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_query.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/obstacle_avoidance.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/path_corridor.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh_detail.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/proximity_grid.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_debug.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/component_registration.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/quickhull.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/raycast.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/shape_cast.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/solver.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/platform/input.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/platform_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/process.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/directory_watcher.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/window.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/reflection/reflection.cpp"


    "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_pool.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_simulate_pass.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/render/skinning/skin_pass.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/ambient_occlusion_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/bloom_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_world_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/debug_draw_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/depth_pre_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/frustum_cull_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/grid_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/hiz_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/light_culling_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/opaque_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/particle_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/selection_outline_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/skybox_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/tonemap_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/fxaa_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_accumulate_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_resolve_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/compositor.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/presentation_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_graph.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_thread.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/scene_blit_compositor.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/scene_renderer_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/cascade.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/shadow_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/local_shadow_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/probes/cubemap_capture.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_draw_data.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_system.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/backends/v1.92.9-docking/imgui_impl_glfw.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/backends/v1.92.9-docking/imgui_impl_vulkan.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/fonts/embedded_fonts.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/file_dialog.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_tile.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_picker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/animation_parameter_widgets.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/scenes/component_codec.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/components.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_populate.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/prefab_prototype.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene_serializer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/scenes_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/debug_draw.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_audio.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_canvas.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_compute.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_input_camera.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_rendering.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_world.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_resources.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_compiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/assembly.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/attribute.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/detail/type_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/field_info.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/garbage_collection.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/memory.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/method_info.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/object.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/property_info.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/runtime.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/string.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/type.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/signals/signals.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/terrain/terrain_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/utility/base64.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/utility/compression.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/utility/crc32.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/utility/hash.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/utility/stats_registry.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/utility/timer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/utility/utility.cpp"

  PUBLIC
    FILE_SET headers TYPE HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
      "${PROJECT_SOURCE_DIR}/libsbx/audio/audio_module.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_handle.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_loader.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_manifest.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_residency.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/assets_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/environment_map.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/font.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/audio_clip.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/ibl_baker.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/animation/animation_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/animation/pose_evaluation.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/animation_clip.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/animation_event.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/animation_graph.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_graph.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_graph_codegen.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/loadable.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/material.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/mesh.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/particle_effect.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/prefab.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/primitive_meshes.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/scene.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/skeleton.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/texture2d.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/assets/texture2d_array.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_draw_list.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/canvas/component_registration.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/canvas/components.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/canvas/layout_resolve.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/canvas/rect_resolve.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/canvas/text_layout.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/async/async_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/async/job.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/async/work_stealing_deque.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/async/worker_pool.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/containers/compressed_pair.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/containers.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/dense_map.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/dynamic_tree.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/octree.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/ring_buffer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/stable_vector.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/containers/static_vector.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/core/application.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/concepts.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/core.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/delegate.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/engine.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/engine.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/engine_config.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/exit.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/project.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/projects_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/threading_policy.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/core/user_data_directory.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/ecs/component.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/ecs.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/entity.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/entity.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/meta.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/range.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/registry.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/sparse_set.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/sparse_set.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/storage.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/storage.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/view.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/registry_storage_iterator.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/sparse_set_iterator.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/storage_iterator.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/view_iterator.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/alias.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/file_base.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/file_info.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem_base.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/memory_file.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/memory_filesystem.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/native_file.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/native_filesystem.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/filesystem/virtual_filesystem.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/command_buffer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/command_pool.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/fence.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/mip_chain.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/commands/semaphore.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/allocator.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/debug_messenger.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/extensions.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/features.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/instance.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/layers.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/logical_device.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/object_type.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/physical_device.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/query_pool.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/surface.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/devices/swapchain.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/async_shader_compiler.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/graphics_pipeline.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_binary_cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_compiler.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_disk_cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/buffer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/image.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/resource_handle.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/resource_pool.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/resource_registry.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/sampler.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/bindless_table.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/frame_context.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/graphics_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/graphics.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/profiler.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/types.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/upload_context.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/graphics/validate.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/math/algorithm.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/algorithm.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/angle.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/angle.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/color.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/concepts.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/constants.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/frustum.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/math.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix3x3.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix3x3.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix4x4.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix4x4.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix_cast.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/matrix_cast.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/noise.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/plane.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/quaternion.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/quaternion.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/random.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/ray.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/smooth_value.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/traits.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/uuid.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector2.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector2.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector3.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector3.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector4.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/vector4.ipp"
      "${PROJECT_SOURCE_DIR}/libsbx/math/volume.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/memory/aligned_storage.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/memory/bytes.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/memory/cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/memory/concepts.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/memory/iterable_adaptor.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/memory/memory.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/memory/observer_ptr.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/particles/particle.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/particles/components.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/particles/particles_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/particles/spawn.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/physics/character_controller.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/collider.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/collision_cache_io.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/contact.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/convex_hull_cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/epa.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/gjk.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/mesh_collision_cache.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/narrowphase.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/bake_arena.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/compact_heightfield.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/contour.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/crowd.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/heightfield.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/local_boundary.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_agent.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_settings.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_builder.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_query.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/obstacle_avoidance.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/path_corridor.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh_detail.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/proximity_grid.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_debug.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/component_registration.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/terrain/heightmap.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/quickhull.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/raycast.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/rigidbody.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/shapes.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/shape_cast.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/physics/solver.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/platform/events.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/input.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/input_action.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/input_mod.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/key.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/mouse_button.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/platform_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/process.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/platform/window.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/reflection/enum.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/reflection/reflection.hpp"


      "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_data.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_pool.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_simulate_pass.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/render/skinning/skin_pass.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/ambient_occlusion_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/bloom_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_world_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/debug_draw_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/depth_pre_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/frustum_cull_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/hiz_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/light_culling_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/opaque_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/particle_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/skybox_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/tonemap_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_accumulate_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_resolve_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/compositor.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/presentation_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/render_graph.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/render_packet.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/render_pass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/render_thread.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/scene_blit_compositor.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/scene_renderer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/scene_renderer_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui_renderer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_draw_data.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_layer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/fonts/material_design_icons.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_system.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/file_dialog.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_tile.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_picker.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/animation_parameter_widgets.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/scenes/annotations.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/component_codec.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/component_registry.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/components.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_buffer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/post_process.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_populate.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/prefab_prototype.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene_serializer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/scenes_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/debug_draw.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scenes/view.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/internal_call.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting_module.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_compiler.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/assembly.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/attribute.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/core.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/field_info.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/fwd.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/garbage_collection.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/memory.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/message_type.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/method_info.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/object.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/platform.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/property_info.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/runtime.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/string.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/type.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/detail/backend.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/detail/type_cache.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/signals/cleanable.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/connection.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/copy_on_write.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/function_traits.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/object_ptr.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/observer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/signal.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/signals.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/slot.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/slot_state.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/signals/to_weak.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/terrain/heightmap_generator.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/terrain/terrain_chunking.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/terrain/terrain_module.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/units/area.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/dimension.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/length.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/mass.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/quantity.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/time.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/units.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/velocity.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/units/volume.hpp"

      "${PROJECT_SOURCE_DIR}/libsbx/utility/algorithm.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/assert.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/bit.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/cast.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/base64.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/compression.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/concepts.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/crc32.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/exception.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/fast_mod.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/fourcc.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/hashed_string.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/hash.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/iterator.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/lockable.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/logger.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/make_array.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/noncopyable.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/overload.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/profiler.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/static_string.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/stats_registry.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/string_literal.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/target.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/timer.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/type_id.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/type_list.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/type_name.hpp"
      "${PROJECT_SOURCE_DIR}/libsbx/utility/utility.hpp"

  FILE_SET generated TYPE HEADERS
    BASE_DIRS "${PROJECT_BINARY_DIR}/generated"
    FILES
      "${PROJECT_BINARY_DIR}/generated/libsbx/version.hpp"
)

target_include_directories(
  libsbx
  PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/generated>"
    "$<INSTALL_INTERFACE:include>"
)

target_link_libraries(
  libsbx
  PUBLIC
    fmt::fmt
    glfw
    GPUOpen::VulkanMemoryAllocator
    imgui::imgui
    OpenAL::OpenAL
    slang::slang
    spdlog::spdlog
    stb::stb
    Vulkan::Headers
    Vulkan::Vulkan
    yaml-cpp::yaml-cpp
  PRIVATE
    dr_libs::dr_libs
    fastgltf::fastgltf
    imgui-node-editor::imgui-node-editor
    imguizmo::imguizmo
    implot::implot
    lz4::lz4
    meshoptimizer::meshoptimizer
    Nethost::nethost
    zstd::libzstd
)

if(SBX_ENABLE_PROFILING)
  target_link_libraries(libsbx PUBLIC Tracy::TracyClient)
endif()

set_target_properties(libsbx PROPERTIES OUTPUT_NAME sbx)

if(MSVC)
  set_target_properties(libsbx PROPERTIES PREFIX "lib")
endif()

target_compile_definitions(
  libsbx
  PUBLIC
    SBX_PLATFORM_${SBX_PLATFORM}
    SBX_COMPILER_${SBX_COMPILER}
    SBX_BUILD_TYPE_${SBX_BUILD_TYPE}
    $<$<BOOL:${SBX_ENABLE_PROFILING}>:SBX_ENABLE_PROFILING>
    $<$<BOOL:${SBX_TRACK_MEMORY}>:SBX_TRACK_MEMORY>
    $<$<BOOL:${SBX_PREFER_CPU_DEVICE}>:SBX_PREFER_CPU_DEVICE>
)

function(sbx_target_warnings target)
  set(warning_options_gnu_clang
    -Wall
    -Wextra
    -Wpedantic
    -Wcast-align
    -Wconversion
    -Wdouble-promotion
    -Wformat=2
    -Wnon-virtual-dtor
    -Wnull-dereference
    -Wold-style-cast
    -Woverloaded-virtual
    -Wsign-conversion
    -Wunused
  )

  set(warning_options_gnu
    -Wduplicated-branches
    -Wduplicated-cond
    -Wlogical-op
    -Wuseless-cast
    -Winvalid-pch
  )

  set(warning_options_msvc
    /W4
    /permissive-
  )

  target_compile_options(
    ${target}
    PRIVATE
      "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:${warning_options_gnu_clang}>"
      "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:${warning_options_gnu}>"
      "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:${warning_options_msvc}>"
  )
endfunction()

sbx_target_warnings(libsbx)

target_compile_options(libsbx PUBLIC $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-freflection>)

target_precompile_headers(
  libsbx
  PRIVATE
    <algorithm>
    <array>
    <atomic>
    <cmath>
    <concepts>
    <cstddef>
    <cstdint>
    <cstring>
    <filesystem>
    <fstream>
    <functional>
    <limits>
    <memory>
    <mutex>
    <optional>
    <ranges>
    <span>
    <string>
    <string_view>
    <type_traits>
    <unordered_map>
    <utility>
    <variant>
    <vector>
    <vulkan/vulkan.h>
    <yaml-cpp/yaml.h>
)

if(MINGW)
  target_link_options(libsbx PUBLIC -Wl,--disable-dynamicbase,--default-image-base-low)
endif()

add_dependencies(libsbx sbx_stage_shaders)

# Scripting: dotnet assemblies

set(SBX_DOTNET_SRC_DIR ${PROJECT_SOURCE_DIR}/dotnet)
set(SBX_DOTNET_STAMP ${PROJECT_BINARY_DIR}/dotnet.stamp)

file(GLOB_RECURSE SBX_DOTNET_FILES CONFIGURE_DEPENDS "${SBX_DOTNET_SRC_DIR}/*.cs" "${SBX_DOTNET_SRC_DIR}/*.csproj")
list(FILTER SBX_DOTNET_FILES EXCLUDE REGEX "/(bin|obj)/")

set(SBX_DOTNET_PUBLISH_COMMANDS)

foreach(project IN ITEMS Sbx.Managed Sbx.Core Sbx.Compiler)
  list(APPEND SBX_DOTNET_PUBLISH_COMMANDS
    COMMAND ${CMAKE_COMMAND} -E env --unset=CustomAfterMicrosoftCommonTargets --unset=CustomAfterMicrosoftCommonCrossTargetingTargets
      dotnet publish ${SBX_DOTNET_SRC_DIR}/${project}/${project}.csproj
      -c $<CONFIG>
      --self-contained false
      -p:UseAppHost=false
      -o ${SBX_DOTNET_OUT_DIR}
  )
endforeach()

add_custom_command(
  OUTPUT ${SBX_DOTNET_STAMP}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${SBX_DOTNET_OUT_DIR}
  ${SBX_DOTNET_PUBLISH_COMMANDS}
  COMMAND ${CMAKE_COMMAND} -E touch ${SBX_DOTNET_STAMP}
  DEPENDS ${SBX_DOTNET_FILES}
  WORKING_DIRECTORY ${SBX_DOTNET_SRC_DIR}
  COMMENT "Publishing Sbx.Managed, Sbx.Core and Sbx.Compiler assemblies (framework-dependent)"
  VERBATIM
)

add_custom_target(sbx_scripting ALL DEPENDS ${SBX_DOTNET_STAMP})

add_dependencies(libsbx sbx_scripting)

# Install

install(
  TARGETS libsbx
  EXPORT libsbxTargets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  FILE_SET headers DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILE_SET generated DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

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
  DIRECTORY ${SBX_SHADER_SRC_DIR}/
  DESTINATION ${CMAKE_INSTALL_DATADIR}/libsbx/shaders
)

install(
  DIRECTORY ${SBX_DOTNET_OUT_DIR}
  DESTINATION ${CMAKE_INSTALL_DATADIR}/libsbx
  USE_SOURCE_PERMISSIONS
  PATTERN "*.pdb" EXCLUDE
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
