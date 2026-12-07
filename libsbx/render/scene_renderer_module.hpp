// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_SCENE_RENDERER_MODULE_HPP_
#define LIBSBX_RENDER_SCENE_RENDERER_MODULE_HPP_

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/core/module.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/graphics/devices/swapchain.hpp>

#include <libsbx/graphics/graphics_module.hpp>

#include <libsbx/graphics/pipeline/graphics_pipeline.hpp>

#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>

#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/particles/components.hpp>

#include <libsbx/render/render_packet.hpp>
#include <libsbx/render/render_pass.hpp>
#include <libsbx/render/render_graph.hpp>
#include <libsbx/render/presentation_module.hpp>
#include <libsbx/render/scene_renderer.hpp>
#include <libsbx/render/compositor.hpp>
#include <libsbx/render/particles/particle_pool.hpp>
#include <libsbx/render/probes/cubemap_capture.hpp>

namespace sbx::render {

/**
 * @brief Renders the active scene into an offscreen final_image every frame; knows nothing about the swapchain or ImGui.
 *
 * prepare() (main thread) extracts the scene into a render_packet; record(), possibly on the render thread, never touches the ECS.
 */
class scene_renderer_module final : public utility::noncopyable, public scene_renderer {

public:

  using dependencies = core::dependency_list<graphics::graphics_module, assets::assets_module, scenes::scenes_module, presentation_module>;

  scene_renderer_module();

  ~scene_renderer_module();

  auto prepare() -> void override;

  auto record(graphics::command_buffer& command_buffer, math::vector2u extent) -> void override;

  /**
   * @brief Queues a cubemap capture of the scene from @p position, rendered one face per frame in place of the normal view, without the grid, debug draw or selection outline.
   *
   * The scene keeps simulating meanwhile, and the viewport shows the faces while they render.
   *
   * @param position The capture point.
   * @param resolution Each face's side in pixels.
   * @param near_plane The faces' near plane.
   * @param far_plane The faces' far plane.
   * @param on_complete Called on the main thread with the linear HDR faces, once all six are back from the GPU.
   */
  auto request_cubemap_capture(const math::vector3& position, std::uint32_t resolution, std::float_t near_plane, std::float_t far_plane, cubemap_capture_callback on_complete) -> void;

  /** @brief Whether a requested cubemap capture hasn't completed yet. */
  [[nodiscard]] auto is_capturing() const noexcept -> bool {
    return !_capture_jobs.empty();
  }

  /**
   * @brief The final tonemapped image; the editor samples it for its Viewport panel.
   *
   * @return The image.
   */
  [[nodiscard]] auto final_image() const noexcept -> graphics::image_handle {
    return _final_image;
  }

  /**
   * @brief final_image's bindless sampled-image index.
   *
   * @return The index.
   */
  [[nodiscard]] auto final_image_index() const noexcept -> std::uint32_t {
    return _final_image_index;
  }

  /**
   * @brief The general-purpose material sampler's bindless index, also used for final_image.
   *
   * @return The index.
   */
  [[nodiscard]] auto sampler_index() const noexcept -> std::uint32_t {
    return _sampler_index;
  }

  /**
   * @brief Whether the last record() rendered anything; final_image is stale or unwritten otherwise.
   *
   * @return True if a camera was present.
   */
  [[nodiscard]] auto has_rendered() const noexcept -> bool {
    return _has_rendered;
  }

  /**
   * @brief Whether the last record() drew the shadow cascades, the only time shadow_map_preview_view() is safe to sample.
   *
   * @return True if shadows were rendered.
   */
  [[nodiscard]] auto has_rendered_shadows() const noexcept -> bool {
    return _has_rendered_shadows;
  }

  /**
   * @brief A grayscale-swizzled view of a cascade's depth map, for ImGui.
   *
   * @param cascade The cascade index.
   *
   * @return The image view.
   */
  [[nodiscard]] auto shadow_map_preview_view(std::uint32_t cascade) const noexcept -> VkImageView {
    return _shadow_map_preview_views[cascade];
  }

  /** @brief A grayscale-swizzled view of the spot/point light shadow atlas, for ImGui. */
  [[nodiscard]] auto local_shadow_atlas_preview_view() const noexcept -> VkImageView {
    return _local_shadow_atlas_preview_view;
  }

  struct local_shadow_stats {
    std::uint32_t tile_count{0u};
    std::uint32_t rendered_count{0u}; // the rest were reused from the previous frame
  }; // struct local_shadow_stats

  /**
   * @brief Triangles the camera view drew per mesh detail level, read back from the GPU's cull results a few frames late.
   *
   * @return Level 0 (full detail) first.
   */
  [[nodiscard]] auto last_lod_triangles() const -> std::array<std::uint64_t, max_lod_levels> {
    auto result = std::array<std::uint64_t, max_lod_levels>{};

    for (auto level = std::size_t{0u}; level < max_lod_levels; ++level) {
      result[level] = _lod_triangles[level].load(std::memory_order_relaxed);
    }

    return result;
  }

  /** @brief Camera-view instances the occlusion cull found hidden behind the depth pyramid, read back a few frames late; 0 with occlusion culling off. */
  [[nodiscard]] auto last_occlusion_culled() const noexcept -> std::uint32_t {
    return _occlusion_culled.load(std::memory_order_relaxed);
  }

  /** @brief How many spot/point light shadow tiles the last built frame had, and how many it redraws. */
  [[nodiscard]] auto last_local_shadow_stats() const noexcept -> const local_shadow_stats& {
    return _local_shadow_stats;
  }

  /**
   * @brief Shows or hides the world-space reference grid. Off by default; the editor turns it on.
   *
   * @param enabled Whether to draw the grid.
   */
  auto set_grid_enabled(bool enabled) -> void;

  auto grid_enabled() const -> bool;

  /**
   * @brief Draws opaque geometry as wireframe, for runtime debugging. Off by default.
   *
   * @param enabled Whether to draw wireframe.
   */
  auto set_wireframe_enabled(bool enabled) -> void;

  auto wireframe_enabled() const -> bool;

  /**
   * @brief Outlines these nodes' meshes, and their descendants', on top of the scene. Empty by default; the editor sets its selection while editing.
   *
   * @param ids The selected nodes.
   */
  auto set_selected_nodes(std::span<const math::uuid> ids) -> void;

  /**
   * @brief Tints lit surfaces by the shadow cascade they sample (red, green, blue, yellow; untinted beyond the shadow distance).
   *
   * @param enabled Whether to tint.
   */
  auto set_shadow_cascade_debug_enabled(bool enabled) -> void;

  auto shadow_cascade_debug_enabled() const -> bool;

  /** @brief Discards every live GPU-path particle immediately, e.g. when play mode stops. */
  auto reset_particles() -> void;

  /** @brief Draw-call and instance counts per category from the last prepare(), for the Statistics panel. */
  struct draw_category_stats {
    std::uint32_t draw_calls{0u};
    std::uint32_t instance_count{0u};
  }; // struct draw_category_stats

  struct draw_stats {
    draw_category_stats opaque{};
    draw_category_stats transparent{};
    draw_category_stats shadow{};
  }; // struct draw_stats

  [[nodiscard]] auto last_draw_stats() const noexcept -> const draw_stats& {
    return _last_draw_stats;
  }

  /**
   * @brief Per-pass GPU timings, always max_frames_in_flight frames stale.
   *
   * @return The timings.
   */
  [[nodiscard]] auto pass_timings() const noexcept -> std::span<const pass_gpu_timing> {
    return _graph.pass_timings();
  }

  [[nodiscard]] auto pipeline_stats() const noexcept -> const render::pipeline_statistics& {
    return _graph.pipeline_stats();
  }

  [[nodiscard]] auto total_gpu_time_ms() const noexcept -> std::float_t {
    return _graph.total_gpu_time_ms();
  }

  /** @brief The MSAA sample count the targets and pipelines are built with: the project's setting, clamped to what the device supports. */
  [[nodiscard]] auto sample_count() const noexcept -> graphics::samples {
    return _sample_count;
  }

private:

  inline static constexpr auto light_capacity = std::uint32_t{256u};
  // Lights, decals and probes of every cluster together; mirrors cull_lights.slang's max_cluster_indices.
  inline static constexpr auto cluster_index_capacity = std::uint32_t{131072u};

  // Totals across every skinned instance per frame; overflow isn't drawn.
  inline static constexpr auto joint_palette_capacity = std::uint32_t{4096u};
  inline static constexpr auto skin_scratch_vertex_capacity = std::uint32_t{65536u};

  auto _ensure_resources() -> void;

  auto _resize_targets(const math::vector2u extent) -> void;

  [[nodiscard]] auto _requested_sample_count() const -> graphics::samples;

  auto _build_graph() -> void;

  // Picks up a changed MSAA setting: rebuilds every pass so pipelines match the new count, and forces the targets to be recreated.
  auto _apply_sample_count() -> void;

  [[nodiscard]] auto _build_graph_resources() const -> graph_resources;

  auto _prepare_frame(render_context& context) -> void;

  /**
   * @brief Grows the per-frame buffers whose size depends on the scene (transforms, the cull pools, the local shadow views) to fit @p packet, recompiling the graph if a graph-tracked buffer was replaced.
   *
   * @param packet The frame about to be recorded.
   */
  auto _ensure_frame_capacity(const render_packet& packet) -> void;

  /**
   * @brief Collects every active decal into @p packet, in sort order.
   *
   * @param packet The packet being built.
   */
  auto _gather_decals(render_packet& packet) -> void;

  /**
   * @brief Collects every active reflection probe with a resident bake into @p packet, most important first.
   *
   * @param packet The packet being built.
   */
  auto _gather_reflection_probes(render_packet& packet) -> void;

  /** @brief Hands the front capture job its faces once all six are recorded, then picks the face this frame renders, if any. */
  auto _advance_capture() -> void;

  /**
   * @brief Copies this frame's resolved HDR color into the capture readback buffer, at the face it rendered.
   *
   * @param command_buffer The frame's command buffer, after the graph executed.
   */
  auto _record_capture_copy(graphics::command_buffer& command_buffer) -> void;

  /** @brief Replaces the occlusion visibility buffer (retiring the old one) with one of _occlusion_visibility_capacity flags. */
  auto _create_occlusion_visibility_buffer() -> void;

  /**
   * @brief Picks the spot lights that get a shadow tile this frame and packs their tiles into the local shadow atlas.
   *
   * Shadow-casting lights whose range touches the camera frustum compete by `intensity * range / distance`; the best are taken while their tiles' total area fits the atlas, then shelf-packed largest first.
   * Fills packet.local_shadow_views and _spot_shadow_indices; runs before any instanced command reserves culled space per cull view.
   *
   * @param scene The scene.
   * @param packet The packet being built; its camera must already be set.
   */
  auto _select_local_shadows(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Marks which local shadow tiles must be redrawn: a tile is reused when its view, atlas rect and every caster its light can reach are unchanged since last frame.
   *
   * Instanced casters count for every light; a skinned caster in range redraws the tile every frame.
   *
   * @param packet The finished packet; fills local_shadow_dirty.
   */
  auto _update_local_shadow_cache(render_packet& packet) -> void;

  /**
   * @brief Builds the next frame's packet from the active scene by running each extraction step in order.
   *
   * @return The packet, its storage recycled from the previous one.
   */
  [[nodiscard]] auto _build_packet() -> render_packet;

  /**
   * @brief Fills the camera, viewport, debug draw and canvas lists, the camera's skybox and post processing, and the frame times; a cubemap capture face overrides the camera.
   *
   * @param scene The active scene.
   * @param packet The packet being built.
   */
  auto _extract_camera(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Whether a node or any of its ancestors is selected, so selecting a parent outlines its whole subtree.
   *
   * @param scene The active scene.
   * @param entity The node's entity.
   *
   * @return True if outlined.
   */
  [[nodiscard]] auto _is_selected(scenes::scene& scene, ecs::entity entity) const -> bool;

  /**
   * @brief Batches unskinned mesh renderers into opaque buckets by mesh, submesh, material and LOD bias, and emits their opaque, shadow caster, transparent and selected commands.
   *
   * @param scene The active scene.
   * @param packet The packet being built.
   */
  auto _extract_static_meshes(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Emits one command per submesh of every instanced mesh renderer, reserving culled pool space per cull view; needs the local shadow views chosen.
   *
   * @param scene The active scene.
   * @param packet The packet being built.
   */
  auto _extract_instanced(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Emits the skinning dispatches and per-submesh commands of every posed skinned mesh, within this frame's skin scratch buffer.
   *
   * @param scene The active scene.
   * @param packet The packet being built.
   */
  auto _extract_skinned(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Fills the light list: directional lights first (the shadow caster at the front), then point and spot lights with their shadow tile indices.
   *
   * @param scene The active scene.
   * @param packet The packet being built; its local shadows must be selected.
   */
  auto _extract_lights(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Buckets CPU particles into billboard, mesh and trail commands, snapshots GPU emitters, and ticks the GPU particle pools.
   *
   * @param scene The active scene.
   * @param packet The packet being built; its camera and delta time must be set.
   */
  auto _extract_particles(scenes::scene& scene, render_packet& packet) -> void;

  /**
   * @brief Lays out every command list's culled output per view, assigns occlusion flags, and marks which local shadow tiles must redraw.
   *
   * @param packet The packet being built; every command list must be complete.
   */
  auto _layout_cull_views(render_packet& packet) -> void;

  // GPU-path emitters: claims or keeps alive the emitter's pool slot and appends a snapshot if it is playing. Runs at render cadence.
  auto _extract_gpu_particle_emitter(render_packet& packet, const assets::particle_emitter& config, particles::particle_emitter& runtime, const particles::particle_effect& instance, const math::matrix4x4& world, std::float_t delta_time) -> void;

  struct draw_bucket {
    assets::mesh_handle mesh{};
    std::uint32_t submesh_index{0u};
    assets::material_handle material{};
    std::uint32_t pipeline_id{0u};
    std::float_t lod_bias{1.0f};
    std::vector<transform_data> transforms{};
  }; // struct draw_bucket

  // Builds or replaces the GPU instance buffer of every instanced_mesh_renderer whose data changed. Render idle only.
  auto _sync_instance_buffers() -> void;

  struct billboard_key_hash {
    auto operator()(const std::pair<std::uint32_t, assets::emitter_blend_mode>& key) const noexcept -> std::size_t {
      auto seed = std::hash<std::uint32_t>{}(key.first);
      utility::hash_combine(seed, key.second);
      return seed;
    }
  }; // struct billboard_key_hash

  struct particle_mesh_key {
    mesh_key key;
    assets::emitter_blend_mode blend_mode;

    auto operator==(const particle_mesh_key& other) const -> bool {
      return key == other.key && blend_mode == other.blend_mode;
    }

    auto operator<(const particle_mesh_key& other) const -> bool {
      if (key < other.key) {
        return true;
      }

      if (other.key < key) {
        return false;
      }

      return blend_mode < other.blend_mode;
    }
  }; // struct particle_mesh_key

  struct particle_mesh_key_hash {
    auto operator()(const particle_mesh_key& value) const noexcept -> std::size_t {
      auto seed = mesh_key_hash{}(value.key);
      utility::hash_combine(seed, value.blend_mode);
      return seed;
    }
  }; // struct particle_mesh_key_hash

  struct particle_mesh_bucket {
    assets::mesh_handle mesh;
    std::uint32_t submesh_index{0u};
    assets::material_handle material;
    assets::emitter_blend_mode blend_mode{};
    std::vector<particle_mesh_instance> instances;
  }; // struct particle_mesh_bucket

  struct transparent_entry {
    assets::mesh_handle mesh{};
    std::uint32_t submesh_index{0u};
    assets::material_handle material{};
    std::uint32_t pipeline_id{0u};
    transform_data transform{};
  }; // struct transparent_entry

  render_packet _work_packet{};
  bool _has_rendered{false};

  struct capture_job {
    math::vector3 position;
    std::uint32_t resolution;
    std::float_t near_plane;
    std::float_t far_plane;
    cubemap_capture_callback on_complete;
  }; // struct capture_job

  // The front job is the one rendering: _capture_next_face faces of it are recorded, and this frame renders _capture_face if set.
  std::deque<capture_job> _capture_jobs{};
  std::uint32_t _capture_next_face{0u};
  std::optional<std::uint32_t> _capture_face{};

  // Six faces of RGBA16F, filled by copies of the resolved HDR color.
  graphics::buffer_handle _capture_readback_buffer{};
  std::uint32_t _capture_readback_resolution{0u};

  // Reused across frames to avoid reallocating; buckets left empty by the previous build are pruned.
  std::unordered_map<mesh_key, draw_bucket, mesh_key_hash> _opaque_buckets{};
  std::vector<std::pair<mesh_key, const draw_bucket*>> _ordered_opaque_buckets{};
  std::vector<transparent_entry> _transparent_entries{};
  std::vector<transparent_entry> _selected_entries{};

  // GPU instance buffers by the instanced_mesh_renderer::data they were built from, so copies sharing that data share one buffer.
  std::unordered_map<const void*, std::weak_ptr<const scenes::instance_buffer>> _instance_buffers_by_data{};

  // CPU particle buckets, reused the same way.
  std::unordered_map<std::pair<std::uint32_t, assets::emitter_blend_mode>, std::vector<particle_billboard_instance>, billboard_key_hash> _billboard_buckets{};
  std::unordered_map<particle_mesh_key, particle_mesh_bucket, particle_mesh_key_hash> _particle_mesh_buckets{};
  std::vector<std::pair<particle_mesh_key, const particle_mesh_bucket*>> _ordered_particle_mesh_buckets{};
  std::unordered_map<assets::emitter_blend_mode, std::vector<trail_vertex>> _trail_buckets{};

  std::unordered_set<math::uuid> _selected_nodes{};

  draw_stats _last_draw_stats{};

  std::uint32_t _sampler_index{0u};
  std::uint32_t _clamp_sampler_index{0u};
  std::uint32_t _shadow_sampler_index{0u};
  bool _grid_enabled{false};
  bool _wireframe_enabled{false};
  bool _shadow_cascade_debug_enabled{false};
  bool _has_rendered_shadows{false};
  std::array<VkImageView, shadow_cascade_count> _shadow_map_preview_views{};

  graphics::image_handle _depth_image{};
  // Single-sample resolve of _depth_image, sampled by the shader graph Scene Depth node.
  graphics::image_handle _scene_depth_image{};
  std::uint32_t _scene_depth_index{0u};
  // Half-resolution ambient occlusion targets: raw, then blurred (the one lighting reads).
  graphics::image_handle _ambient_occlusion_raw_image{};
  graphics::image_handle _ambient_occlusion_image{};
  std::uint32_t _ambient_occlusion_raw_index{0u};
  std::uint32_t _ambient_occlusion_index{0u};
  std::uint32_t _ambient_occlusion_raw_storage_index{0xFFFFFFFFu};
  std::uint32_t _ambient_occlusion_storage_index{0xFFFFFFFFu};
  graphics::image_handle _color_image{};
  graphics::image_handle _color_msaa_image{};
  std::uint32_t _color_index{0u};

  graphics::image_handle _accum_image{};
  graphics::image_handle _accumulator_msaa_image{};
  std::uint32_t _accumulator_index{0u};
  graphics::image_handle _revealage_image{};
  graphics::image_handle _revealage_msaa_image{};
  std::uint32_t _revealage_index{0u};

  // bloom_pass's private mip chains; tonemap_pass only needs _bloom_upsample_index.
  graphics::image_handle _bloom_downsample_image{};
  graphics::image_handle _bloom_upsample_image{};
  std::uint32_t _bloom_upsample_index{0u};

  // selection_outline_pass: selected geometry (with its own depth) and the jump flood ping-pong pair.
  graphics::image_handle _selection_mask_image{};
  graphics::image_handle _selection_depth_image{};
  std::uint32_t _selection_mask_index{0u};
  std::array<graphics::image_handle, 2u> _jump_flood_images{};
  std::array<std::uint32_t, 2u> _jump_flood_indices{};

  // The extent the render targets were last sized to. Render thread only; the main thread reads scenes_module::view().target_extent.
  math::vector2u _target_extent{};
  graphics::samples _sample_count{graphics::samples::count_1};
  graphics::samples _target_sample_count{graphics::samples::count_1};

  render_graph _graph{};

  graphics::image_handle _ldr_image{};
  std::uint32_t _ldr_index{0u};

  graphics::image_handle _final_image{};
  std::uint32_t _final_image_index{0u};

  graphics::buffer_handle _frame_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _frame_addresses{};

  graphics::buffer_handle _light_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _light_addresses{};

  // These buffers hold one region per frame slot, *_slot_capacity elements each, and grow (never shrink) to fit the scene; see _ensure_frame_capacity.
  graphics::buffer_handle _transform_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _transform_addresses{};
  std::size_t _transform_slot_capacity{4096u};

  // frustum_cull_pass output, consumed by the depth and shadow passes and opaque_pass instead of _transform_buffer: per slot, one block per cull view.
  graphics::buffer_handle _culled_indirect_args_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _culled_indirect_args_addresses{};
  std::size_t _culled_indirect_args_slot_capacity{4096u};

  graphics::buffer_handle _culled_transform_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _culled_transform_addresses{};
  std::size_t _culled_transform_slot_capacity{16384u};

  graphics::buffer_handle _instanced_culled_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _instanced_culled_addresses{};
  std::size_t _instanced_culled_slot_capacity{65536u};

  // Local light shadow tiles (view-projection, atlas rect, bias), read through frame_data.local_shadow_views.
  graphics::buffer_handle _local_shadow_view_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _local_shadow_view_addresses{};
  std::size_t _local_shadow_view_slot_capacity{64u};

  // render_packet::decals, read through frame_data.decals.
  graphics::buffer_handle _decal_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _decal_addresses{};
  std::size_t _decal_slot_capacity{64u};

  // render_packet::probes, read through frame_data.probes.
  graphics::buffer_handle _probe_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _probe_addresses{};
  std::size_t _probe_slot_capacity{32u};

  // Written by the CPU every frame; one region per frame in flight so the previous frame's GPU read doesn't race.
  graphics::buffer_handle _joint_palette_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _joint_palette_addresses{};

  // Written by skin_pass and read by the geometry passes; one region per frame slot, as the previous frame may still read its region.
  graphics::buffer_handle _skin_scratch_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _skin_scratch_addresses{};

  graphics::buffer_handle _cluster_aabb_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_aabb_addresses{};

  graphics::buffer_handle _cluster_range_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_range_addresses{};

  graphics::buffer_handle _cluster_light_index_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_light_index_addresses{};

  graphics::buffer_handle _cluster_counter_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_counter_addresses{};

  std::array<graphics::image_handle, shadow_cascade_count> _shadow_map_images{};
  std::array<std::uint32_t, shadow_cascade_count> _shadow_map_indices{};

  graphics::image_handle _local_shadow_atlas_image{};
  std::uint32_t _local_shadow_atlas_index{0u};

  // Per spot / point light in query order: its first index into render_packet::local_shadow_views, or 0xFFFFFFFF.
  std::vector<std::uint32_t> _spot_shadow_indices{};
  std::vector<std::uint32_t> _point_shadow_indices{};

  // Per local shadow view: its light's position and range, the sphere whose casters decide whether the tile changed.
  std::vector<math::vector4> _local_shadow_bounds{};

  // The content keys of the tiles the atlas holds after the last built frame; a tile whose key is in here isn't redrawn.
  std::unordered_set<std::uint64_t> _local_shadow_keys{};
  local_shadow_stats _local_shadow_stats{};

  VkImageView _local_shadow_atlas_preview_view{VK_NULL_HANDLE};

  // Occlusion culling's depth pyramid: one sampled index for the whole chain, one storage view and index per level.
  graphics::image_handle _hiz_image{};
  std::uint32_t _hiz_index{0u};
  std::array<VkImageView, hiz_mip_count> _hiz_mip_views{};
  std::array<std::uint32_t, hiz_mip_count> _hiz_storage_indices{};

  // Per camera-view instance: whether the last late cull saw it (see render_packet::occlusion_instance_count).
  graphics::buffer_handle _occlusion_visibility_buffer{};
  graphics::buffer::address_type _occlusion_visibility_address{0u};
  std::size_t _occlusion_visibility_capacity{65536u};

  // Per frame slot: how many instances the late cull hid, read back like the LOD stats.
  graphics::buffer_handle _occlusion_counter_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _occlusion_counter_addresses{};
  std::atomic<std::uint32_t> _occlusion_culled{0u};

  // One camera-view indirect arg a frame slot drew: where it sits in the args buffer and what one instance of it costs.
  struct lod_stat_entry {
    std::size_t args_index;
    std::uint32_t level;
    std::uint32_t triangles_per_instance;
  }; // struct lod_stat_entry

  // Per frame slot, the camera-view args it wrote; read back when the slot comes around again, since that frame has finished by then.
  std::array<std::vector<lod_stat_entry>, graphics::swapchain::max_frames_in_flight> _lod_stat_layouts{};

  // Written on the render thread, read by the editor on the main thread.
  std::array<std::atomic<std::uint64_t>, max_lod_levels> _lod_triangles{};

  // GPU-path particle pools, one per blend mode. unique_ptr because they are built after _ensure_resources() and passes keep references to them.
  std::unique_ptr<particle_pool> _particle_pool_additive{};
  std::unique_ptr<particle_pool> _particle_pool_alpha_blend{};

}; // class scene_renderer_module

} // namespace sbx::render

#endif // LIBSBX_RENDER_SCENE_RENDERER_MODULE_HPP_
