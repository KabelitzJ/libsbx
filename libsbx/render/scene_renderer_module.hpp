// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_SCENE_RENDERER_MODULE_HPP_
#define LIBSBX_RENDER_SCENE_RENDERER_MODULE_HPP_

#include <array>
#include <cstdint>
#include <deque>
#include <limits>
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
#include <libsbx/render/render_view.hpp>

namespace sbx::render {

/** @brief One view's cost in the last frame it was read back. */
struct view_statistics {
  math::uuid camera{math::uuid::nil()}; // nil for the editor's camera
  math::vector2u extent{0u, 0u};
  bool has_target{false};
  std::float_t gpu_time_ms{0.0f};
  pipeline_statistics pipeline{};
}; // struct view_statistics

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
   * @brief The screen output: every screen camera's image in its viewport rectangle, with the screen canvases on top; the editor samples it for its Viewport panel.
   *
   * @return The image.
   */
  [[nodiscard]] auto final_image() const noexcept -> graphics::image_handle {
    return _output_image;
  }

  /**
   * @brief final_image's bindless sampled-image index.
   *
   * @return The index.
   */
  [[nodiscard]] auto final_image_index() const noexcept -> std::uint32_t {
    return _output_image_index;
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
   * @brief Whether the screen output holds a rendered frame; final_image is unwritten otherwise.
   *
   * @return True if any screen camera rendered.
   */
  [[nodiscard]] auto has_rendered() const noexcept -> bool {
    return _has_rendered_output;
  }

  /**
   * @brief Whether the last record() drew the shadow cascades, the only time shadow_map_preview_view() is safe to sample.
   *
   * @return True if shadows were rendered.
   */
  [[nodiscard]] auto has_rendered_shadows() const noexcept -> bool {
    return _statistics_view && _statistics_view->has_rendered_shadows();
  }

  /**
   * @brief A grayscale-swizzled view of a cascade's depth map, for ImGui.
   *
   * @param cascade The cascade index.
   *
   * @return The image view.
   */
  [[nodiscard]] auto shadow_map_preview_view(std::uint32_t cascade) const noexcept -> VkImageView {
    return _statistics_view ? _statistics_view->shadow_map_preview_view(cascade) : VK_NULL_HANDLE;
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
    return _statistics_view ? _statistics_view->last_lod_triangles() : std::array<std::uint64_t, max_lod_levels>{};
  }

  /** @brief Camera-view instances the occlusion cull found hidden behind the depth pyramid, read back a few frames late; 0 with occlusion culling off. */
  [[nodiscard]] auto last_occlusion_culled() const noexcept -> std::uint32_t {
    return _statistics_view ? _statistics_view->last_occlusion_culled() : 0u;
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
   * @brief Draws an on-demand camera with a target texture on the next frame.
   *
   * @param camera The camera node's id.
   */
  auto request_render(const math::uuid& camera) -> void;

  /**
   * @brief The image the scene view's inset camera rendered into last frame, shader readable.
   *
   * @return The image, or an invalid handle when no inset camera was drawn.
   */
  [[nodiscard]] auto inset_image() const -> graphics::image_handle;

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
    return _statistics_view ? _statistics_view->pass_timings() : std::span<const pass_gpu_timing>{};
  }

  [[nodiscard]] auto pipeline_stats() const noexcept -> const render::pipeline_statistics& {
    return _statistics_view ? _statistics_view->pipeline_stats() : _empty_pipeline_stats;
  }

  [[nodiscard]] auto total_gpu_time_ms() const noexcept -> std::float_t {
    return _statistics_view ? _statistics_view->total_gpu_time_ms() : 0.0f;
  }

  /**
   * @brief The memory the statistics view's volumetric fog volumes take.
   *
   * @return Bytes, 0 before that view has drawn fog.
   */
  [[nodiscard]] auto volumetric_fog_memory() const noexcept -> std::size_t {
    return _statistics_view ? _statistics_view->volumetric_fog_memory() : 0u;
  }

  /**
   * @brief Every view drawn this frame, in recording order, with its GPU time and pipeline statistics.
   *
   * @return The statistics.
   */
  [[nodiscard]] auto per_view_statistics() const -> std::vector<view_statistics>;

  /** @brief The MSAA sample count the targets and pipelines are built with: the project's setting, clamped to what the device supports. */
  [[nodiscard]] auto sample_count() const noexcept -> graphics::samples {
    return _sample_count;
  }

private:

  inline static constexpr auto light_capacity = std::uint32_t{256u};

  auto _ensure_resources() -> void;

  [[nodiscard]] auto _requested_sample_count() const -> graphics::samples;

  // Picks up a changed MSAA setting: rebuilds every pass so pipelines match the new count, and forces the targets to be recreated.
  auto _apply_sample_count() -> void;

  /**
   * @brief Grows the scene-wide per-frame buffers (transforms, local shadow views, decals, probes) to fit @p packet.
   *
   * @param packet The frame about to be recorded.
   */
  auto _ensure_scene_capacity(const render_packet& packet) -> void;

  /**
   * @brief Uploads the frame's scene-wide data once, before any view records, and fills the context's scene-wide fields.
   *
   * @param context The frame's context.
   *
   * @return What every view writes into its frame data.
   */
  [[nodiscard]] auto _upload_scene(render_context& context) -> scene_frame;

  /**
   * @brief Collects every active decal into @p packet, in sort order.
   *
   * @param packet The packet being built.
   */
  auto _gather_decals(render_packet& packet) -> void;

  /**
   * @brief Collects every active fog volume into @p packet, at most max_fog_volumes.
   *
   * @param packet The packet being built.
   */
  auto _gather_fog_volumes(render_packet& packet) -> void;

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

  /** @brief Adds a view for every camera drawing into a target texture this frame. */
  auto _extract_texture_views() -> void;

  /**
   * @brief Copies a view's final image into its camera's target texture, leaving both shader readable.
   *
   * @param command_buffer The frame's command buffer, after the view recorded.
   * @param source The view's final image.
   * @param target The target texture's image.
   */
  auto _record_target_copy(graphics::command_buffer& command_buffer, graphics::image_handle source, graphics::image_handle target) -> void;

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
   * @brief Lists this frame's views (a cubemap capture face, the editor's camera, or every screen camera, each with its rectangle and environment), and fills the debug draw and canvas lists and the frame times.
   *
   * @param scene The active scene.
   * @param packet The packet being built.
   */
  auto _extract_views(scenes::scene& scene, render_packet& packet) -> void;

  /** @brief Gives every view of this frame its render_view, creating the missing ones and retiring the ones no longer drawn. Render idle only. */
  auto _sync_views() -> void;

  /**
   * @brief Creates a view with the renderer's shared resources and the current sample count.
   *
   * @return The view.
   */
  [[nodiscard]] auto _make_view() -> std::unique_ptr<render_view>;

  /**
   * @brief Sizes the screen output image, recompiling its graph when the extent changes.
   *
   * @param extent The screen extent.
   */
  auto _resize_output(math::vector2u extent) -> void;

  /**
   * @brief Composites this frame's views into the screen output, draws the screen canvases on top and leaves it shader-readable.
   *
   * @param base The frame's context, with the scene-wide fields set.
   */
  auto _record_output(const render_context& base) -> void;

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
   * @brief Emits the skinning dispatches and per-submesh commands of every posed skinned mesh, growing the joint palette and skin scratch buffers first if the frame needs more.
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

  /** @brief Loads the unit quad every impostor billboard draws, once. */
  auto _ensure_impostor_quad() -> void;

  // GPU-path emitters: claims or keeps alive the emitter's pool slot and appends a snapshot if it is playing. Runs at render cadence.
  auto _extract_gpu_particle_emitter(render_packet& packet, const assets::particle_emitter& config, particles::particle_emitter& runtime, const particles::particle_effect& instance, const math::matrix4x4& world, std::uint8_t layer, std::float_t delta_time) -> void;

  struct draw_bucket {
    assets::mesh_handle mesh{};
    std::uint32_t submesh_index{0u};
    assets::material_handle material{};
    std::uint32_t pipeline_id{0u};
    std::float_t lod_bias{1.0f};
    std::uint8_t layer{0u};
    std::vector<transform_data> transforms{};
  }; // struct draw_bucket

  // Builds or replaces the GPU instance buffer of every instanced_mesh_renderer whose data changed. Render idle only.
  auto _sync_instance_buffers() -> void;

  // Billboards batch by texture, blend mode and layer: cameras filter whole commands by layer.
  struct billboard_key {
    std::uint32_t texture_index{0u};
    assets::emitter_blend_mode blend_mode{};
    std::uint8_t layer{0u};

    auto operator==(const billboard_key& other) const -> bool = default;
  }; // struct billboard_key

  struct billboard_key_hash {
    auto operator()(const billboard_key& key) const noexcept -> std::size_t {
      auto seed = std::hash<std::uint32_t>{}(key.texture_index);
      utility::hash_combine(seed, key.blend_mode, key.layer);
      return seed;
    }
  }; // struct billboard_key_hash

  // Trails batch by blend mode and layer.
  struct trail_key {
    assets::emitter_blend_mode blend_mode{};
    std::uint8_t layer{0u};

    auto operator==(const trail_key& other) const -> bool = default;
  }; // struct trail_key

  struct trail_key_hash {
    auto operator()(const trail_key& key) const noexcept -> std::size_t {
      auto seed = std::hash<assets::emitter_blend_mode>{}(key.blend_mode);
      utility::hash_combine(seed, key.layer);
      return seed;
    }
  }; // struct trail_key_hash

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
    std::uint8_t layer{0u};
  }; // struct transparent_entry

  render_packet _work_packet{};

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

  // The built-in plane, drawn by the billboard commands of meshes that have an impostor.
  assets::mesh_handle _impostor_quad{};

  // GPU instance buffers by the instanced_mesh_renderer::data they were built from, so copies sharing that data share one buffer.
  std::unordered_map<const void*, std::weak_ptr<const scenes::instance_buffer>> _instance_buffers_by_data{};

  // CPU particle buckets, reused the same way.
  std::unordered_map<billboard_key, std::vector<particle_billboard_instance>, billboard_key_hash> _billboard_buckets{};
  std::unordered_map<particle_mesh_key, particle_mesh_bucket, particle_mesh_key_hash> _particle_mesh_buckets{};
  std::vector<std::pair<particle_mesh_key, const particle_mesh_bucket*>> _ordered_particle_mesh_buckets{};
  std::unordered_map<trail_key, std::vector<trail_vertex>, trail_key_hash> _trail_buckets{};

  std::unordered_set<math::uuid> _selected_nodes{};

  // On-demand cameras a script asked to draw on the next frame.
  std::unordered_set<math::uuid> _render_requests{};

  draw_stats _last_draw_stats{};

  std::uint32_t _sampler_index{0u};
  std::uint32_t _clamp_sampler_index{0u};
  std::uint32_t _shadow_sampler_index{0u};
  bool _grid_enabled{false};
  bool _wireframe_enabled{false};
  bool _shadow_cascade_debug_enabled{false};
  // These buffers hold one region per frame slot, *_slot_capacity elements each, and grow (never shrink) to fit the scene; see _ensure_scene_capacity.
  graphics::buffer_handle _light_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _light_addresses{};

  graphics::buffer_handle _transform_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _transform_addresses{};
  std::size_t _transform_slot_capacity{4096u};

  // Local light shadow tiles (view-projection, atlas rect, bias), read through frame_data.local_shadow_views.
  graphics::buffer_handle _local_shadow_view_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _local_shadow_view_addresses{};
  std::size_t _local_shadow_view_slot_capacity{64u};

  // render_packet::decals, read through frame_data.decals.
  graphics::buffer_handle _decal_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _decal_addresses{};
  std::size_t _decal_slot_capacity{64u};

  // render_packet::fog_volumes, max_fog_volumes per slot, read through frame_data.volumetric_fog.volumes.
  graphics::buffer_handle _fog_volume_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _fog_volume_addresses{};

  // render_packet::probes, read through frame_data.probes.
  graphics::buffer_handle _probe_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _probe_addresses{};
  std::size_t _probe_slot_capacity{32u};

  // Written by the CPU every frame; one region per frame in flight so the previous frame's GPU read doesn't race.
  // Totals across every skinned instance per frame; both buffers grow when a frame needs more.
  std::size_t _joint_palette_slot_capacity{4096u};
  std::size_t _skin_scratch_slot_capacity{524288u};
  graphics::buffer_handle _joint_palette_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _joint_palette_addresses{};

  // Written by skin_pass and read by the geometry passes; one region per frame slot, as the previous frame may still read its region.
  graphics::buffer_handle _skin_scratch_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _skin_scratch_addresses{};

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

  // GPU-path particle pools, one per blend mode. unique_ptr because they are built after _ensure_resources() and passes keep references to them.
  std::unique_ptr<particle_pool> _particle_pool_additive{};
  std::unique_ptr<particle_pool> _particle_pool_alpha_blend{};

  graphics::samples _sample_count{graphics::samples::count_1};

  // The editor's and a capture face's views are keyed by ids no camera node draws.
  inline static constexpr auto editor_view_key = math::uuid::nil();
  inline static constexpr auto capture_view_key = math::uuid::from_value(std::numeric_limits<math::uuid::value_type>::max());

  struct frame_view {
    math::uuid key{math::uuid::nil()};
    view_packet packet{};
    memory::observer_ptr<render_view> view{};
    graphics::image_handle target{}; // the render texture image copied into after recording
    bool is_offscreen{false}; // drawn for a target texture or the inset, not composited to the screen
  }; // struct frame_view

  /**
   * @brief Adds a view of a scene camera, keyed by its node id.
   *
   * @param camera_node The camera's node.
   * @param rect Where the view draws.
   *
   * @return The added view.
   */
  auto _add_camera_view(scenes::node camera_node, const scenes::pixel_rect& rect) -> frame_view&;

  // This frame's views in recording order: a capture face's alone, or the texture cameras' first, then the editor's or every screen camera by ascending priority.
  std::vector<frame_view> _frame_views{};

  // The view the statistics accessors report: the editor's, the active camera's, or the first one.
  memory::observer_ptr<render_view> _statistics_view{};

  // The view of the scene view's inset camera, if it was drawn this frame.
  memory::observer_ptr<render_view> _inset_view{};

  pipeline_statistics _empty_pipeline_stats{};

  graphics::image_handle _output_image{};
  std::uint32_t _output_image_index{0u};
  math::vector2u _output_extent{0u, 0u};
  // The screen extent prepare() laid this frame's views out in; record() sizes the output to it.
  math::vector2u _work_output_extent{0u, 0u};
  bool _has_rendered_output{false};
  std::vector<screen_view> _screen_views{};

  // Views and the output graph are declared after the particle pools their passes reference, so they're destroyed first.
  render_graph _output_graph{};

  // Keyed by camera node id, or editor_view_key and capture_view_key.
  std::unordered_map<math::uuid, std::unique_ptr<render_view>> _views{};

  // Views no longer drawn, with the frame index after which the device no longer uses them.
  std::vector<std::pair<std::uint64_t, std::unique_ptr<render_view>>> _retired_views{};

}; // class scene_renderer_module

} // namespace sbx::render

#endif // LIBSBX_RENDER_SCENE_RENDERER_MODULE_HPP_
