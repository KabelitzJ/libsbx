configure_file("${PROJECT_SOURCE_DIR}/libsbx/core/version.hpp.in" "${PROJECT_BINARY_DIR}/generated/libsbx/core/version.hpp" @ONLY)

add_library(libsbx)

add_library(libsbx::libsbx ALIAS libsbx)

target_sources(
  libsbx
  PRIVATE
    "${PROJECT_SOURCE_DIR}/libsbx/animation/animation_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/animation/pose_evaluation.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_animation_graph.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_audio.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_font.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_material.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_mesh.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_particle_effect.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_shader_graph.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_skeletal.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker_texture.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_loader.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_manifest.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_residency.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_type.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/assets_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/font.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/ibl_baker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/impostor_hull.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/import_settings.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/particle_effect.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/primitive_meshes.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/render_texture.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_graph_codegen.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_reflection.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/async/async_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/async/worker_pool.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/audio/audio_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_draw_list.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/component_registration.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/layout_resolve.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/radial_fill.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/slice_quads.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/text_layout.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/canvas/text_editing.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/core/core.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/engine.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/executable_directory.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/project.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/projects_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/core/user_data_directory.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/ecs/ecs.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/filesystem/pack.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/filesystem/packed_files.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/graphics/bindless_table.cpp"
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
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/frame_context.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/graphics_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/async_shader_compiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/compute_pipeline.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/compute_pipeline_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/graphics_pipeline.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_binary_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_compiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_disk_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/profiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/buffer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/image.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/sampler.cpp"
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
    "${PROJECT_SOURCE_DIR}/libsbx/physics/component_registration.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/convex_hull_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/epa.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/gjk.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/mesh_collision_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/narrowphase.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/bake_arena.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/compact_heightfield.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/contour.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/crowd.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/crowd_push.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/heightfield.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/local_boundary.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_settings.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_filter.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_node_pool.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_tile_cache.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_builder.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_io.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_query.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/obstacle_avoidance.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/path_corridor.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/path_follow.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh_detail.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/proximity_grid.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_debug.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/quickhull.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/raycast.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/shape_cast.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/physics/solver.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/input/action_tracker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/input/input_map.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/input/input_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/platform/directory_watcher.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/input.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/platform_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/process.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/platform/window.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/reflection/reflection.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/render/compositor.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_pool.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_simulate_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/ambient_occlusion_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/atmosphere_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/volumetric_fog_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/bloom_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_world_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/debug_draw_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/depth_pre_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/frustum_cull_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/fxaa_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/screen_composite_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/grid_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/hiz_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/light_culling_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/opaque_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/particle_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/selection_outline_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/skybox_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/tonemap_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_accumulate_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_resolve_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/presentation_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/probes/cubemap_capture.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_graph.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_thread.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/render_view.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/scene_blit_compositor.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/scene_renderer_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/cascade.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/local_shadow_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/shadow_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/skinning/skin_pass.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/backends/v1.92.9-docking/imgui_impl_glfw.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/backends/v1.92.9-docking/imgui_impl_vulkan.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/fonts/embedded_fonts.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_draw_data.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_module.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_system.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/animation_parameter_widgets.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_picker.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_tile.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/file_dialog.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/scenes/component_codec.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/components.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/debug_draw.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_populate.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/prefab_prototype.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene_serializer.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scenes/scenes_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_audio.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_canvas.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_compute.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_input_camera.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_rendering.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop_world.cpp"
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
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_compiler.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_resources.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting.cpp"
    "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/signals/signals.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/terrain/terrain_module.cpp"

    "${PROJECT_SOURCE_DIR}/libsbx/utility/assert.cpp"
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
        "${PROJECT_SOURCE_DIR}/libsbx/animation/animation_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/animation/pose_evaluation.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/assets/animation_clip.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/animation_event.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/animation_graph.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_cooker.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_handle.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_loader.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_manifest.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_residency.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/asset_type.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/assets_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/audio_clip.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/environment_map.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/font.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/ibl_baker.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/impostor_hull.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/import_settings.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/loadable.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/material.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/mesh.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/particle_effect.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/prefab.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/primitive_meshes.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/render_texture.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/scene.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/shader.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_graph.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_graph_codegen.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_property.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/shader_reflection.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/skeleton.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/texture2d.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/assets/texture2d_array.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/async/async_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/async/job.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/async/work_stealing_deque.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/async/worker_pool.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/audio/audio_module.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_draw_list.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/canvas_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/component_registration.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/components.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/layout_resolve.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/rect_resolve.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/radial_fill.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/slice_quads.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/text_layout.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/canvas/text_editing.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/cli/annotations.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/cli/cli.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/cli/parser.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/cli/traits.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/containers/compressed_pair.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/containers.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/dense_map.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/dynamic_tree.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/octree.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/ring_buffer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/stable_vector.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/containers/static_vector.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/core/application.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/command_queue.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/concepts.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/core.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/delegate.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/engine.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/engine.ipp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/engine_config.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/executable_directory.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/exit.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/project.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/projects_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/threading_policy.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/core/user_data_directory.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/ecs/component.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/registry_storage_iterator.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/sparse_set_iterator.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/storage_iterator.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/ecs/detail/view_iterator.hpp"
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

        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/alias.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/file_base.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/file_info.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem_base.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/filesystem_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/memory_file.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/memory_filesystem.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/native_file.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/pack.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/packed_files.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/native_filesystem.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/filesystem/virtual_filesystem.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/graphics/bindless_table.hpp"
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
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/frame_context.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/graphics.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/graphics_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/async_shader_compiler.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/compute_pipeline.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/compute_pipeline_cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/graphics_pipeline.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_binary_cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/pipeline_cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_compiler.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/pipeline/shader_disk_cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/profiler.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/buffer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/image.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/resource_handle.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/resource_pool.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/resource_registry.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/resources/sampler.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/types.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/upload_context.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/graphics/validate.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/math/algorithm.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/math/algorithm.ipp"
        "${PROJECT_SOURCE_DIR}/libsbx/math/angle.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/math/angle.ipp"
        "${PROJECT_SOURCE_DIR}/libsbx/math/bounded.hpp"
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

        "${PROJECT_SOURCE_DIR}/libsbx/memory/aligned_byte_buffer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/aligned_storage.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/alignment.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/buffer_cursor.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/bytes.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/concepts.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/iterable_adaptor.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/memory.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/observer_ptr.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/memory/units.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/particles/components.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/particles/particle.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/particles/particles_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/particles/spawn.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/physics/character_controller.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/collider.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/collision_cache_io.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/component_registration.hpp"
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
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/crowd_push.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/heightfield.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/local_boundary.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_agent.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_settings.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_area.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_area_volume.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_filter.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_geometry.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_node_pool.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_obstacle.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_tile_bake.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/nav_tile_cache.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_io.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_builder.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/navmesh_query.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/obstacle_avoidance.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/path_corridor.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/path_follow.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/poly_mesh_detail.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/nav/proximity_grid.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_debug.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/physics_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/quickhull.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/raycast.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/rigidbody.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/shape_cast.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/shapes.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/solver.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/physics/terrain/heightmap.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/input/action_tracker.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/input/input_map.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/input/input_module.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/platform/directory_watcher.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/events.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/gamepad.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/input.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/key_action.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/input_mod.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/key.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/mouse_button.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/mouse_mode.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/native_window.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/platform_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/process.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/platform/window.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/reflection/annotations.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/reflection/enum.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/reflection/reflection.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/reflection/struct.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/render/compositor.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_data.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_pool.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/particles/particle_simulate_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/ambient_occlusion_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/atmosphere_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/volumetric_fog_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/bloom_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/canvas_world_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/debug_draw_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/depth_pre_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/frustum_cull_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/fxaa_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/screen_composite_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/grid_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/hiz_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/light_culling_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/opaque_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/particle_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/selection_outline_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/skybox_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/tonemap_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_accumulate_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/passes/transparent_resolve_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/presentation_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/probes/cubemap_capture.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/render_graph.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/render_packet.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/render_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/render_thread.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/render_view.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/scene_blit_compositor.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/scene_renderer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/scene_renderer_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/cascade.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/local_shadow_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/shadow/shadow_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/skinning/skin_pass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/backends/v1.92.9-docking/imgui_impl_glfw.h"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/backends/v1.92.9-docking/imgui_impl_vulkan.h"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/fonts/generated/material_design_icons_ttf.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/fonts/generated/roboto_regular_ttf.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/fonts/material_design_icons.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_draw_data.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_layer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/ui_system.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/animation_parameter_widgets.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_picker.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/asset_tile.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui/widgets/file_dialog.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/render/ui_renderer.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/scenes/annotations.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/component_codec.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/component_registry.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/components.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/debug_draw.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_buffer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/instance_populate.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/node.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/post_process.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/prefab_prototype.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/scene_serializer.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/scenes_module.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scenes/view.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/scripting/internal_call.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/interop.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/assembly.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/attribute.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/core.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/detail/backend.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/managed/detail/type_cache.hpp"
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
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_compiler.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/script_resources.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/scripting/scripting_module.hpp"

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
        "${PROJECT_SOURCE_DIR}/libsbx/terrain/terrain_quadtree.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/units/area.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/dimension.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/length.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/mass.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/quantity.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/time.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/units.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/velocity.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/units/volume.hpp"

        "${PROJECT_SOURCE_DIR}/libsbx/utility/title_case.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/algorithm.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/assert.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/base64.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/bit.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/cast.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/compression.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/concepts.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/crc32.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/exception.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/fast_mod.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/fourcc.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/function_ptr.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/hash.hpp"
        "${PROJECT_SOURCE_DIR}/libsbx/utility/hashed_string.hpp"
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
        "${PROJECT_BINARY_DIR}/generated/libsbx/core/version.hpp"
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
    bc7enc_rdo::bc7enc_rdo
    dr_libs::dr_libs
    fastgltf::fastgltf
    implot::implot
    lz4::lz4
    meshoptimizer::meshoptimizer
    Nethost::nethost
    zstd::libzstd
)

if(SBX_ENABLE_PROFILING)
  target_link_libraries(libsbx PUBLIC Tracy::TracyClient)
endif()

# std::stacktrace, which assert.cpp uses to report where a failed assertion was called from, lives in libstdc++exp with GCC.
target_link_libraries(libsbx PRIVATE $<$<CXX_COMPILER_ID:GNU>:stdc++exp>)

target_compile_definitions(
  libsbx
  PUBLIC
    SBX_PLATFORM_${SBX_PLATFORM}
    SBX_COMPILER_${SBX_COMPILER}
    SBX_BUILD_TYPE_${SBX_BUILD_TYPE}
    $<$<BOOL:${SBX_ENABLE_PROFILING}>:SBX_ENABLE_PROFILING>
    $<$<BOOL:${SBX_TRACK_MEMORY}>:SBX_TRACK_MEMORY>
    $<$<BOOL:${SBX_PREFER_CPU_DEVICE}>:SBX_PREFER_CPU_DEVICE>
    $<$<PLATFORM_ID:Windows>:NOMINMAX>
)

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

set_target_properties(libsbx PROPERTIES OUTPUT_NAME sbx)

if(MSVC)
  set_target_properties(libsbx PROPERTIES PREFIX "lib")
endif()

if(MINGW)
  target_link_options(libsbx PUBLIC -Wl,--disable-dynamicbase,--default-image-base-low)
endif()

sbx_target_set_compiler_warnings(libsbx)

add_dependencies(libsbx sbx_shaders sbx_dotnet)

install(
  TARGETS libsbx
  EXPORT libsbxTargets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  FILE_SET headers DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILE_SET generated DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
