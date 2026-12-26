// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/scene_renderer_module.hpp>

#include <libsbx/async/async_module.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <libsbx/utility/logger.hpp>
#include <variant>
#include <tuple>
#include <vector>

#include <libsbx/memory/alignment.hpp>

#include <libsbx/utility/hash.hpp>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/matrix_cast.hpp>
#include <libsbx/math/algorithm.hpp>
#include <libsbx/math/angle.hpp>
#include <libsbx/math/constants.hpp>
#include <libsbx/math/frustum.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>

#include <libsbx/graphics/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>

#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/primitive_meshes.hpp>
#include <libsbx/assets/shader.hpp>
#include <libsbx/assets/shader_graph.hpp>
#include <libsbx/assets/animation_graph.hpp>

#include <libsbx/scenes/scenes_module.hpp>
#include <libsbx/scenes/scene.hpp>
#include <libsbx/scenes/components.hpp>

#include <libsbx/particles/components.hpp>

#include <libsbx/canvas/canvas_module.hpp>

#include <libsbx/render/passes/ambient_occlusion_pass.hpp>
#include <libsbx/render/passes/bloom_pass.hpp>
#include <libsbx/render/passes/frustum_cull_pass.hpp>
#include <libsbx/render/passes/hiz_pass.hpp>
#include <libsbx/render/passes/depth_pre_pass.hpp>
#include <libsbx/render/passes/light_culling_pass.hpp>
#include <libsbx/render/passes/opaque_pass.hpp>
#include <libsbx/render/passes/skybox_pass.hpp>
#include <libsbx/render/passes/grid_pass.hpp>
#include <libsbx/render/passes/debug_draw_pass.hpp>
#include <libsbx/render/passes/tonemap_pass.hpp>
#include <libsbx/render/passes/fxaa_pass.hpp>
#include <libsbx/render/passes/selection_outline_pass.hpp>
#include <libsbx/render/passes/canvas_pass.hpp>
#include <libsbx/render/passes/canvas_world_pass.hpp>
#include <libsbx/render/passes/transparent_accumulate_pass.hpp>
#include <libsbx/render/passes/particle_pass.hpp>
#include <libsbx/render/passes/transparent_resolve_pass.hpp>
#include <libsbx/render/particles/particle_pool.hpp>
#include <libsbx/render/particles/particle_simulate_pass.hpp>
#include <libsbx/render/skinning/skin_pass.hpp>
#include <libsbx/render/shadow/shadow_pass.hpp>
#include <libsbx/render/shadow/local_shadow_pass.hpp>
#include <libsbx/render/shadow/cascade.hpp>
#include <libsbx/render/scene_blit_compositor.hpp>
#include <libsbx/render/passes/canvas_pass.hpp>
#include <libsbx/render/passes/screen_composite_pass.hpp>

namespace sbx::render {

inline constexpr auto skinned_bounds_padding_factor = 0.2f;

// Grows by half again beyond what's needed, so a scene that keeps growing doesn't reallocate every frame.
auto grow_capacity(std::size_t& capacity, std::size_t needed) -> bool {
  if (needed <= capacity) {
    return false;
  }

  capacity = std::max(needed, capacity + capacity / 2u);

  return true;
}

// A fresh packet that takes over the previous one's cleared vector storage, so a steady scene stops reallocating.
auto recycle_packet_storage(render_packet& previous) -> render_packet {
  auto packet = render_packet{};

  const auto recycle = [](auto& target, auto& source) {
    target = std::move(source);
    target.clear();
  };

  recycle(packet.opaque_commands, previous.opaque_commands);
  recycle(packet.transparent_commands, previous.transparent_commands);
  recycle(packet.shadow_caster_commands, previous.shadow_caster_commands);
  recycle(packet.selected_commands, previous.selected_commands);
  recycle(packet.transforms, previous.transforms);
  recycle(packet.lights, previous.lights);
  recycle(packet.local_shadow_views, previous.local_shadow_views);
  recycle(packet.local_shadow_caster_masks, previous.local_shadow_caster_masks);
  recycle(packet.local_shadow_dirty, previous.local_shadow_dirty);
  recycle(packet.particle_billboard_instances, previous.particle_billboard_instances);
  recycle(packet.particle_billboard_commands, previous.particle_billboard_commands);
  recycle(packet.particle_mesh_instances, previous.particle_mesh_instances);
  recycle(packet.particle_mesh_commands, previous.particle_mesh_commands);
  recycle(packet.trail_vertices, previous.trail_vertices);
  recycle(packet.trail_commands, previous.trail_commands);
  recycle(packet.particle_emitters, previous.particle_emitters);
  recycle(packet.joint_matrices, previous.joint_matrices);
  recycle(packet.skin_dispatches, previous.skin_dispatches);
  recycle(packet.debug_draw, previous.debug_draw);
  recycle(packet.canvas, previous.canvas);

  return packet;
}

auto compute_pipeline_id(const assets::material& material) -> std::uint32_t {
  return (material.is_double_sided() ? 1u : 0u) | (material.shading() == assets::shading_model::unlit ? 2u : 0u);
}

// The tangent of half the vertical field of view (60 degrees), and the view height in pixels, that mesh_import_options::impostor_distance and lod_distances are stated for.
inline constexpr auto lod_reference_half_tangent = 0.57735027f;
inline constexpr auto lod_reference_height = 1080.0f;

// The error a level needs to take over at a distance: it covers one pixel there in the reference view.
auto error_at_distance(std::float_t distance, std::float_t radius) -> std::float_t {
  return distance * lod_reference_half_tangent / (radius * lod_reference_height);
}

// Whether an impostor material can be drawn; is_resident(material) doesn't look at the generic slots, which is where the atlases are.
auto is_impostor_resident(const assets::material_handle& material) -> bool {
  if (!material.is_valid()) {
    return false;
  }

  const auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto& textures = material->generic_textures();

  return assets_module.is_resident(material) && assets_module.is_resident(textures[0]) && assets_module.is_resident(textures[1]);
}

// The material a mesh's impostor is drawn with: the given atlases once they are resident, the mesh's own until then, and none while neither is.
auto resolve_impostor(const assets::mesh_handle& mesh, const assets::texture2d_handle& color = {}, const assets::texture2d_handle& normal = {}) -> assets::material_handle {
  if (color.is_valid() || normal.is_valid()) {
    auto material = core::engine::get_module<assets::assets_module>().impostor_material(mesh, color, normal);

    if (is_impostor_resident(material)) {
      return material;
    }
  }

  const auto& material = mesh->impostor_material();

  return is_impostor_resident(material) ? material : assets::material_handle{};
}

// Whether the command's mesh is drawn as an impostor past its last level: a camera-facing billboard stands for one submesh with static vertices.
// The mesh levels stay in charge until the impostor's material is resident, so a loading material never leaves a tree missing.
auto has_impostor(const draw_command& command) -> bool {
  return command.impostor != impostor_role::billboard && command.mesh.is_valid() && command.impostor_material.is_valid() && command.mesh->submeshes().size() == 1u && command.submesh_index == 0u && command.vertex_address_override == 0u;
}

// The command's detail levels: its submesh, then up to max_lod_levels - 1 of the cooked simplifications, coarsest last.
// With an impostor, the levels that would switch at or beyond it drop out and the impostor becomes the cull's last level (see draw_command::cull_lod_count).
auto set_lod_levels(draw_command& command, std::float_t impostor_error_scale = 1.0f) -> void {
  // A billboard command is made from its mesh's command and keeps the levels it was given.
  if (command.impostor == impostor_role::billboard) {
    command.lod_count = 1u;
    return;
  }

  command.lod_count = 1u;
  command.lod_errors = {};
  command.cull_lod_count = 0u;
  command.impostor = impostor_role::none;
  command.impostor_level = 0u;

  if (!command.mesh.is_valid() || command.submesh_index >= command.mesh->submeshes().size()) {
    return;
  }

  const auto& lods = command.mesh->submeshes()[command.submesh_index].lods;
  auto count = std::min(lods.size(), static_cast<std::size_t>(max_lod_levels - 1u));

  const auto radius = std::max(command.local_bounds.diagonal_length() * 0.5f, 0.001f);

  // Every level's error, from its set distance if it has one. The cull stops at the first level it can't accept, so they must never decrease.
  const auto& distances = command.mesh->lod_distances();
  auto errors = std::array<std::float_t, max_lod_levels - 1u>{};

  for (auto level = std::size_t{0u}; level < count; ++level) {
    const auto error = level < distances.size() && distances[level] > 0.0f ? error_at_distance(distances[level], radius) : lods[level].error;
    errors[level] = level > 0u ? std::max(error, errors[level - 1u]) : error;
  }

  // A bias above 1 makes every level look less accurate than it is, so detail is kept longer.
  const auto bias = std::max(command.lod_bias * command.mesh->lod_bias(), 0.01f);

  if (has_impostor(command)) {
    // The error at which this mesh, at one pixel of error, is as far away as the import setting says.
    const auto error = error_at_distance(command.mesh->impostor_distance(), radius);

    // The cull's error array holds four levels and the impostor needs one of them; a level within a hair of the impostor's switch would only be a sliver of distance.
    auto kept = std::size_t{0u};

    while (kept < std::min(lods.size(), std::size_t{3u}) && errors[kept] < error * 0.98f) {
      ++kept;
    }

    count = kept;

    command.lod_errors[kept] = error * bias * impostor_error_scale;
    command.cull_lod_count = static_cast<std::uint32_t>(kept) + 2u;
    command.impostor = impostor_role::mesh;
    command.impostor_level = static_cast<std::uint32_t>(kept) + 1u;
  }

  for (auto level = std::size_t{0u}; level < count; ++level) {
    command.lod_errors[level] = errors[level] * bias;
  }

  command.lod_count = 1u + static_cast<std::uint32_t>(count);
}

// The billboard command of a mesh command with an impostor: its outline (a quad unless the mesh fitted a hull) drawn with the impostor material in the instances the mesh's last level hands over.
// It shares the mesh command's instances, bounds, levels and layer, so both cull the same way.
auto make_billboard(const draw_command& mesh_command, const assets::mesh_handle& quad) -> draw_command {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto& material = mesh_command.impostor_material;

  // The mesh's own outline once it is resident, the full square until then and for meshes without one.
  const auto& hull = mesh_command.mesh->impostor_hull_mesh();
  const auto& shape = hull.is_valid() && assets_module.is_resident(hull) ? hull : quad;

  auto billboard = mesh_command;
  billboard.mesh = shape;
  billboard.submesh_index = 0u;
  billboard.material = material;
  billboard.pipeline_id = compute_pipeline_id(*material);
  billboard.resident = assets_module.is_resident(shape);
  billboard.impostor = impostor_role::billboard;
  billboard.lod_count = 1u;

  return billboard;
}

// Appends the billboard command of every non-instanced command that has an impostor; instanced ones get theirs at extraction, where their culled pool is laid out.
auto append_billboards(std::vector<draw_command>& commands, const assets::mesh_handle& quad, std::float_t impostor_error_scale) -> void {
  const auto count = commands.size();

  for (auto index = std::size_t{0u}; index < count; ++index) {
    set_lod_levels(commands[index], impostor_error_scale);

    if (commands[index].impostor == impostor_role::mesh && !commands[index].instances) {
      auto billboard = make_billboard(commands[index], quad);

      commands.push_back(std::move(billboard));
    }
  }
}

// Lays out one command list's culled output within a cull view: each command's indirect args (one per level), and for non-instanced commands its visible transforms (instance_count per level).
// Returns how many args and transforms the list needs per view.
auto assign_lod_layout(std::vector<draw_command>& commands, std::float_t impostor_error_scale) -> std::pair<std::uint32_t, std::uint32_t> {
  auto args = std::uint32_t{0u};
  auto transforms = std::uint32_t{0u};

  for (auto& command : commands) {
    set_lod_levels(command, impostor_error_scale);

    command.lod_args_offset = args;
    args += command.lod_count;

    if (!command.instances) {
      command.lod_culled_offset = transforms;
      transforms += command.instance_count * command.lod_count;
    }
  }

  return {args, transforms};
}

scene_renderer_module::scene_renderer_module() {
  _ensure_resources();

  _particle_pool_additive = std::make_unique<particle_pool>(particle_pool::create_info{
    .max_particles = 65536u,
    .max_emitter_instances = 64u,
    .name = "Particle Pool Additive"
  });

  _particle_pool_alpha_blend = std::make_unique<particle_pool>(particle_pool::create_info{
    .max_particles = 65536u,
    .max_emitter_instances = 64u,
    .name = "Particle Pool Alpha Blend"
  });

  _sample_count = _requested_sample_count();

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();

  _output_image_index = bindless_table.reserve_sampled_image();

  _output_graph.add_pass<screen_composite_pass>();
  _output_graph.add_pass<canvas_pass>();

  // GPU particles live in render-side pools, not in the scene, so a replaced world would keep showing the old ones.
  core::engine::get_module<scenes::scenes_module>().on_scene_loaded().connect([this](const scenes::scene_loaded_event& event) {
    if (event.mode == scenes::load_scene_mode::single) {
      reset_particles();
    }
  });

  auto& presentation_module = core::engine::get_module<render::presentation_module>();

  presentation_module.set_scene_renderer(this);
  presentation_module.set_compositor(std::make_unique<scene_blit_compositor>());
}

scene_renderer_module::~scene_renderer_module() {
  auto& presentation_module = core::engine::get_module<render::presentation_module>();

  presentation_module.set_scene_renderer(nullptr);

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  // The views' passes and query pools are still referenced by in-flight frames.
  graphics_module.logical_device().wait_idle();

  _frame_views.clear();
  _statistics_view = memory::observer_ptr<render_view>{};
  _inset_view = memory::observer_ptr<render_view>{};
  _retired_views.clear();
  _views.clear();
  _output_graph.clear();

  if (_local_shadow_atlas_preview_view != VK_NULL_HANDLE) {
    vkDestroyImageView(graphics_module.logical_device(), _local_shadow_atlas_preview_view, nullptr);
  }
}

auto scene_renderer_module::prepare() -> void {
  core::engine::get_module<assets::assets_module>().drain_loader_results();

  // The render thread is idle, so the swapchain can't be recreated under this read; it only exists once the first frame began.
  auto& view = core::engine::get_module<scenes::scenes_module>().view();
  const auto& frame_context = core::engine::get_module<graphics::graphics_module>().frame_context();
  const auto swapchain_extent = frame_context.is_initialized() ? frame_context.swapchain().extent() : math::vector2u{0u, 0u};

  view.target_extent = (view.viewport_extent.x() > 0u && view.viewport_extent.y() > 0u) ? view.viewport_extent : swapchain_extent;

  _advance_capture();

  _sync_instance_buffers();

  _work_packet = _build_packet();
  _work_output_extent = view.target_extent;

  _sync_views();

  const auto summarize = [](const std::vector<draw_command>& commands) -> draw_category_stats {
    auto stats = draw_category_stats{};

    stats.draw_calls = static_cast<std::uint32_t>(commands.size());

    for (const auto& command : commands) {
      stats.instance_count += command.instance_count;
    }

    return stats;
  };

  _last_draw_stats.opaque = summarize(_work_packet.opaque_commands);
  _last_draw_stats.transparent = summarize(_work_packet.transparent_commands);
  _last_draw_stats.shadow = summarize(_work_packet.shadow_caster_commands);
}

auto scene_renderer_module::_sync_instance_buffers() -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::sync_instance_buffers");

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  std::erase_if(_instance_buffers_by_data, [](const auto& entry) { return entry.second.expired(); });

  for (auto&& [entity, renderer] : scenes_module.active_scene().query<scenes::instanced_mesh_renderer>().each()) {
    if (!renderer.data || renderer.data->empty()) {
      renderer.instances.reset();
      continue;
    }

    const auto data = std::shared_ptr<const void>{renderer.data};

    if (renderer.instances && renderer.instances->is_built_from(data)) {
      continue;
    }

    // Copies sharing one data vector (prefab instances, duplicates) share one GPU buffer; the address is only a lookup key, the ownership check decides.
    if (auto existing = _instance_buffers_by_data[data.get()].lock(); existing && existing->is_built_from(data)) {
      renderer.instances = std::move(existing);
      continue;
    }

    auto buffer = std::make_shared<const scenes::instance_buffer>(*renderer.data, data);
    _instance_buffers_by_data[data.get()] = buffer;
    renderer.instances = std::move(buffer);
  }

  // Buffers dropped above (and anywhere else) are retired now, with the render thread idle.
  scenes_module.collect_released_instance_buffers();
}

auto scene_renderer_module::set_grid_enabled(bool enabled) -> void {
  _grid_enabled = enabled;
}

auto scene_renderer_module::grid_enabled() const -> bool {
  return _grid_enabled;
}

auto scene_renderer_module::set_wireframe_enabled(bool enabled) -> void {
  _wireframe_enabled = enabled;
}

auto scene_renderer_module::wireframe_enabled() const -> bool {
  return _wireframe_enabled;
}

auto scene_renderer_module::set_selected_nodes(std::span<const math::uuid> ids) -> void {
  _selected_nodes.clear();
  _selected_nodes.insert(ids.begin(), ids.end());
}

auto scene_renderer_module::request_render(const math::uuid& camera) -> void {
  _render_requests.insert(camera);
}

auto scene_renderer_module::per_view_statistics() const -> std::vector<view_statistics> {
  auto result = std::vector<view_statistics>{};

  for (const auto& entry : _frame_views) {
    if (!entry.view) {
      continue;
    }

    result.push_back(view_statistics{
      .camera = entry.key == editor_view_key || entry.key == capture_view_key ? math::uuid::nil() : entry.key,
      .extent = entry.packet.rect.extent,
      .has_target = entry.target.is_valid(),
      .gpu_time_ms = entry.view->total_gpu_time_ms(),
      .pipeline = entry.view->pipeline_stats()
    });
  }

  return result;
}

auto scene_renderer_module::inset_image() const -> graphics::image_handle {
  return _inset_view ? _inset_view->final_image() : graphics::image_handle{};
}

auto scene_renderer_module::set_shadow_cascade_debug_enabled(bool enabled) -> void {
  _shadow_cascade_debug_enabled = enabled;
}

auto scene_renderer_module::shadow_cascade_debug_enabled() const -> bool {
  return _shadow_cascade_debug_enabled;
}

auto scene_renderer_module::reset_particles() -> void {
  _particle_pool_additive->clear();
  _particle_pool_alpha_blend->clear();
}

auto scene_renderer_module::_extract_gpu_particle_emitter(render_packet& packet, const assets::particle_emitter& config, particles::particle_emitter& runtime, const particles::particle_effect& instance, const math::matrix4x4& world, std::uint8_t layer, std::float_t delta_time) -> void {
  if (instance.playback != particles::particle_playback_state::playing) {
    return;
  }

  const auto pool_index = config.blend_mode == assets::emitter_blend_mode::alpha_blend ? particle_pool_alpha_blend : particle_pool_additive;
  auto& pool = pool_index == particle_pool_alpha_blend ? *_particle_pool_alpha_blend : *_particle_pool_additive;

  if (runtime.slot == particles::particle_emitter::invalid_slot) {
    const auto claimed = pool.claim_slot();

    if (!claimed) {
      return;
    }

    runtime.slot = *claimed;
  }

  const auto emitting = instance.loop || instance.elapsed < instance.duration;

  auto particles_to_emit = std::uint32_t{0u};

  if (emitting) {
    runtime.emission_accumulator += config.emission_rate * delta_time;

    while (runtime.emission_accumulator >= 1.0f) {
      runtime.emission_accumulator -= 1.0f;
      ++particles_to_emit;
    }

    if (config.burst_count > 0u && !runtime.burst_fired) {
      particles_to_emit += config.burst_count;
      runtime.burst_fired = true;
    }
  }

  pool.keep_alive(runtime.slot, config.lifetime_max);

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto texture_index = (config.texture.is_valid() && assets_module.is_resident(config.texture)) ? config.texture->index() : particle_texture_index_none;

  auto data = emitter_instance{};
  data.position = math::vector3{world[3]};
  data.emission_rate = config.emission_rate;
  data.velocity_min = config.velocity_min;
  data.lifetime_min = config.lifetime_min;
  data.velocity_max = config.velocity_max;
  data.lifetime_max = config.lifetime_max;
  data.start_color = math::vector4{config.start_color.r(), config.start_color.g(), config.start_color.b(), config.start_color.a()};
  data.end_color = math::vector4{config.end_color.r(), config.end_color.g(), config.end_color.b(), config.end_color.a()};
  data.size_min = config.size_min;
  data.size_max = config.size_max;
  data.gravity = config.gravity;
  data.drag = config.drag;
  data.active = 1u;
  data.particles_to_emit = particles_to_emit;
  data.seed = runtime.slot * 2654435761u; // combined with push.time in emit.slang
  data.shape = static_cast<std::uint32_t>(config.shape);
  data.shape_extents = config.shape_extents;
  data.texture_index = texture_index;
  data.layer = layer;

  packet.particle_emitters.push_back(particle_emitter_snapshot{pool_index, runtime.slot, data});
}

auto scene_renderer_module::_build_packet() -> render_packet {
  SBX_PROFILE_SCOPE("scene_renderer_module::build_packet");

  // prepare() runs while the render thread is idle, so the previous packet's storage is free.
  auto packet = recycle_packet_storage(_work_packet);

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  // Order matters:
  // the camera comes first, since local shadow selection and trail ribbons face it;
  // local shadow views are chosen before the instanced renderers, which reserve culled pool space per cull view;
  // lights follow the shadow selection, whose per-light tile indices they read in the same query order;
  // the cull layout needs every command list complete, so it runs last.
  _extract_views(scene, packet);
  _select_local_shadows(scene, packet);
  _extract_static_meshes(scene, packet);
  _extract_instanced(scene, packet);
  _extract_skinned(scene, packet);
  _extract_lights(scene, packet);
  _gather_decals(packet);
  _gather_fog_volumes(packet);
  _gather_reflection_probes(packet);
  _extract_particles(scene, packet);
  _layout_cull_views(packet);

  // A capture face sees the scene as the game does.
  if (_capture_face) {
    packet.selected_commands.clear();
  }

  return packet;
}

auto apply_environment(scenes::node camera_node, view_packet& view) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  const auto camera = camera_node.is_valid() ? camera_node.try_get_component<scenes::camera>() : memory::observer_ptr<scenes::camera>{};

  if (camera && camera->environment != math::uuid::nil()) {
    auto environment_node = scene.find(camera->environment);

    if (environment_node.is_valid()) {
      if (const auto environment = environment_node.try_get_component<scenes::world_environment>()) {
        view.environment = *environment;
        return;
      }
    }
  }

  for (auto&& [entity, environment] : scene.query<scenes::world_environment>(ecs::exclude<scenes::inactive>).each()) {
    view.environment = environment;
    return;
  }
}

auto scene_renderer_module::_extract_views(scenes::scene& scene, render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::extract_views");

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  const auto& scene_view = scenes_module.view();
  const auto output_extent = scene_view.target_extent;

  // Swapping leaves the sources holding the packet's cleared storage from last frame.
  std::swap(packet.debug_draw, scenes_module.debug_draw());
  std::swap(packet.canvas, core::engine::get_module<canvas::canvas_module>().draw_list());

  _frame_views.clear();

  auto active_camera = scene.has_active_camera() ? scene.active_camera() : scenes::node{};

  if (_capture_face) {
    const auto& job = _capture_jobs.front();

    auto& entry = _frame_views.emplace_back();

    entry.key = capture_view_key;
    entry.packet.camera.view = cubemap_face_view(job.position, *_capture_face);
    entry.packet.camera.position = job.position;
    entry.packet.camera.culling_mask = scenes::layer_mask::everything();
    entry.packet.camera.fov_degrees = 90.0f;
    entry.packet.camera.near_plane = job.near_plane;
    entry.packet.camera.far_plane = job.far_plane;
    entry.packet.camera.is_active = true;
    entry.packet.rect = scenes::pixel_rect{math::vector2u{0u, 0u}, math::vector2u{job.resolution, job.resolution}};

    apply_environment(active_camera, entry.packet);
  } else if (scene_view.camera_override) {
    _extract_texture_views();

    auto& entry = _frame_views.emplace_back();

    entry.key = editor_view_key;
    entry.packet.camera = *scene_view.camera_override;
    entry.packet.rect = scenes::pixel_rect{math::vector2u{0u, 0u}, output_extent};
    entry.packet.draws_overlays = true;

    apply_environment(active_camera, entry.packet);

    // The editor camera still uses the scene camera's post processing, so the viewport looks like the game.
    if (active_camera.is_valid()) {
      entry.packet.camera.post_process = active_camera.get_component<scenes::camera>().post_process;
    }

    auto inset_node = scene.find(scene_view.inset_camera);

    // A camera with a target already has its own view, under the same key, and the inset shows its texture.
    if (inset_node.is_valid() && inset_node.has_component<scenes::camera>() && !inset_node.get_component<scenes::camera>().target.is_valid()) {
      auto& inset = _add_camera_view(inset_node, scenes::pixel_rect{math::vector2u{0u, 0u}, scene_view.inset_extent});

      inset.is_offscreen = true;
    }
  } else {
    _extract_texture_views();

    for (auto camera_node : scenes_module.screen_cameras()) {
      const auto& settings = camera_node.get_component<scenes::camera>();
      auto& entry = _add_camera_view(camera_node, scenes::viewport_pixel_rect(settings.viewport, output_extent));

      entry.packet.draws_overlays = camera_node == active_camera;
    }
  }

  // Before the swapchain exists the screen has no size yet, and a view can't have zero-sized targets.
  std::erase_if(_frame_views, [](const frame_view& entry) { return entry.packet.rect.extent.x() == 0u || entry.packet.rect.extent.y() == 0u; });

  if (!_frame_views.empty()) {
    _frame_views.front().packet.is_primary = true;
  }

  packet.delta_time = scenes_module.simulation_delta_time().value();
  packet.time = scenes_module.simulation_time().value();
}

auto scene_renderer_module::_add_camera_view(scenes::node camera_node, const scenes::pixel_rect& rect) -> frame_view& {
  const auto& settings = camera_node.get_component<scenes::camera>();
  const auto& world = camera_node.get_component<scenes::world_transform>();
  const auto& id = camera_node.id();

  auto& entry = _frame_views.emplace_back();

  entry.key = id;
  entry.packet.camera = scenes::make_camera_data(settings, world.matrix, world.inverse);
  entry.packet.rect = rect;
  entry.packet.camera_key = scenes::camera_key(id);

  apply_environment(camera_node, entry.packet);

  return entry;
}

auto scene_renderer_module::_extract_texture_views() -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();

  for (auto camera_node : scenes_module.texture_cameras()) {
    const auto& settings = camera_node.get_component<scenes::camera>();
    const auto& id = camera_node.id();

    if (settings.render_mode == scenes::camera_render_mode::on_demand && !_render_requests.contains(id)) {
      continue;
    }

    const auto image = assets_module.image_handle_for(settings.target);

    if (!image.is_valid()) {
      continue;
    }

    const auto& extent = registry.get<graphics::image>(image).extent();

    auto& entry = _add_camera_view(camera_node, scenes::pixel_rect{math::vector2u{0u, 0u}, math::vector2u{extent.x(), extent.y()}});

    entry.target = image;
    entry.is_offscreen = true;
  }

  _render_requests.clear();
}

auto scene_renderer_module::_record_target_copy(graphics::command_buffer& command_buffer, graphics::image_handle source, graphics::image_handle target) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();

  auto& source_image = registry.get<graphics::image>(source);
  auto& target_image = registry.get<graphics::image>(target);

  // Earlier views may have sampled the target this frame, so its transition waits for them.
  auto to_source = graphics::command_buffer::image_transition_data{};
  to_source.image = source_image;
  to_source.src_stage_mask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  to_source.src_access_mask = VK_ACCESS_2_NONE;
  to_source.dst_stage_mask = VK_PIPELINE_STAGE_2_BLIT_BIT;
  to_source.dst_access_mask = VK_ACCESS_2_TRANSFER_READ_BIT;
  to_source.old_layout = graphics::image_layout::shader_read_only_optimal;
  to_source.new_layout = graphics::image_layout::transfer_source_optimal;
  to_source.aspect_mask = source_image.aspect();
  to_source.layer_count = 1u;
  command_buffer.transition_image_layout(to_source);

  auto to_target = to_source;
  to_target.image = target_image;
  to_target.dst_access_mask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  to_target.new_layout = graphics::image_layout::transfer_destination_optimal;
  to_target.aspect_mask = target_image.aspect();
  command_buffer.transition_image_layout(to_target);

  const auto& source_extent = source_image.extent();
  const auto& target_extent = target_image.extent();

  auto blit = VkImageBlit{};
  blit.srcSubresource = VkImageSubresourceLayers{source_image.aspect(), 0u, 0u, 1u};
  blit.srcOffsets[1] = VkOffset3D{static_cast<std::int32_t>(source_extent.x()), static_cast<std::int32_t>(source_extent.y()), 1};
  blit.dstSubresource = VkImageSubresourceLayers{target_image.aspect(), 0u, 0u, 1u};
  blit.dstOffsets[1] = VkOffset3D{static_cast<std::int32_t>(target_extent.x()), static_cast<std::int32_t>(target_extent.y()), 1};

  vkCmdBlitImage(command_buffer.handle(), source_image.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target_image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &blit, VK_FILTER_LINEAR);

  auto source_to_read = to_source;
  source_to_read.src_stage_mask = VK_PIPELINE_STAGE_2_BLIT_BIT;
  source_to_read.src_access_mask = VK_ACCESS_2_NONE;
  source_to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  source_to_read.dst_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  source_to_read.old_layout = graphics::image_layout::transfer_source_optimal;
  source_to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  command_buffer.transition_image_layout(source_to_read);

  auto target_to_read = to_target;
  target_to_read.src_stage_mask = VK_PIPELINE_STAGE_2_BLIT_BIT;
  target_to_read.src_access_mask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  target_to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  target_to_read.dst_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  target_to_read.old_layout = graphics::image_layout::transfer_destination_optimal;
  target_to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  command_buffer.transition_image_layout(target_to_read);
}

auto scene_renderer_module::_make_view() -> std::unique_ptr<render_view> {
  return std::make_unique<render_view>(view_shared_resources{
    .local_shadow_atlas = _local_shadow_atlas_image,
    .skin_scratch_buffer = _skin_scratch_buffer,
    .particle_pool_additive = memory::make_observer(*_particle_pool_additive),
    .particle_pool_alpha_blend = memory::make_observer(*_particle_pool_alpha_blend)
  }, _sample_count);
}

auto scene_renderer_module::_sync_views() -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::sync_views");

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto& frame_context = graphics_module.frame_context();

  const auto completed_value = frame_context.timeline_value();

  std::erase_if(_retired_views, [completed_value](const auto& entry) { return entry.first <= completed_value; });

  // A view retired now was last recorded before this frame, so it is unused once the device finishes this frame.
  const auto retire_value = frame_context.frame_index();

  for (auto entry = _views.begin(); entry != _views.end();) {
    const auto& key = entry->first;

    const auto is_drawn = std::ranges::any_of(_frame_views, [&key](const frame_view& view) { return view.key == key; });

    if (is_drawn) {
      ++entry;
      continue;
    }

    _retired_views.emplace_back(retire_value, std::move(entry->second));
    entry = _views.erase(entry);
  }

  _statistics_view = memory::observer_ptr<render_view>{};
  _inset_view = memory::observer_ptr<render_view>{};

  for (auto& entry : _frame_views) {
    auto& slot = _views[entry.key];

    if (!slot) {
      slot = _make_view();
    }

    entry.view = memory::make_observer(*slot);

    if (entry.packet.draws_overlays || entry.key == capture_view_key) {
      _statistics_view = entry.view;
    }

    if (entry.is_offscreen && !entry.target.is_valid()) {
      _inset_view = entry.view;
    }
  }

  if (!_statistics_view && !_frame_views.empty()) {
    _statistics_view = _frame_views.front().view;
  }
}

auto scene_renderer_module::_is_selected(scenes::scene& scene, ecs::entity entity) const -> bool {
  if (_selected_nodes.empty()) {
    return false;
  }

  for (auto current = entity; current != ecs::null_entity;) {
    auto node = scene.node_of(current);

    // The scene root has a relationship but no id.
    const auto id = node.try_get_component<scenes::id>();

    if (!id) {
      return false;
    }

    if (_selected_nodes.contains(*id)) {
      return true;
    }

    current = node.get_component<scenes::relationship>().parent;
  }

  return false;
}

auto scene_renderer_module::_extract_static_meshes(scenes::scene& scene, render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::extract_static_meshes");

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  std::erase_if(_opaque_buckets, [](const auto& entry) { return entry.second.transforms.empty(); });

  for (auto& [key, bucket] : _opaque_buckets) {
    bucket.transforms.clear();
  }

  _transparent_entries.clear();
  _selected_entries.clear();

  for (const auto [entity, world, renderer, node_layer] : scene.query<scenes::world_transform, scenes::mesh_renderer, scenes::layer>(ecs::exclude<scenes::skeleton_pose, scenes::inactive>).each()) {
    if (!renderer.mesh.is_valid()) {
      continue;
    }

    if (renderer.mesh.is_loaded() && renderer.mesh->skeleton().is_valid()) {
      scene.node_of(entity).get_or_add_component<scenes::skeleton_pose>().skeleton = renderer.mesh->skeleton();
      continue;
    }

    const auto& submeshes = renderer.mesh->submeshes();

    const auto instance = transform_data{world.matrix, math::matrix4x4::transposed(world.inverse)};
    const auto selected = _is_selected(scene, entity);

    for (auto index = std::uint32_t{0u}; index < submeshes.size(); ++index) {
      if (index >= renderer.materials.size()) {
        continue;
      }

      const auto& material = renderer.materials[index];

      if (!material.is_valid()) {
        continue;
      }

      if (selected) {
        _selected_entries.push_back(transparent_entry{renderer.mesh, index, material, compute_pipeline_id(*material), instance, node_layer.index});
      }

      if (renderer.material_overlay.is_valid()) {
        _transparent_entries.push_back(transparent_entry{renderer.mesh, index, renderer.material_overlay, compute_pipeline_id(*renderer.material_overlay), instance, node_layer.index});
      }

      if (material->alpha() == assets::alpha_mode::blend) {
        _transparent_entries.push_back(transparent_entry{renderer.mesh, index, material, compute_pipeline_id(*material), instance, node_layer.index});
      } else {
        auto& bucket = _opaque_buckets[mesh_key{renderer.mesh->id(), index, material->id(), renderer.lod_bias, node_layer.index}];

        // Refreshed once per bucket: its instances share mesh, material, LOD bias and layer, and a reused bucket may hold last frame's handles.
        if (bucket.transforms.empty()) {
          bucket.mesh = renderer.mesh;
          bucket.submesh_index = index;
          bucket.material = material;
          bucket.pipeline_id = compute_pipeline_id(*material);
          bucket.lod_bias = renderer.lod_bias;
          bucket.layer = node_layer.index;
        }

        bucket.transforms.push_back(instance);
      }
    }
  }

  _ordered_opaque_buckets.clear();

  for (const auto& [key, bucket] : _opaque_buckets) {
    if (!bucket.transforms.empty()) {
      _ordered_opaque_buckets.emplace_back(key, &bucket);
    }
  }

  std::ranges::sort(_ordered_opaque_buckets, [](const mesh_key& lhs, const mesh_key& rhs) { return lhs < rhs; }, &std::pair<mesh_key, const draw_bucket*>::first);

  packet.opaque_commands.reserve(_ordered_opaque_buckets.size());
  packet.shadow_caster_commands.reserve(_ordered_opaque_buckets.size());

  for (const auto& [key, bucket_pointer] : _ordered_opaque_buckets) {
    const auto& bucket = *bucket_pointer;

    auto command = draw_command{};
    command.mesh = bucket.mesh;
    command.submesh_index = bucket.submesh_index;
    command.material = bucket.material;
    command.instance_count = static_cast<std::uint32_t>(bucket.transforms.size());
    command.transform_offset = static_cast<std::uint32_t>(packet.transforms.size());
    command.pipeline_id = bucket.pipeline_id;
    command.resident = assets_module.is_resident(bucket.mesh) && assets_module.is_resident(bucket.material);
    command.local_bounds = bucket.mesh->submeshes()[bucket.submesh_index].bounds;
    command.lod_bias = bucket.lod_bias;
    command.impostor_material = resolve_impostor(bucket.mesh);
    command.layer = bucket.layer;

    packet.transforms.insert(packet.transforms.end(), bucket.transforms.begin(), bucket.transforms.end());

    if (bucket.material->casts_shadow()) {
      packet.shadow_caster_commands.push_back(command);
    }

    packet.opaque_commands.push_back(std::move(command));
  }

  packet.transparent_commands.reserve(_transparent_entries.size());

  for (const auto& entry : _transparent_entries) {
    auto command = draw_command{};
    command.mesh = entry.mesh;
    command.submesh_index = entry.submesh_index;
    command.material = entry.material;
    command.instance_count = 1u;
    command.transform_offset = static_cast<std::uint32_t>(packet.transforms.size());
    command.pipeline_id = entry.pipeline_id;
    command.resident = assets_module.is_resident(entry.mesh) && assets_module.is_resident(entry.material);
    command.layer = entry.layer;

    packet.transforms.push_back(entry.transform);
    packet.transparent_commands.push_back(std::move(command));
  }

  // Unbatched: opaque buckets merge selected and unselected instances, so selected ones get their own draws.
  packet.selected_commands.reserve(_selected_entries.size());

  for (const auto& entry : _selected_entries) {
    auto command = draw_command{};
    command.mesh = entry.mesh;
    command.submesh_index = entry.submesh_index;
    command.material = entry.material;
    command.instance_count = 1u;
    command.transform_offset = static_cast<std::uint32_t>(packet.transforms.size());
    command.pipeline_id = entry.pipeline_id;
    command.resident = assets_module.is_resident(entry.mesh) && assets_module.is_resident(entry.material);
    command.layer = entry.layer;

    packet.transforms.push_back(entry.transform);
    packet.selected_commands.push_back(std::move(command));
  }
}

auto scene_renderer_module::_extract_instanced(scenes::scene& scene, render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::extract_instanced");

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  // One command per submesh, reserving culled pool space per cull view.
  auto instanced_culled = std::uint32_t{0u};

  for (const auto [entity, world, renderer, node_layer] : scene.query<scenes::world_transform, scenes::instanced_mesh_renderer, scenes::layer>(ecs::exclude<scenes::inactive>).each()) {
    if (!renderer.mesh.is_valid() || !renderer.instances || renderer.instances->count() == 0u) {
      continue;
    }

    const auto count = renderer.instances->count();
    const auto& submeshes = renderer.mesh->submeshes();
    const auto mesh_resident = assets_module.is_resident(renderer.mesh);
    const auto impostor_material = resolve_impostor(renderer.mesh, renderer.impostor_color, renderer.impostor_normal);

    const auto node_index = static_cast<std::uint32_t>(packet.transforms.size());
    packet.transforms.push_back(transform_data{world.matrix, math::matrix4x4::transposed(world.inverse)});

    for (auto index = std::uint32_t{0u}; index < submeshes.size(); ++index) {
      // The override, else the submesh's own material, like mesh_renderer.
      const auto& material = renderer.material.is_valid() ? renderer.material : submeshes[index].material;

      if (!material.is_valid()) {
        continue;
      }

      if (material->alpha() == assets::alpha_mode::blend) {
        static auto warned = false;

        if (!std::exchange(warned, true)) {
          utility::logger<"render">::warn("instanced_mesh_renderer: blended materials aren't supported, skipping");
        }

        continue;
      }

      const auto casts_shadow = material->casts_shadow();
      const auto views = casts_shadow ? cull_view_count(packet) : 1u;

      auto command = draw_command{};
      command.mesh = renderer.mesh;
      command.submesh_index = index;
      command.material = material;
      command.instance_count = count;
      command.transform_offset = node_index;
      command.pipeline_id = compute_pipeline_id(*material);
      command.resident = mesh_resident && assets_module.is_resident(material);
      command.local_bounds = submeshes[index].bounds;
      command.instances = renderer.instances;
      command.culled_offset = instanced_culled;
      command.lod_bias = renderer.lod_bias;
      command.impostor_material = impostor_material;
      command.layer = node_layer.index;

      // One block per cull view and detail level, plus the late camera view's.
      set_lod_levels(command);
      command.instanced_view_blocks = views + 1u;
      instanced_culled += count * command.instanced_view_blocks * command.lod_count;

      // The billboard draws the instances the mesh's last level hands over, from a pool block of its own.
      auto billboard = std::optional<draw_command>{};

      if (command.impostor == impostor_role::mesh) {
        _ensure_impostor_quad();

        billboard = make_billboard(command, _impostor_quad);
        billboard->culled_offset = instanced_culled;
        instanced_culled += count * billboard->instanced_view_blocks * billboard->lod_count;
      }

      if (casts_shadow) {
        packet.shadow_caster_commands.push_back(command);

        if (billboard) {
          packet.shadow_caster_commands.push_back(*billboard);
        }
      }

      packet.opaque_commands.push_back(std::move(command));

      if (billboard) {
        packet.opaque_commands.push_back(std::move(*billboard));
      }
    }
  }

  packet.instanced_culled_count = instanced_culled;
}

auto scene_renderer_module::_extract_skinned(scenes::scene& scene, render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::extract_skinned");

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto skin_scratch_cursor = std::uint32_t{0u};

  const auto is_skinnable = [](const scenes::mesh_renderer& renderer, const scenes::skeleton_pose& pose) {
    return !pose.unseen && renderer.mesh.is_valid() && pose.skeleton.is_valid() && pose.skinning_matrices.size() == pose.skeleton->joints().size() && renderer.mesh->vertex_count() != 0u && renderer.mesh->has_skin_data();
  };

  auto required_joints = std::size_t{0u};
  auto required_vertices = std::size_t{0u};

  for (const auto [entity, renderer, pose] : scene.query<scenes::mesh_renderer, scenes::skeleton_pose>(ecs::exclude<scenes::inactive>).each()) {
    if (is_skinnable(renderer, pose)) {
      required_joints += pose.skinning_matrices.size();
      required_vertices += renderer.mesh->vertex_count();
    }
  }

  // The buffers grow here rather than in record(), because the draw commands below carry final scratch addresses.
  // The render thread is idle during prepare().
  if (grow_capacity(_joint_palette_slot_capacity, required_joints)) {
    create_slotted_buffer(_joint_palette_buffer, _joint_palette_addresses, sizeof(math::matrix4x4), _joint_palette_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Skin Joint Palette");
  }

  if (grow_capacity(_skin_scratch_slot_capacity, required_vertices)) {
    create_slotted_buffer(_skin_scratch_buffer, _skin_scratch_addresses, sizeof(assets::vertex), _skin_scratch_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::device_local, "Skin Scratch Vertices");

    for (auto& [key, view] : _views) {
      view->set_skin_scratch_buffer(_skin_scratch_buffer);
    }
  }

  // prepare() runs before this packet's frame begins, so this is the frame_index record() will see.
  const auto& frame_context = core::engine::get_module<graphics::graphics_module>().frame_context();
  const auto skin_scratch_address = _skin_scratch_addresses[utility::fast_mod(frame_context.frame_index(), graphics::swapchain::max_frames_in_flight)];

  // animation_module posed these in post_update; a pose added since (a mesh just assigned) has no matrices until next frame.
  for (const auto [entity, world, renderer, pose, node_layer] : scene.query<scenes::world_transform, scenes::mesh_renderer, scenes::skeleton_pose, scenes::layer>(ecs::exclude<scenes::inactive>).each()) {
    if (!is_skinnable(renderer, pose)) {
      continue;
    }

    const auto instance_vertex_count = renderer.mesh->vertex_count();
    const auto joint_offset = static_cast<std::uint32_t>(packet.joint_matrices.size());

    packet.joint_matrices.insert(packet.joint_matrices.end(), pose.skinning_matrices.begin(), pose.skinning_matrices.end());

    const auto output_vertex_address = skin_scratch_address + static_cast<graphics::buffer::address_type>(skin_scratch_cursor) * sizeof(assets::vertex);

    packet.skin_dispatches.push_back(skin_dispatch{
      renderer.mesh->vertex_address(),
      renderer.mesh->skin_vertex_address(),
      output_vertex_address,
      joint_offset,
      instance_vertex_count
    });

    skin_scratch_cursor += instance_vertex_count;

    const auto& submeshes = renderer.mesh->submeshes();
    const auto selected = _is_selected(scene, entity);

    // Every submesh of the instance draws with the same transform.
    const auto transform_offset = static_cast<std::uint32_t>(packet.transforms.size());
    packet.transforms.push_back(transform_data{world.matrix, math::matrix4x4::transposed(world.inverse)});

    for (auto index = std::uint32_t{0u}; index < submeshes.size(); ++index) {
      if (index >= renderer.materials.size()) {
        continue;
      }

      const auto& material = renderer.materials[index];

      if (!material.is_valid()) {
        continue;
      }

      auto command = draw_command{};
      command.mesh = renderer.mesh;
      command.submesh_index = index;
      command.material = material;
      command.instance_count = 1u;
      command.transform_offset = transform_offset;
      command.pipeline_id = compute_pipeline_id(*material);
      command.vertex_address_override = output_vertex_address;
      command.resident = assets_module.is_resident(renderer.mesh) && assets_module.is_resident(material);
      command.local_bounds = submeshes[index].bounds.inflated(skinned_bounds_padding_factor);
      command.lod_bias = renderer.lod_bias;
      command.layer = node_layer.index;

      // Already single-instance with its own transform, so the outline can share it.
      if (selected) {
        packet.selected_commands.push_back(command);
      }

      if (renderer.material_overlay.is_valid()) {
        auto overlay = command;
        overlay.material = renderer.material_overlay;
        overlay.pipeline_id = compute_pipeline_id(*renderer.material_overlay);
        overlay.resident = command.resident && assets_module.is_resident(renderer.material_overlay);

        packet.transparent_commands.push_back(std::move(overlay));
      }

      if (material->alpha() == assets::alpha_mode::blend) {
        packet.transparent_commands.push_back(command);
      } else {
        if (material->casts_shadow()) {
          packet.shadow_caster_commands.push_back(command);
        }

        packet.opaque_commands.push_back(command);
      }
    }
  }
}

auto scene_renderer_module::_extract_lights(scenes::scene& scene, render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::extract_lights");

  auto directional_lights = std::vector<light_data>{};
  auto shadow_caster_found = false;
  auto shadow_caster_index = std::size_t{0u};

  for (auto&& [entity, transform, light] : scene.query<scenes::world_transform, scenes::directional_light>(ecs::exclude<scenes::inactive>).each()) {
    const auto& matrix = transform.matrix;

    auto data = light_data{};
    data.type = light_type::directional;
    data.color = math::vector4{light.color.r(), light.color.g(), light.color.b(), light.intensity};
    data.direction = math::vector4{math::vector3::normalized(math::vector3{-matrix[2].x(), -matrix[2].y(), -matrix[2].z()}), 0.0f};

    if (!shadow_caster_found && light.casts_shadows) {
      shadow_caster_found = true;
      shadow_caster_index = directional_lights.size();
      packet.has_shadow_caster = true;
      packet.shadow_distance = light.shadow_distance;
      packet.shadow_depth_bias = light.shadow_depth_bias;
      packet.shadow_normal_bias = light.shadow_normal_bias;
      packet.shadow_angular_diameter = light.shadow_angular_diameter;
      packet.contact_shadow_length = light.contact_shadow_length;
    }

    directional_lights.push_back(data);
  }

  if (shadow_caster_found && shadow_caster_index != 0u) {
    std::swap(directional_lights.front(), directional_lights[shadow_caster_index]);
  }

  packet.lights.insert(packet.lights.end(), directional_lights.begin(), directional_lights.end());

  packet.directional_light_count = static_cast<std::uint32_t>(packet.lights.size());

  // The exact query _select_local_shadows runs, so the iteration order matches _point_shadow_indices.
  auto point_index = std::size_t{0u};

  for (auto&& [entity, transform, light, id] : scene.query<scenes::world_transform, scenes::point_light, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    const auto& matrix = transform.matrix;
    auto& out = packet.lights.emplace_back();

    out.shadow_index = point_index < _point_shadow_indices.size() ? _point_shadow_indices[point_index] : 0xFFFFFFFFu;
    ++point_index;

    out.type = light_type::point;
    out.color = math::vector4{light.color.r(), light.color.g(), light.color.b(), light.intensity};
    out.position = math::vector4{matrix[3].x(), matrix[3].y(), matrix[3].z(), light.range};
  }

  // The exact query _select_local_shadows runs, so the iteration order matches _spot_shadow_indices.
  auto spot_index = std::size_t{0u};

  for (auto&& [entity, transform, light, id] : scene.query<scenes::world_transform, scenes::spot_light, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    const auto& matrix = transform.matrix;
    auto& out = packet.lights.emplace_back();

    out.shadow_index = spot_index < _spot_shadow_indices.size() ? _spot_shadow_indices[spot_index] : 0xFFFFFFFFu;
    ++spot_index;

    out.type = light_type::spot;
    out.color = math::vector4{light.color.r(), light.color.g(), light.color.b(), light.intensity};
    out.position = math::vector4{math::vector3{matrix[3]}, light.range};
    out.direction = math::vector4{math::vector3::normalized(math::vector3{-matrix[2].x(), -matrix[2].y(), -matrix[2].z()}), 0.0f};
    out.inner_cos = std::cos(light.inner_angle);
    out.outer_cos = std::cos(light.outer_angle);
  }
}

auto scene_renderer_module::_extract_particles(scenes::scene& scene, render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::extract_particles");

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  // Members reused across frames like _opaque_buckets: buckets left empty by the previous build are pruned, the rest keep their storage.
  std::erase_if(_billboard_buckets, [](const auto& entry) { return entry.second.empty(); });
  std::erase_if(_particle_mesh_buckets, [](const auto& entry) { return entry.second.instances.empty(); });
  std::erase_if(_trail_buckets, [](const auto& entry) { return entry.second.empty(); });

  for (auto& [key, instances] : _billboard_buckets) {
    instances.clear();
  }

  for (auto& [key, bucket] : _particle_mesh_buckets) {
    bucket.instances.clear();
  }

  for (auto& [key, vertices] : _trail_buckets) {
    vertices.clear();
  }

  for (auto&& [entity, world, instance, node_layer] : scene.query<scenes::world_transform, particles::particle_effect, scenes::layer>(ecs::exclude<scenes::inactive>).each()) {
    if (!instance.effect.is_valid()) {
      continue;
    }

    const auto& configs = instance.effect->emitters();
    const auto emitter_count = std::min(configs.size(), instance.emitters.size());

    for (auto index = std::size_t{0u}; index < emitter_count; ++index) {
      const auto& config = configs[index];

      if (config.simulation_mode == assets::particle_simulation_mode::gpu) {
        _extract_gpu_particle_emitter(packet, config, instance.emitters[index], instance, world.matrix, node_layer.index, packet.delta_time);
        continue;
      }

      const auto& runtime = instance.emitters[index];

      if (config.trail.enabled && !runtime.trails.empty()) {
        auto& bucket = _trail_buckets[trail_key{config.blend_mode, node_layer.index}];

        for (const auto& trail : runtime.trails) {
          const auto point_count = trail.points.size();

          if (point_count < 2u) {
            continue;
          }

          auto left = std::array<trail_vertex, assets::trail_max_points>{};
          auto right = std::array<trail_vertex, assets::trail_max_points>{};

          for (auto i = std::size_t{0u}; i < point_count; ++i) {
            const auto& point = trail.points[i];

            const auto ribbon_t = 1.0f - static_cast<std::float_t>(i) / static_cast<std::float_t>(point_count - 1u);

            auto color = config.trail.color_over_trail.has_keys() ? config.trail.color_over_trail.evaluate(ribbon_t) : point.color;

            const auto fade = config.trail.lifetime > 0.0f ? std::clamp(1.0f - point.age / config.trail.lifetime, 0.0f, 1.0f) : 1.0f;
            color.a() *= fade;

            const auto direction = (i + 1u < point_count) ? math::vector3::normalized(trail.points[i + 1u].position - point.position) : math::vector3::normalized(point.position - trail.points[i - 1u].position);

            const auto half_width = config.trail.width * 0.5f;

            left[i] = trail_vertex{point.position, -half_width, color, direction};
            right[i] = trail_vertex{point.position, half_width, color, direction};
          }

          for (auto i = std::size_t{0u}; i + 1u < point_count; ++i) {
            bucket.push_back(left[i]);
            bucket.push_back(right[i]);
            bucket.push_back(left[i + 1u]);

            bucket.push_back(right[i]);
            bucket.push_back(right[i + 1u]);
            bucket.push_back(left[i + 1u]);
          }
        }
      }

      if (config.render_mode == assets::particle_render_mode::mesh) {
        if (!config.render_mesh.is_valid() || !assets_module.is_resident(config.render_mesh)) {
          continue;
        }

        const auto& submeshes = config.render_mesh->submeshes();

        for (auto submesh_index = std::uint32_t{0u}; submesh_index < submeshes.size(); ++submesh_index) {
          const auto& submesh = submeshes[submesh_index];
          const auto& material = config.render_material.is_valid() ? config.render_material : submesh.material;

          if (!material.is_valid() || !assets_module.is_resident(material)) {
            continue;
          }

          auto& bucket = _particle_mesh_buckets[particle_mesh_key{mesh_key{.mesh = config.render_mesh->id(), .submesh = submesh_index, .material = material->id(), .layer = node_layer.index}, config.blend_mode}];
          bucket.mesh = config.render_mesh;
          bucket.submesh_index = submesh_index;
          bucket.material = material;
          bucket.blend_mode = config.blend_mode;

          for (const auto& particle : runtime.particles) {
            const auto model =
              math::matrix4x4::translated(math::matrix4x4::identity, particle.position) *
              math::matrix4x4::rotated(math::matrix4x4::identity, math::vector3{0.0f, 1.0f, 0.0f}, math::radian{particle.rotation}) *
              math::matrix4x4::scaled(math::matrix4x4::identity, math::vector3{particle.size, particle.size, particle.size});

            bucket.instances.push_back(particle_mesh_instance{.model = model, .color = particle.color});
          }
        }

        continue;
      }

      if (config.texture.is_valid() && !assets_module.is_resident(config.texture)) {
        continue;
      }

      const auto texture_index = config.texture.is_valid() ? config.texture->index() : 0xFFFFFFFFu;

      auto& bucket = _billboard_buckets[billboard_key{texture_index, config.blend_mode, node_layer.index}];

      for (const auto& particle : runtime.particles) {
        bucket.push_back(particle_billboard_instance{
          .position = particle.position,
          .size = particle.size,
          .color = particle.color,
          .rotation = particle.rotation,
          .texture_index = texture_index
        });
      }
    }
  }

  for (const auto& [key, instances] : _billboard_buckets) {
    if (instances.empty()) {
      continue;
    }

    packet.particle_billboard_commands.push_back(particle_billboard_command{
      .blend_mode = key.blend_mode,
      .instance_count = static_cast<std::uint32_t>(instances.size()),
      .instance_offset = static_cast<std::uint32_t>(packet.particle_billboard_instances.size()),
      .layer = key.layer
    });

    packet.particle_billboard_instances.insert(packet.particle_billboard_instances.end(), instances.begin(), instances.end());
  }

  _ordered_particle_mesh_buckets.clear();

  for (const auto& [key, bucket] : _particle_mesh_buckets) {
    if (!bucket.instances.empty()) {
      _ordered_particle_mesh_buckets.emplace_back(key, &bucket);
    }
  }

  std::ranges::sort(_ordered_particle_mesh_buckets, [](const particle_mesh_key& lhs, const particle_mesh_key& rhs) { return lhs < rhs; }, &std::pair<particle_mesh_key, const particle_mesh_bucket*>::first);

  for (const auto& [key, bucket_pointer] : _ordered_particle_mesh_buckets) {
    const auto& bucket = *bucket_pointer;

    packet.particle_mesh_commands.push_back(particle_mesh_command{
      .blend_mode = bucket.blend_mode,
      .mesh = bucket.mesh,
      .submesh_index = bucket.submesh_index,
      .material = bucket.material,
      .instance_count = static_cast<std::uint32_t>(bucket.instances.size()),
      .instance_offset = static_cast<std::uint32_t>(packet.particle_mesh_instances.size()),
      .layer = key.key.layer
    });

    packet.particle_mesh_instances.insert(packet.particle_mesh_instances.end(), bucket.instances.begin(), bucket.instances.end());
  }

  for (const auto& [key, vertices] : _trail_buckets) {
    if (vertices.empty()) {
      continue;
    }

    packet.trail_commands.push_back(particle_trail_command{
      .blend_mode = key.blend_mode,
      .vertex_count = static_cast<std::uint32_t>(vertices.size()),
      .vertex_offset = static_cast<std::uint32_t>(packet.trail_vertices.size()),
      .layer = key.layer
    });

    packet.trail_vertices.insert(packet.trail_vertices.end(), vertices.begin(), vertices.end());
  }

  _particle_pool_additive->tick(packet.delta_time);
  _particle_pool_alpha_blend->tick(packet.delta_time);
}

auto scene_renderer_module::_ensure_impostor_quad() -> void {
  if (!_impostor_quad.is_valid()) {
    _impostor_quad = core::engine::get_module<assets::assets_module>().load_mesh(assets::primitive_mesh_uuid(assets::primitive_mesh_kind::plane));
  }
}

auto scene_renderer_module::_layout_cull_views(render_packet& packet) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::layout_cull_views");

  // Every list is complete: meshes with an impostor get their billboard commands, then each list's culled output is laid out per view.
  _ensure_impostor_quad();

  // Shadow views accept shadow_lod_error_scale times the error, so their impostor error is scaled up to switch where the camera's does.
  // Otherwise the impostor's sun-facing card would cast its flat shadow across meshes the camera still draws.
  append_billboards(packet.opaque_commands, _impostor_quad, 1.0f);
  append_billboards(packet.shadow_caster_commands, _impostor_quad, shadow_lod_error_scale);

  const auto [opaque_args, opaque_transforms] = assign_lod_layout(packet.opaque_commands, 1.0f);
  const auto [shadow_args, shadow_transforms] = assign_lod_layout(packet.shadow_caster_commands, shadow_lod_error_scale);

  packet.cull_args_stride = std::max(opaque_args, shadow_args);
  packet.cull_transform_stride = std::max(opaque_transforms, shadow_transforms);

  // Every camera instance gets its own visibility flag, so no two culls race on one.
  for (auto& command : packet.opaque_commands) {
    command.occlusion_offset = packet.occlusion_instance_count;
    packet.occlusion_instance_count += command.instance_count;
  }

  // Needs every shadow caster command, so it runs last.
  _update_local_shadow_cache(packet);
}

auto scene_renderer_module::_requested_sample_count() const -> graphics::samples {
  const auto requested = core::engine::has_project() ? core::engine::project().msaa_samples() : core::project::default_msaa_samples;

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto& physical_device = graphics_module.physical_device();

  const auto& limits = physical_device.properties().limits;

  return graphics::clamp_sample_count(requested, limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts);
}

auto scene_renderer_module::_apply_sample_count() -> void {
  const auto requested = _requested_sample_count();

  if (requested == _sample_count) {
    return;
  }

  // Passes own per-frame state the in-flight frames still use.
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& logical_device = graphics_module.logical_device();

  logical_device.wait_idle();

  _sample_count = requested;
  _retired_views.clear();

  for (auto& [key, view] : _views) {
    view->set_sample_count(requested);
  }
}

auto scene_renderer_module::record(graphics::command_buffer& command_buffer, math::vector2u extent) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::record");
  SBX_PROFILE_GPU_SCOPE(command_buffer, "scene_renderer_module::record");

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto& frame_context = graphics_module.frame_context();
  auto& upload_context = graphics_module.upload_context();

  const auto& packet = _work_packet;

  {
    SBX_STATS_SCOPE("AssetUpdate");
    assets_module.process_uploads(frame_context.frame_index());
  }

  {
    SBX_PROFILE_SCOPE("upload_context::flush");
    upload_context.flush(command_buffer, frame_context.frame_index());
  }

  {
    SBX_PROFILE_SCOPE("scene_renderer_module::resize_targets");
    _apply_sample_count();

    for (auto& entry : _frame_views) {
      entry.view->prepare(packet, entry.packet.rect.extent);
    }

    _ensure_scene_capacity(packet);
  }

  if (_frame_views.empty()) {
    _has_rendered_output = false;
    return;
  }

  const auto slot = utility::fast_mod(frame_context.frame_index(), graphics::swapchain::max_frames_in_flight);

  auto context = render_context{
    .command_buffer = memory::make_observer(command_buffer),
    .packet = memory::make_observer<const render_packet>(packet),
    .view = memory::make_observer<const view_packet>(_frame_views.front().packet),
    .frame_index = frame_context.frame_index(),
    .slot = static_cast<std::uint32_t>(slot),
    .time = packet.time,
    .delta_time = packet.delta_time,
    .swapchain_extent = extent
  };

  const auto scene = _upload_scene(context);

  for (auto index = std::size_t{0u}; index < _frame_views.size(); ++index) {
    auto& entry = _frame_views[index];

    // The first view's scene-wide passes wrote what later views read (skinned vertices, simulated particles, the local shadow atlas), and every view rewrites the shared culling inputs.
    if (index > 0u) {
      auto barrier = VkMemoryBarrier2{};
      barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
      barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
      barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
      barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
      barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
      command_buffer.memory_dependency(barrier);
    }

    auto view_context = context;
    view_context.view = memory::make_observer<const view_packet>(entry.packet);

    entry.view->record(view_context, scene);

    if (entry.target.is_valid()) {
      _record_target_copy(command_buffer, entry.view->final_image(), entry.target);
    }
  }

  // A capture face renders off screen: the output keeps showing the last frame.
  if (_capture_face) {
    _record_capture_copy(command_buffer);
  } else {
    _record_output(context);
  }

  // The occlusion counter is read on the host once this slot's fence signals (render_view::_prepare_frame); make the GPU's writes visible to it.
  {
    auto barrier = VkMemoryBarrier2{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    command_buffer.memory_dependency(barrier);
  }
}

auto scene_renderer_module::_resize_output(const math::vector2u extent) -> void {
  if (_output_extent == extent) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& surface = graphics_module.surface();
  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();
  auto& frame_context = graphics_module.frame_context();

  if (_output_image.is_valid()) {
    registry.retire(_output_image, frame_context.frame_index());

    // In-flight frames still sample the old image through the old index.
    bindless_table.unregister_sampled_image(_output_image_index);
    _output_image_index = bindless_table.reserve_sampled_image();
  }

  _output_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = static_cast<graphics::format>(surface.format().format),
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "Screen Output"
  });

  bindless_table.write_sampled_image(_output_image_index, registry.get<graphics::image>(_output_image).view());
  bindless_table.flush_writes();

  _output_extent = extent;

  _output_graph.compile(graph_resources{.extent = extent, .final_image = _output_image});
}

auto scene_renderer_module::_record_output(const render_context& base) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_module::record_output");

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();

  _resize_output(_work_output_extent);

  _screen_views.clear();

  for (const auto& entry : _frame_views) {
    if (!entry.is_offscreen) {
      _screen_views.push_back(screen_view{entry.packet.rect, entry.view->final_image_index(), entry.packet.camera.clear_mode == scenes::camera_clear_mode::transparent});
    }
  }

  auto context = base;
  context.extent = _output_extent;
  context.final_image = _output_image;
  context.final_image_index = _output_image_index;
  context.screen_views = _screen_views;

  _output_graph.execute(context);

  auto& output_image = registry.get<graphics::image>(_output_image);

  auto to_read = graphics::command_buffer::image_transition_data{};
  to_read.image = output_image;
  to_read.src_stage_mask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  to_read.src_access_mask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  to_read.dst_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  to_read.old_layout = graphics::image_layout::color_attachment_optimal;
  to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  to_read.aspect_mask = output_image.aspect();
  to_read.layer_count = 1u;
  context.command_buffer->transition_image_layout(to_read);

  _has_rendered_output = true;
}

auto scene_renderer_module::_ensure_resources() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();
  auto& registry = graphics_module.resource_registry();

  _sampler_index = bindless_table.sampler_index(graphics::sampler::create_info{
    .max_anisotropy = 16.0f,
    .name = "Material Sampler"
  });

  _clamp_sampler_index = bindless_table.sampler_index(graphics::sampler::create_info{
    .address_mode_u = graphics::address_mode::clamp_to_edge,
    .address_mode_v = graphics::address_mode::clamp_to_edge,
    .address_mode_w = graphics::address_mode::clamp_to_edge,
    .max_lod = 1.0f,
    .name = "Clamp Sampler"
  });

  _shadow_sampler_index = bindless_table.sampler_index(graphics::sampler::create_info{
    .mipmap_mode = graphics::mipmap_mode::nearest,
    .address_mode_u = graphics::address_mode::clamp_to_edge,
    .address_mode_v = graphics::address_mode::clamp_to_edge,
    .address_mode_w = graphics::address_mode::clamp_to_edge,
    .max_lod = 0.0f,
    .compare = graphics::compare_operation::less_or_equal,
    .name = "Shadow Comparison Sampler"
  });

  _light_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<light_data> * light_capacity * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::host_write,
    .name = "Light Data"
  });

  const auto light_base = registry.get<graphics::buffer>(_light_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _light_addresses[slot] = light_base + slot * light_capacity * memory::stride_v<light_data>;
  }

  create_slotted_buffer(_transform_buffer, _transform_addresses, sizeof(transform_data), _transform_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Instance Transforms");
  create_slotted_buffer(_local_shadow_view_buffer, _local_shadow_view_addresses, sizeof(local_shadow_view), _local_shadow_view_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Local Shadow Views");
  create_slotted_buffer(_decal_buffer, _decal_addresses, sizeof(decal_data), _decal_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Decals");
  create_slotted_buffer(_fog_volume_buffer, _fog_volume_addresses, sizeof(fog_volume_data), max_fog_volumes, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Fog Volumes");
  create_slotted_buffer(_probe_buffer, _probe_addresses, sizeof(probe_data), _probe_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Reflection Probes");

  create_slotted_buffer(_joint_palette_buffer, _joint_palette_addresses, sizeof(math::matrix4x4), _joint_palette_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Skin Joint Palette");
  create_slotted_buffer(_skin_scratch_buffer, _skin_scratch_addresses, sizeof(assets::vertex), _skin_scratch_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::device_local, "Skin Scratch Vertices");

  _local_shadow_atlas_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{local_shadow_atlas_resolution, local_shadow_atlas_resolution, 1u},
    .format = graphics::format::d32_sfloat,
    .usage = graphics::image_usage::depth_stencil_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "Local Shadow Atlas"
  });

  _local_shadow_atlas_index = bindless_table.reserve_sampled_image();
  bindless_table.write_sampled_image(_local_shadow_atlas_index, registry.get<graphics::image>(_local_shadow_atlas_image).view());

  const auto& atlas = registry.get<graphics::image>(_local_shadow_atlas_image);

  const auto grayscale = VkComponentMapping{VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE};
  _local_shadow_atlas_preview_view = atlas.create_view(graphics::image_view_type::two_dimensional, 0u, 1u, 0u, 1u, grayscale);

  // local_shadow_pass keeps the atlas between frames (preserve_contents), so the graph's first barrier expects the layout a frame ends in.
  // No tile is cached yet, so the undefined contents are never sampled before being drawn.
  auto commands = graphics::command_buffer{graphics::queue::type::graphics, true};

  auto to_read = graphics::command_buffer::image_transition_data{};
  to_read.image = atlas.handle();
  to_read.src_stage_mask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  to_read.src_access_mask = 0u;
  to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  to_read.dst_access_mask = VK_ACCESS_2_SHADER_READ_BIT;
  to_read.old_layout = graphics::image_layout::undefined;
  to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  to_read.aspect_mask = VK_IMAGE_ASPECT_DEPTH_BIT;
  commands.transition_image_layout(to_read);

  commands.submit_idle();
}

auto scene_renderer_module::_select_local_shadows(scenes::scene& scene, render_packet& packet) -> void {
  // The PCF footprint plus one texel of filtering, kept inside every tile by widening its fov.
  static constexpr auto filter_margin_texels = 4.0f;

  // A point light's cube faces, in the order shadows/local.slang picks them by major axis: +X, -X, +Y, -Y, +Z, -Z.
  static constexpr auto face_directions = std::array<std::array<std::float_t, 3u>, 6u>{{{1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}};
  static constexpr auto face_ups = std::array<std::array<std::float_t, 3u>, 6u>{{{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}};

  struct candidate {
    bool is_point;
    std::size_t light; // index in its own query order (_spot_shadow_indices or _point_shadow_indices)
    std::uint64_t identity; // the node's id: ties in tile size place lights in the same spot every frame, so their cached tiles stay valid
    std::float_t score;
    std::uint32_t resolution;
    std::uint32_t tile_count;
    math::vector3 position;
    math::vector3 direction;
    std::float_t outer_angle;
    std::float_t range;
    std::float_t depth_bias;
    std::float_t normal_bias;
    scenes::layer_mask caster_mask;
  }; // struct candidate

  _spot_shadow_indices.clear();
  _point_shadow_indices.clear();
  _local_shadow_bounds.clear();

  // A light is a candidate if any view sees its range, and it scores by the nearest view's camera.
  auto view_planes = std::vector<std::array<math::vector4, 6u>>{};
  auto view_positions = std::vector<math::vector3>{};

  for (const auto& entry : _frame_views) {
    const auto& camera = entry.packet.camera;
    const auto& extent = entry.packet.rect.extent;

    const auto aspect = static_cast<std::float_t>(extent.x()) / static_cast<std::float_t>(extent.y());
    const auto camera_projection = scenes::projection_matrix(camera, aspect);

    view_planes.push_back(math::extract_frustum_planes(camera_projection * camera.view));
    view_positions.push_back(camera.position);
  }

  const auto touches_view = [&](const math::vector3& position, std::float_t range) {
    return std::ranges::any_of(view_planes, [&](const auto& planes) {
      return std::ranges::all_of(planes, [&](const auto& plane) {
        return plane.x() * position.x() + plane.y() * position.y() + plane.z() * position.z() + plane.w() >= -range;
      });
    });
  };

  const auto score_of = [&](std::float_t intensity, std::float_t range, const math::vector3& position) {
    auto distance = std::numeric_limits<std::float_t>::max();

    for (const auto& view_position : view_positions) {
      distance = std::min(distance, (position - view_position).length());
    }

    return intensity * range / std::max(distance, 1.0f);
  };

  auto candidates = std::vector<candidate>{};

  for (auto&& [entity, transform, light, id] : scene.query<scenes::world_transform, scenes::spot_light, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    const auto light_index = _spot_shadow_indices.size();
    _spot_shadow_indices.push_back(0xFFFFFFFFu);

    const auto position = math::vector3{transform.matrix[3]};

    if (!light.casts_shadows || light.range <= 0.0f || light.outer_angle <= 0.0f || !touches_view(position, light.range)) {
      continue;
    }

    const auto& matrix = transform.matrix;

    candidates.push_back(candidate{
      .is_point = false,
      .light = light_index,
      .identity = id.value(),
      .score = score_of(light.intensity, light.range, position),
      .resolution = std::bit_ceil(std::clamp(light.shadow_resolution, 256u, 2048u)),
      .tile_count = 1u,
      .position = position,
      .direction = math::vector3::normalized(math::vector3{-matrix[2].x(), -matrix[2].y(), -matrix[2].z()}),
      .outer_angle = light.outer_angle,
      .range = light.range,
      .depth_bias = light.shadow_depth_bias,
      .normal_bias = light.shadow_normal_bias,
      .caster_mask = light.shadow_caster_mask
    });
  }

  for (auto&& [entity, transform, light, id] : scene.query<scenes::world_transform, scenes::point_light, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    const auto light_index = _point_shadow_indices.size();
    _point_shadow_indices.push_back(0xFFFFFFFFu);

    const auto position = math::vector3{transform.matrix[3]};

    if (!light.casts_shadows || light.range <= 0.0f || !touches_view(position, light.range)) {
      continue;
    }

    candidates.push_back(candidate{
      .is_point = true,
      .light = light_index,
      .identity = id.value(),
      .score = score_of(light.intensity, light.range, position),
      .resolution = std::bit_ceil(std::clamp(light.shadow_resolution, 256u, 2048u)),
      .tile_count = 6u,
      .position = position,
      .direction = math::vector3{0.0f, 0.0f, -1.0f},
      .outer_angle = 0.0f,
      .range = light.range,
      .depth_bias = light.shadow_depth_bias,
      .normal_bias = light.shadow_normal_bias,
      .caster_mask = light.shadow_caster_mask
    });
  }

  std::ranges::stable_sort(candidates, std::ranges::greater{}, &candidate::score);

  // The most important lights first, while their tiles' total area still fits.
  auto selected = std::vector<candidate>{};
  auto used_area = std::uint64_t{0u};
  const auto atlas_area = std::uint64_t{local_shadow_atlas_resolution} * local_shadow_atlas_resolution;

  for (const auto& entry : candidates) {
    const auto area = std::uint64_t{entry.tile_count} * entry.resolution * entry.resolution;

    if (used_area + area <= atlas_area) {
      used_area += area;
      selected.push_back(entry);
    }
  }

  // Shelf packing, largest first: power-of-two squares sorted this way fill the power-of-two atlas without gaps.
  // Placement ignores score, so a set of lights that doesn't change keeps its tiles where they were.
  std::ranges::sort(selected, [](const candidate& lhs, const candidate& rhs) {
    return lhs.resolution != rhs.resolution ? lhs.resolution > rhs.resolution : lhs.identity < rhs.identity;
  });

  const auto atlas_size = static_cast<std::float_t>(local_shadow_atlas_resolution);

  auto x = 0u;
  auto y = 0u;
  auto shelf_height = 0u;

  // Where the next tile of a given size goes, advancing the shelf cursor; nullopt once the atlas is full.
  const auto allocate = [&](std::uint32_t size, std::uint32_t& cursor_x, std::uint32_t& cursor_y, std::uint32_t& cursor_shelf) -> std::optional<math::vector2u> {
    if (cursor_x + size > local_shadow_atlas_resolution) {
      cursor_x = 0u;
      cursor_y += cursor_shelf;
      cursor_shelf = 0u;
    }

    if (cursor_y + size > local_shadow_atlas_resolution) {
      return std::nullopt;
    }

    const auto origin = math::vector2u{cursor_x, cursor_y};

    cursor_x += size;
    cursor_shelf = std::max(cursor_shelf, size);

    return origin;
  };

  for (const auto& entry : selected) {
    // All of a light's tiles or none: a point light needs every face.
    auto trial_x = x;
    auto trial_y = y;
    auto trial_shelf = shelf_height;
    auto origins = std::vector<math::vector2u>{};

    for (auto tile = 0u; tile < entry.tile_count; ++tile) {
      if (const auto origin = allocate(entry.resolution, trial_x, trial_y, trial_shelf)) {
        origins.push_back(*origin);
      }
    }

    if (origins.size() != entry.tile_count) {
      continue;
    }

    x = trial_x;
    y = trial_y;
    shelf_height = trial_shelf;

    const auto resolution = static_cast<std::float_t>(entry.resolution);
    const auto first_view = static_cast<std::uint32_t>(packet.local_shadow_views.size());

    (entry.is_point ? _point_shadow_indices : _spot_shadow_indices)[entry.light] = first_view;

    // Widened so a PCF kernel at the edge of the cone or cube face still samples inside the tile.
    const auto base_half_fov = entry.is_point ? math::pif * 0.25f : std::min(entry.outer_angle, 1.5f);
    const auto half_fov = std::atan(std::tan(base_half_fov) * (1.0f + 2.0f * filter_margin_texels / resolution));
    const auto near_plane = std::max(0.05f, entry.range * 0.01f);
    const auto projection = math::matrix4x4::perspective(math::angle{math::radian{2.0f * half_fov}}, 1.0f, near_plane, entry.range);

    for (auto tile = 0u; tile < entry.tile_count; ++tile) {
      auto direction = entry.direction;
      auto up = std::abs(direction.y()) > 0.99f ? math::vector3{1.0f, 0.0f, 0.0f} : math::vector3{0.0f, 1.0f, 0.0f};

      if (entry.is_point) {
        direction = math::vector3{face_directions[tile][0], face_directions[tile][1], face_directions[tile][2]};
        up = math::vector3{face_ups[tile][0], face_ups[tile][1], face_ups[tile][2]};
      }

      const auto view = math::matrix4x4::look_at(entry.position, entry.position + direction, up);
      const auto& origin = origins[tile];

      packet.local_shadow_views.push_back(local_shadow_view{
        .view_projection = projection * view,
        .atlas_rect = math::vector4{static_cast<std::float_t>(origin.x()) / atlas_size, static_cast<std::float_t>(origin.y()) / atlas_size, resolution / atlas_size, resolution / atlas_size},
        .bias = math::vector4{entry.depth_bias, entry.normal_bias, 2.0f * std::tan(half_fov) / resolution, 0.0f}
      });

      packet.local_shadow_caster_masks.push_back(entry.caster_mask);

      _local_shadow_bounds.push_back(math::vector4{entry.position, entry.range});
    }
  }
}

// Whether a graph reads anything that changes on its own from frame to frame.
static auto is_graph_animated(const assets::shader_graph& graph) -> bool {
  return std::ranges::any_of(graph.nodes(), [](const auto& node) {
    using enum assets::shader_node_type;

    return node.type == time || node.type == delta_time || node.type == camera_position || node.type == main_light_direction || node.type == main_light_color;
  });
}

// Folds what a custom material's shader contributes to its shadow into content, and returns whether that shadow can change from frame to frame.
// A shader that hasn't loaded folds in nothing, so its loading changes the content.
static auto hash_caster_shader(std::size_t& content, const assets::material& material) -> bool {
  if (material.shading() != assets::shading_model::custom) {
    return false;
  }

  if (const auto* graph = std::get_if<assets::shader_graph_handle>(&material.shader()); graph != nullptr && graph->is_valid() && graph->is_loaded()) {
    utility::hash_combine(content, graph->generation());

    return is_graph_animated(**graph);
  }

  // What a hand-written vertex stage reads is unknown, so it counts as animated.
  if (const auto* code = std::get_if<assets::shader_handle>(&material.shader()); code != nullptr && code->is_valid() && code->is_loaded()) {
    utility::hash_combine(content, code->generation());

    return (*code)->has_depth_entry_points();
  }

  return false;
}

auto scene_renderer_module::_update_local_shadow_cache(render_packet& packet) -> void {
  const auto& views = packet.local_shadow_views;

  packet.local_shadow_dirty.assign(views.size(), 0u);

  auto current_keys = std::unordered_set<std::uint64_t>{};
  current_keys.reserve(views.size());

  // The casters a light's sphere reaches on the layers it takes shadows from, hashed once per light (a point light's faces share it).
  // A skinned or animated caster changes every frame.
  auto content = std::size_t{0u};
  auto is_dynamic = false;
  auto content_bounds = std::optional<math::vector4>{};
  auto content_mask = scenes::layer_mask{};

  const auto hash_matrix = [](std::size_t& seed, const math::matrix4x4& matrix) {
    for (auto column = 0u; column < 4u; ++column) {
      for (auto row = 0u; row < 4u; ++row) {
        utility::hash_combine(seed, matrix[column][row]);
      }
    }
  };

  for (auto tile = std::size_t{0u}; tile < views.size(); ++tile) {
    const auto& bounds = _local_shadow_bounds[tile];

    const auto caster_mask = packet.local_shadow_caster_masks[tile];

    if (content_bounds != bounds || content_mask.bits != caster_mask.bits) {
      content_bounds = bounds;
      content_mask = caster_mask;
      content = 0u;
      is_dynamic = false;

      const auto light_position = math::vector3{bounds.x(), bounds.y(), bounds.z()};

      for (const auto& command : packet.shadow_caster_commands) {
        if (!caster_mask.test(command.layer)) {
          continue;
        }

        const auto mesh_generation = command.mesh.is_valid() ? command.mesh.generation() : 0u;
        const auto material_generation = command.material.is_valid() ? command.material.generation() : 0u;
        const auto material_index = command.material.is_valid() ? command.material->index() : 0u; // two materials can be at the same generation

        // Instanced draws have no per-instance bounds here, so they count for every light.
        if (command.instances) {
          utility::hash_combine(content, reinterpret_cast<std::uintptr_t>(command.instances.get()), mesh_generation, material_generation, material_index, command.submesh_index, command.resident);

          if (command.transform_offset < packet.transforms.size()) {
            hash_matrix(content, packet.transforms[command.transform_offset].model);
          }

          if (command.material.is_valid() && hash_caster_shader(content, *command.material)) {
            is_dynamic = true;
          }

          continue;
        }

        const auto local_center = command.local_bounds.center();
        const auto local_radius = ((command.local_bounds.max() - command.local_bounds.min()) * 0.5f).length();

        for (auto instance = std::uint32_t{0u}; instance < command.instance_count; ++instance) {
          const auto index = static_cast<std::size_t>(command.transform_offset) + instance;

          if (index >= packet.transforms.size()) {
            break;
          }

          const auto& model = packet.transforms[index].model;
          const auto world_center = model * math::vector4{local_center, 1.0f};
          const auto scale = std::max({math::vector3{model[0]}.length(), math::vector3{model[1]}.length(), math::vector3{model[2]}.length()});

          if ((math::vector3{world_center.x(), world_center.y(), world_center.z()} - light_position).length() > local_radius * scale + bounds.w()) {
            continue;
          }

          if (command.vertex_address_override != 0u) {
            is_dynamic = true;
          }

          if (command.material.is_valid() && hash_caster_shader(content, *command.material)) {
            is_dynamic = true;
          }

          // A replaced script or terrain mesh has the same generation, but another address: the buffer of the one drawn last frame, which this is compared with, is not freed yet.
          const auto vertex_address = command.mesh.is_valid() ? command.mesh->vertex_address() : 0u;

          utility::hash_combine(content, mesh_generation, vertex_address, material_generation, material_index, command.submesh_index, command.resident);
          hash_matrix(content, model);
        }
      }
    }

    auto key = content;
    hash_matrix(key, views[tile].view_projection);
    utility::hash_combine(key, views[tile].atlas_rect.x(), views[tile].atlas_rect.y(), views[tile].atlas_rect.z());

    // Clean only if last frame left exactly this content in exactly this rect.
    packet.local_shadow_dirty[tile] = (is_dynamic || !_local_shadow_keys.contains(key)) ? 1u : 0u;
    current_keys.insert(key);
  }

  _local_shadow_keys = std::move(current_keys);

  _local_shadow_stats = local_shadow_stats{
    .tile_count = static_cast<std::uint32_t>(views.size()),
    .rendered_count = static_cast<std::uint32_t>(std::ranges::count(packet.local_shadow_dirty, std::uint8_t{1u}))
  };
}

auto scene_renderer_module::request_cubemap_capture(const math::vector3& position, std::uint32_t resolution, std::float_t near_plane, std::float_t far_plane, cubemap_capture_callback on_complete) -> void {
  _capture_jobs.push_back(capture_job{position, std::clamp(resolution, 16u, 2048u), near_plane, far_plane, std::move(on_complete)});
}

auto scene_renderer_module::_advance_capture() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  _capture_face.reset();

  if (_capture_jobs.empty()) {
    return;
  }

  // Every face is recorded and submitted (the render thread is idle); wait for the GPU, then hand them over.
  if (_capture_next_face == cubemap_face_count) {
    graphics_module.logical_device().wait_idle();

    auto job = std::move(_capture_jobs.front());
    _capture_jobs.pop_front();
    _capture_next_face = 0u;

    auto capture = cubemap_capture{};
    capture.resolution = job.resolution;
    capture.pixels.resize(static_cast<std::size_t>(job.resolution) * job.resolution * cubemap_face_count);

    auto& readback = registry.get<graphics::buffer>(_capture_readback_buffer);
    readback.invalidate(capture.pixels.size() * 4u * sizeof(std::uint16_t));

    const auto* halves = static_cast<const std::uint16_t*>(readback.mapped());

    for (auto index = std::size_t{0u}; index < capture.pixels.size(); ++index) {
      capture.pixels[index] = math::color{half_to_float(halves[index * 4u + 0u]), half_to_float(halves[index * 4u + 1u]), half_to_float(halves[index * 4u + 2u]), half_to_float(halves[index * 4u + 3u])};
    }

    if (job.on_complete) {
      job.on_complete(std::move(capture));
    }

    if (_capture_jobs.empty()) {
      return;
    }
  }

  const auto resolution = _capture_jobs.front().resolution;

  if (_capture_readback_resolution != resolution) {
    if (_capture_readback_buffer.is_valid()) {
      registry.retire(_capture_readback_buffer, graphics_module.frame_context().frame_index());
    }

    _capture_readback_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
      .size = static_cast<std::size_t>(resolution) * resolution * cubemap_face_count * 4u * sizeof(std::uint16_t),
      .usage = graphics::buffer_usage::transfer_destination,
      .memory = graphics::memory_usage::host_read,
      .name = "Cubemap Capture Readback"
    });

    _capture_readback_resolution = resolution;
  }

  _capture_face = _capture_next_face++;
}

auto scene_renderer_module::_record_capture_copy(graphics::command_buffer& command_buffer) -> void {
  auto& registry = core::engine::get_module<graphics::graphics_module>().resource_registry();

  auto& color = registry.get<graphics::image>(_views.at(capture_view_key)->color_image());
  auto& readback = registry.get<graphics::buffer>(_capture_readback_buffer);

  const auto resolution = _capture_readback_resolution;

  // The graph leaves color read-only for tonemap_pass; borrow it for the copy and hand it back the same way.
  auto to_source = graphics::command_buffer::image_transition_data{};
  to_source.image = color;
  to_source.src_stage_mask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  to_source.src_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  to_source.dst_stage_mask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  to_source.dst_access_mask = VK_ACCESS_2_TRANSFER_READ_BIT;
  to_source.old_layout = graphics::image_layout::shader_read_only_optimal;
  to_source.new_layout = graphics::image_layout::transfer_source_optimal;
  command_buffer.transition_image_layout(to_source);

  auto region = VkBufferImageCopy{};
  region.bufferOffset = static_cast<VkDeviceSize>(*_capture_face) * resolution * resolution * 4u * sizeof(std::uint16_t);
  region.imageSubresource = VkImageSubresourceLayers{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  region.imageExtent = VkExtent3D{resolution, resolution, 1u};

  vkCmdCopyImageToBuffer(command_buffer.handle(), color.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.handle(), 1u, &region);

  auto to_read = graphics::command_buffer::image_transition_data{};
  to_read.image = color;
  to_read.src_stage_mask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  to_read.src_access_mask = VK_ACCESS_2_TRANSFER_READ_BIT;
  to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  to_read.dst_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  to_read.old_layout = graphics::image_layout::transfer_source_optimal;
  to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  command_buffer.transition_image_layout(to_read);

  auto to_host = VkMemoryBarrier2{};
  to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
  to_host.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
  to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
  command_buffer.memory_dependency(to_host);
}

auto scene_renderer_module::_gather_decals(render_packet& packet) -> void {
  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto texture_index = [&](const assets::texture2d_handle& texture) {
    return texture.is_valid() && assets_module.is_resident(texture) ? texture->index() : 0xFFFFFFFFu;
  };

  struct sorted_decal {
    std::int32_t sort_order;
    math::uuid id;
    decal_data data;
  }; // struct sorted_decal

  auto decals = std::vector<sorted_decal>{};

  for (auto&& [entity, transform, decal, id, node_layer] : scene.query<scenes::world_transform, scenes::decal, scenes::id, scenes::layer>(ecs::exclude<scenes::inactive>).each()) {
    // Waits for a set texture rather than flashing the bare tint while it streams in.
    if ((decal.albedo.is_valid() && !assets_module.is_resident(decal.albedo)) || (decal.normal.is_valid() && !assets_module.is_resident(decal.normal))) {
      continue;
    }

    const auto& matrix = transform.matrix;

    auto data = decal_data{};
    data.world_to_decal = transform.inverse;
    data.center = math::vector4{math::vector3{matrix[3]}, 1.0f};
    data.axis_x = math::vector4{math::vector3{matrix[0]} * 0.5f, std::max(decal.normal_strength, 0.0f)};
    data.axis_y = math::vector4{math::vector3{matrix[1]} * 0.5f, std::cos(std::clamp(decal.angle_fade_start, 0.0f, decal.angle_fade_end))};
    data.axis_z = math::vector4{math::vector3{matrix[2]} * 0.5f, std::cos(std::clamp(decal.angle_fade_end, 0.0f, math::pif))};
    data.color = math::vector4{decal.color.r(), decal.color.g(), decal.color.b(), decal.color.a() * std::clamp(decal.opacity, 0.0f, 1.0f)};
    data.albedo_index = texture_index(decal.albedo);
    data.normal_index = texture_index(decal.normal);
    data.edge_fade = std::clamp(decal.edge_fade, 0.0f, 1.0f);
    data.layer = node_layer.index;

    decals.push_back(sorted_decal{decal.sort_order, static_cast<math::uuid>(id), data});
  }

  // Ties break by id, so equal sort orders don't swap from one frame to the next.
  std::ranges::sort(decals, [](const sorted_decal& lhs, const sorted_decal& rhs) {
    return lhs.sort_order != rhs.sort_order ? lhs.sort_order < rhs.sort_order : lhs.id < rhs.id;
  });

  packet.decals.reserve(decals.size());

  for (const auto& entry : decals) {
    packet.decals.push_back(entry.data);
  }
}

auto scene_renderer_module::_gather_fog_volumes(render_packet& packet) -> void {
  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  constexpr auto infinity = std::numeric_limits<std::float_t>::max();

  auto query = scene.query<scenes::world_transform, scenes::fog_volume, scenes::layer>(ecs::exclude<scenes::inactive>);

  for (auto&& [entity, transform, volume, node_layer] : query.each()) {
    if (packet.fog_volumes.size() == max_fog_volumes) {
      break;
    }

    auto data = fog_volume_data{};
    data.albedo = math::vector4{volume.albedo.r(), volume.albedo.g(), volume.albedo.b(), std::clamp(volume.edge_fade, 0.0f, 1.0f)};
    data.emission = math::vector4{volume.emission.r(), volume.emission.g(), volume.emission.b(), transform.matrix[3].y()};
    data.shape = static_cast<std::uint32_t>(volume.shape);
    data.layer = node_layer.index;

    if (volume.shape == scenes::fog_volume_shape::world) {
      data.bounds_min = math::vector4{math::vector3{-infinity, -infinity, -infinity}, volume.density};
      data.bounds_max = math::vector4{math::vector3{infinity, infinity, infinity}, std::max(volume.height_falloff, 0.0f)};
    } else {
      const auto half_size = math::vector3{std::max(volume.size.x(), 0.001f), std::max(volume.size.y(), 0.001f), std::max(volume.size.z(), 0.001f)} * 0.5f;
      const auto volume_to_world = math::matrix4x4::scaled(transform.matrix, half_size);

      auto bounds_min = math::vector3{infinity, infinity, infinity};
      auto bounds_max = math::vector3{-infinity, -infinity, -infinity};

      for (auto corner = 0u; corner < 8u; ++corner) {
        const auto local = math::vector4{(corner & 1u) != 0u ? 1.0f : -1.0f, (corner & 2u) != 0u ? 1.0f : -1.0f, (corner & 4u) != 0u ? 1.0f : -1.0f, 1.0f};
        const auto world = math::vector3{volume_to_world * local};

        bounds_min = math::vector3::min(bounds_min, world);
        bounds_max = math::vector3::max(bounds_max, world);
      }

      data.world_to_volume = math::matrix4x4::inverted(volume_to_world);
      data.bounds_min = math::vector4{bounds_min, volume.density};
      data.bounds_max = math::vector4{bounds_max, std::max(volume.height_falloff, 0.0f)};
    }

    packet.fog_volumes.push_back(data);
  }
}

auto scene_renderer_module::_gather_reflection_probes(render_packet& packet) -> void {
  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  struct sorted_probe {
    std::int32_t importance;
    std::float_t volume;
    math::uuid id;
    probe_data data;
  }; // struct sorted_probe

  auto probes = std::vector<sorted_probe>{};

  for (auto&& [entity, transform, probe, id] : scene.query<scenes::world_transform, scenes::reflection_probe, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    if (!probe.baked.is_valid() || !assets_module.is_resident(probe.baked)) {
      continue;
    }

    const auto& environment = *probe.baked;

    if (environment.irradiance_index() == assets::environment_map::invalid_index || environment.prefiltered_index() == assets::environment_map::invalid_index) {
      continue;
    }

    const auto box = reflection_probe_box(transform.matrix);
    const auto extents = math::vector3{std::max(probe.box_extents.x(), 0.001f), std::max(probe.box_extents.y(), 0.001f), std::max(probe.box_extents.z(), 0.001f)};

    auto data = probe_data{};
    data.world_to_box = math::matrix4x4::inverted_affine(box);
    data.center = math::vector4{math::vector3{box[3]}, std::max(probe.blend_distance, 0.0f)};
    data.axis_x = math::vector4{math::vector3{box[0]} * extents.x(), std::max(probe.intensity, 0.0f)};
    data.axis_y = math::vector4{math::vector3{box[1]} * extents.y(), probe.box_projection ? 1.0f : 0.0f};
    data.axis_z = math::vector4{math::vector3{box[2]} * extents.z(), 0.0f};
    data.extents = math::vector4{extents, 0.0f};
    data.irradiance_index = environment.irradiance_index();
    data.prefiltered_index = environment.prefiltered_index();
    data.prefiltered_mip_count = environment.prefiltered_mip_count();

    probes.push_back(sorted_probe{probe.importance, extents.x() * extents.y() * extents.z(), static_cast<math::uuid>(id), data});
  }

  // A smaller box at equal importance is the more specific one, like a room inside a courtyard's probe.
  std::ranges::sort(probes, [](const sorted_probe& lhs, const sorted_probe& rhs) {
    if (lhs.importance != rhs.importance) {
      return lhs.importance > rhs.importance;
    }

    if (lhs.volume != rhs.volume) {
      return lhs.volume < rhs.volume;
    }

    return lhs.id < rhs.id;
  });

  packet.probes.reserve(probes.size());

  for (const auto& entry : probes) {
    packet.probes.push_back(entry.data);
  }
}

auto scene_renderer_module::_ensure_scene_capacity(const render_packet& packet) -> void {
  if (grow_capacity(_transform_slot_capacity, packet.transforms.size())) {
    create_slotted_buffer(_transform_buffer, _transform_addresses, sizeof(transform_data), _transform_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Instance Transforms");
  }

  if (grow_capacity(_probe_slot_capacity, packet.probes.size())) {
    create_slotted_buffer(_probe_buffer, _probe_addresses, sizeof(probe_data), _probe_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Reflection Probes");
  }

  if (grow_capacity(_decal_slot_capacity, packet.decals.size())) {
    create_slotted_buffer(_decal_buffer, _decal_addresses, sizeof(decal_data), _decal_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Decals");
  }

  if (grow_capacity(_local_shadow_view_slot_capacity, packet.local_shadow_views.size())) {
    create_slotted_buffer(_local_shadow_view_buffer, _local_shadow_view_addresses, sizeof(local_shadow_view), _local_shadow_view_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::host_write, "Local Shadow Views");
  }
}

auto scene_renderer_module::_upload_scene(render_context& context) -> scene_frame {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();

  const auto& packet = *context.packet;

  // _ensure_scene_capacity sized every per-slot region for this packet.
  const auto light_count = std::min(static_cast<std::uint32_t>(packet.lights.size()), light_capacity);

  if (light_count > 0u) {
    auto& light_buffer = registry.get<graphics::buffer>(_light_buffer);

    light_buffer.write(packet.lights.data(), light_count * memory::stride_v<light_data>, context.slot * light_capacity * memory::stride_v<light_data>);
  }

  const auto instance_count = static_cast<std::uint32_t>(packet.transforms.size());

  if (instance_count > 0u) {
    auto& transform_buffer = registry.get<graphics::buffer>(_transform_buffer);

    SBX_PROFILE_SCOPE("scene_renderer_module::write_transforms");

    transform_buffer.write(packet.transforms.data(), instance_count * sizeof(transform_data), context.slot * _transform_slot_capacity * sizeof(transform_data));
  }

  const auto& local_shadow_views = packet.local_shadow_views;

  if (!local_shadow_views.empty()) {
    auto& local_shadow_view_buffer = registry.get<graphics::buffer>(_local_shadow_view_buffer);

    local_shadow_view_buffer.write(local_shadow_views.data(), local_shadow_views.size() * sizeof(local_shadow_view), context.slot * _local_shadow_view_slot_capacity * sizeof(local_shadow_view));
  }

  const auto& decals = packet.decals;

  if (!decals.empty()) {
    auto& decal_buffer = registry.get<graphics::buffer>(_decal_buffer);

    decal_buffer.write(decals.data(), decals.size() * sizeof(decal_data), context.slot * _decal_slot_capacity * sizeof(decal_data));
  }

  const auto& fog_volumes = packet.fog_volumes;

  if (!fog_volumes.empty()) {
    auto& fog_volume_buffer = registry.get<graphics::buffer>(_fog_volume_buffer);

    fog_volume_buffer.write(fog_volumes.data(), fog_volumes.size() * sizeof(fog_volume_data), context.slot * max_fog_volumes * sizeof(fog_volume_data));
  }

  const auto& probes = packet.probes;

  if (!probes.empty()) {
    auto& probe_buffer = registry.get<graphics::buffer>(_probe_buffer);

    probe_buffer.write(probes.data(), probes.size() * sizeof(probe_data), context.slot * _probe_slot_capacity * sizeof(probe_data));
  }

  const auto joint_count = static_cast<std::uint32_t>(packet.joint_matrices.size());

  if (joint_count > 0u) {
    auto& joint_palette_buffer = registry.get<graphics::buffer>(_joint_palette_buffer);

    joint_palette_buffer.write(packet.joint_matrices.data(), joint_count * sizeof(math::matrix4x4), context.slot * _joint_palette_slot_capacity * sizeof(math::matrix4x4));
  }

  context.transform_address = _transform_addresses[context.slot];
  context.joint_palette_address = _joint_palette_addresses[context.slot];
  context.instance_count = instance_count;
  context.sampler_index = _sampler_index;
  context.clamp_sampler_index = _clamp_sampler_index;
  context.show_grid = _grid_enabled && !_capture_face;
  context.wireframe = _wireframe_enabled && !_capture_face;
  context.is_capture = _capture_face.has_value();

  const auto particle_write_index = static_cast<std::uint32_t>(context.frame_index % 2u);

  context.particle_additive_particles_address = _particle_pool_additive->particles_address();
  context.particle_additive_alive_list_address = _particle_pool_additive->alive_list_address(particle_write_index);
  context.particle_additive_emitters_address = _particle_pool_additive->emitter_instances_address(context.slot);
  context.particle_additive_draw_args = _particle_pool_additive->draw_args();

  context.particle_alpha_particles_address = _particle_pool_alpha_blend->particles_address();
  context.particle_alpha_alive_list_address = _particle_pool_alpha_blend->alive_list_address(particle_write_index);
  context.particle_alpha_emitters_address = _particle_pool_alpha_blend->emitter_instances_address(context.slot);
  context.particle_alpha_draw_args = _particle_pool_alpha_blend->draw_args();

  return scene_frame{
    .light_address = _light_addresses[context.slot],
    .light_count = light_count,
    .directional_light_count = std::min(packet.directional_light_count, light_count),
    .local_shadow_view_address = _local_shadow_view_addresses[context.slot],
    .local_shadow_view_count = static_cast<std::uint32_t>(local_shadow_views.size()),
    .local_shadow_atlas_index = _local_shadow_atlas_index,
    .decal_address = _decal_addresses[context.slot],
    .decal_count = static_cast<std::uint32_t>(decals.size()),
    .fog_volume_address = _fog_volume_addresses[context.slot],
    .fog_volume_count = static_cast<std::uint32_t>(fog_volumes.size()),
    .probe_address = _probe_addresses[context.slot],
    .probe_count = static_cast<std::uint32_t>(probes.size()),
    .shadow_sampler_index = _shadow_sampler_index,
    .is_shadow_cascade_debug_enabled = _shadow_cascade_debug_enabled
  };
}

} // namespace sbx::render
