// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_RENDER_VIEW_HPP_
#define LIBSBX_RENDER_RENDER_VIEW_HPP_

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/math/vector2.hpp>

#include <libsbx/graphics/types.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>

#include <libsbx/render/render_packet.hpp>
#include <libsbx/render/render_pass.hpp>
#include <libsbx/render/render_graph.hpp>
#include <libsbx/render/particles/particle_pool.hpp>

namespace sbx::render {

/**
 * @brief Replaces a buffer with one holding a region per frame slot, retiring the old one, and points each slot's address at its region.
 *
 * @param buffer The buffer to replace; may be invalid.
 * @param addresses Receives each slot's region address.
 * @param element_size The size of one element.
 * @param slot_capacity The elements per slot.
 * @param usage The buffer usage.
 * @param memory The memory usage.
 * @param name The debug name.
 */
auto create_slotted_buffer(graphics::buffer_handle& buffer, std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight>& addresses, std::size_t element_size, std::size_t slot_capacity, graphics::buffer_usage usage, graphics::memory_usage memory, std::string_view name) -> void;

/** @brief The scene-wide resources every view's graph reads or writes; they live as long as the renderer. */
struct view_shared_resources {
  graphics::image_handle local_shadow_atlas{};
  graphics::buffer_handle skin_scratch_buffer{};
  memory::observer_ptr<particle_pool> particle_pool_additive{};
  memory::observer_ptr<particle_pool> particle_pool_alpha_blend{};
}; // struct view_shared_resources

/** @brief This frame's scene-wide data a view writes into its frame data, uploaded once per frame by the renderer. */
struct scene_frame {
  graphics::buffer::address_type light_address{0u};
  std::uint32_t light_count{0u};
  std::uint32_t directional_light_count{0u};
  graphics::buffer::address_type local_shadow_view_address{0u};
  std::uint32_t local_shadow_view_count{0u};
  std::uint32_t local_shadow_atlas_index{0u};
  graphics::buffer::address_type decal_address{0u};
  std::uint32_t decal_count{0u};
  graphics::buffer::address_type fog_volume_address{0u};
  std::uint32_t fog_volume_count{0u};
  graphics::buffer::address_type probe_address{0u};
  std::uint32_t probe_count{0u};
  std::uint32_t shadow_sampler_index{0u};
  bool is_shadow_cascade_debug_enabled{false};
}; // struct scene_frame

/**
 * @brief Everything one camera renders with: its render targets, its cascade shadow maps, its per-frame culling and clustering buffers, and its own render graph.
 *
 * The renderer extracts the scene once per frame and records every view against it.
 * A view only reads its camera through the render_context's view_packet.
 */
class render_view : public utility::noncopyable {

public:

  /**
   * @brief Creates the view's fixed resources and its graph; its targets are created on the first record.
   *
   * @param shared The scene-wide resources the graph uses.
   * @param sample_count The MSAA sample count.
   */
  render_view(const view_shared_resources& shared, graphics::samples sample_count);

  ~render_view();

  /**
   * @brief Adopts a replaced skin scratch buffer and rebuilds the graph, whose barriers name it by handle.
   *
   * The render thread must be idle.
   *
   * @param buffer The new scene-wide skin scratch buffer.
   */
  auto set_skin_scratch_buffer(graphics::buffer_handle buffer) -> void;

  /**
   * @brief Rebuilds the graph for a new MSAA sample count; the targets follow on the next record.
   *
   * The caller must wait for the device first, since in-flight frames still use the old passes.
   *
   * @param sample_count The new sample count.
   */
  auto set_sample_count(graphics::samples sample_count) -> void;

  /**
   * @brief Sizes the targets and per-frame buffers for this frame, before any record.
   *
   * @param packet The frame's packet, whose cull layout sizes the culling buffers.
   * @param extent The size the view renders at.
   */
  auto prepare(const render_packet& packet, math::vector2u extent) -> void;

  /**
   * @brief Writes the view's frame data, runs its graph and leaves the final image shader-readable.
   *
   * @param context The frame's context, with its scene-wide fields and view packet set; the view fills in the rest.
   * @param scene This frame's scene-wide uploads.
   */
  auto record(render_context& context, const scene_frame& scene) -> void;

  /**
   * @brief The MSAA sample count the graph is built for.
   *
   * @return The sample count.
   */
  [[nodiscard]] auto sample_count() const noexcept -> graphics::samples {
    return _sample_count;
  }

  /**
   * @brief The tonemapped result, shader-readable after record.
   *
   * @return The image.
   */
  [[nodiscard]] auto final_image() const noexcept -> graphics::image_handle {
    return _final_image;
  }

  /**
   * @brief The final image's bindless sampled index.
   *
   * @return The index.
   */
  [[nodiscard]] auto final_image_index() const noexcept -> std::uint32_t {
    return _final_image_index;
  }

  /**
   * @brief The resolved HDR color, shader-readable after record.
   *
   * @return The image.
   */
  [[nodiscard]] auto color_image() const noexcept -> graphics::image_handle {
    return _color_image;
  }

  /**
   * @brief Whether the last rendered frame drew the sun's cascades.
   *
   * @return True if a shadow-casting sun was present.
   */
  [[nodiscard]] auto has_rendered_shadows() const noexcept -> bool {
    return _has_rendered_shadows;
  }

  /**
   * @brief A grayscale view of one cascade's shadow map, for the editor.
   *
   * @param cascade The cascade.
   *
   * @return The image view.
   */
  [[nodiscard]] auto shadow_map_preview_view(std::uint32_t cascade) const noexcept -> VkImageView {
    return _shadow_map_preview_views[cascade];
  }

  /**
   * @brief Triangles drawn per detail level by the camera view, read back a few frames late.
   *
   * @return The counts per level.
   */
  [[nodiscard]] auto last_lod_triangles() const -> std::array<std::uint64_t, max_lod_levels>;

  /**
   * @brief Instances occlusion culling hid, read back a few frames late.
   *
   * @return The count.
   */
  [[nodiscard]] auto last_occlusion_culled() const noexcept -> std::uint32_t {
    return _occlusion_culled.load(std::memory_order_relaxed);
  }

  /**
   * @brief The graph's last read-back GPU time per pass.
   *
   * @return The timings.
   */
  [[nodiscard]] auto pass_timings() const noexcept -> std::span<const pass_gpu_timing> {
    return _graph.pass_timings();
  }

  /**
   * @brief The graph's last read-back pipeline statistics.
   *
   * @return The statistics.
   */
  [[nodiscard]] auto pipeline_stats() const noexcept -> const pipeline_statistics& {
    return _graph.pipeline_stats();
  }

  /**
   * @brief The graph's last read-back GPU time.
   *
   * @return The time in milliseconds.
   */
  [[nodiscard]] auto total_gpu_time_ms() const noexcept -> std::float_t {
    return _graph.total_gpu_time_ms();
  }

  /**
   * @brief The memory the view's volumetric fog volumes take, kept from the first frame with fog until the view goes away.
   *
   * @return Bytes: three RGBA16F volumes of the project's size, four with the filter, or 0 before the view has drawn fog.
   */
  [[nodiscard]] auto volumetric_fog_memory() const noexcept -> std::size_t {
    const auto volumes = std::ranges::count_if(_fog_volumes, [](const storage_target& volume) { return volume.image.is_valid(); });
    const auto texels = std::size_t{_fog_volume_size.x()} * std::size_t{_fog_volume_size.y()} * std::size_t{_fog_volume_size.z()};

    return static_cast<std::size_t>(volumes) * texels * 8u;
  }

private:

  // Lights, decals and probes of every cluster together; mirrors cull_lights.slang's max_cluster_indices.
  inline static constexpr auto cluster_index_capacity = std::uint32_t{131072u};

  auto _build_graph() -> void;

  [[nodiscard]] auto _build_graph_resources() const -> graph_resources;

  auto _resize_targets(const math::vector2u extent) -> void;

  // The bindless sampled indices of the size-dependent targets, which a resize replaces.
  [[nodiscard]] auto _target_sampled_indices() -> std::array<std::reference_wrapper<std::uint32_t>, 12u>;

  // Retires the size-dependent targets and releases their bindless indices.
  auto _release_targets() -> void;

  /** @brief (Re)creates the culled args buffer with its template and readback buffers, at the current slot capacity. */
  auto _create_indirect_args_buffers() -> void;

  /**
   * @brief Copies the camera views' culled args into the readback buffer the next use of this slot reads.
   *
   * @param context This frame's context, after the graph ran.
   */
  auto _record_lod_readback(render_context& context) -> void;

  auto _ensure_capacity(const render_packet& packet) -> void;

  auto _create_occlusion_visibility_buffer() -> void;

  auto _prepare_frame(render_context& context, const scene_frame& scene) -> void;

  /**
   * @brief Fills context.volumetric_fog for this frame: the volumes at the project's size, which lighting volume is current and how much of the other to keep.
   *
   * @param context The frame's render context.
   * @param view_projection This frame's view-projection, kept for next frame's reprojection.
   */
  auto _prepare_volumetric_fog(render_context& context, const math::matrix4x4& view_projection) -> void;

  /**
   * @brief Creates the volumetric fog volumes at @p size, replacing them if their size or whether they include the filtered one differs.
   *
   * @param size Froxels across, down and along the view.
   * @param use_filter Whether to create the filtered volume.
   */
  auto _ensure_fog_volumes(const math::vector3u& size, bool use_filter) -> void;

  /** @brief Creates atmosphere_pass's lookup tables unless they exist. */
  auto _ensure_atmosphere_luts() -> void;

  auto _release_fog_volumes() -> void;

  view_shared_resources _shared;

  render_graph _graph{};

  graphics::samples _sample_count{graphics::samples::count_1};
  graphics::samples _target_sample_count{graphics::samples::count_1};

  // The extent the targets were last sized to.
  math::vector2u _target_extent{};

  bool _has_rendered_shadows{false};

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
  graphics::image_handle _ldr_image{};
  std::uint32_t _ldr_index{0u};
  graphics::image_handle _final_image{};
  std::uint32_t _final_image_index{0u};

  std::array<graphics::image_handle, shadow_cascade_count> _shadow_map_images{};
  std::array<std::uint32_t, shadow_cascade_count> _shadow_map_indices{};
  std::array<VkImageView, shadow_cascade_count> _shadow_map_preview_views{};

  graphics::buffer_handle _frame_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _frame_addresses{};

  graphics::buffer_handle _cluster_aabb_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_aabb_addresses{};
  graphics::buffer_handle _cluster_range_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_range_addresses{};
  graphics::buffer_handle _cluster_light_index_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_light_index_addresses{};
  graphics::buffer_handle _cluster_counter_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _cluster_counter_addresses{};

  // frustum_cull_pass output, consumed by the depth and shadow passes and opaque_pass: per slot, one block per cull view.
  graphics::buffer_handle _culled_indirect_args_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _culled_indirect_args_addresses{};
  std::size_t _culled_indirect_args_slot_capacity{4096u};
  // Both laid out like the args buffer: the CPU's reset args, and the camera views' culled args copied back for the LOD stats.
  graphics::buffer_handle _indirect_template_buffer{};
  graphics::buffer_handle _lod_readback_buffer{};
  graphics::buffer_handle _culled_transform_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _culled_transform_addresses{};
  std::size_t _culled_transform_slot_capacity{16384u};
  graphics::buffer_handle _instanced_culled_buffer{};
  std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight> _instanced_culled_addresses{};
  std::size_t _instanced_culled_slot_capacity{65536u};

  // Occlusion culling's depth pyramid: one sampled index for the whole chain, one storage view and index per level.
  graphics::image_handle _hiz_image{};
  std::uint32_t _hiz_index{0u};
  std::array<VkImageView, hiz_mip_count> _hiz_mip_views{};
  std::array<std::uint32_t, hiz_mip_count> _hiz_storage_indices{};

  // atmosphere_pass's lookup tables: transmittance, multiple scattering, sky view; created the first frame the view's sky is physical.
  std::array<storage_target, 3u> _atmosphere_luts{};

  // volumetric_fog_pass's volumes: two lighting volumes that swap every frame (one is the other's history), the filtered one (only with the filter) and the integrated one.
  std::array<storage_target, 4u> _fog_volumes{};
  math::vector3u _fog_volume_size{};
  std::uint32_t _fog_lighting_slot{0u};
  bool _fog_has_history{false};
  math::matrix4x4 _previous_view_projection{math::matrix4x4::identity};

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

}; // class render_view

} // namespace sbx::render

#endif // LIBSBX_RENDER_RENDER_VIEW_HPP_
