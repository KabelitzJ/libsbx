// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/render_view.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <libsbx/memory/alignment.hpp>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/angle.hpp>
#include <libsbx/math/frustum.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <libsbx/utility/profiler.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/render/passes/ambient_occlusion_pass.hpp>
#include <libsbx/render/passes/atmosphere_pass.hpp>
#include <libsbx/render/passes/volumetric_fog_pass.hpp>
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
#include <libsbx/render/passes/canvas_world_pass.hpp>
#include <libsbx/render/passes/transparent_accumulate_pass.hpp>
#include <libsbx/render/passes/particle_pass.hpp>
#include <libsbx/render/passes/transparent_resolve_pass.hpp>
#include <libsbx/render/particles/particle_simulate_pass.hpp>
#include <libsbx/render/skinning/skin_pass.hpp>
#include <libsbx/render/shadow/shadow_pass.hpp>
#include <libsbx/render/shadow/local_shadow_pass.hpp>
#include <libsbx/render/shadow/cascade.hpp>

namespace sbx::render {

// Mirrors shaders/atmosphere.slang's atmosphere_data.
struct atmosphere_data {
  math::vector4 rayleigh_scattering;
  math::vector4 mie;
  math::vector4 ozone_absorption;
  math::vector4 ground_albedo;
  math::vector4 sun_illuminance;
  math::vector4 sun_direction;
  std::float_t planet_radius;
  std::float_t top_radius;
  std::uint32_t transmittance_index;
  std::uint32_t multiscattering_index;
  std::uint32_t sky_view_index;
  std::uint32_t night_sky_index;
  std::uint32_t flags;
  std::uint32_t padding;
}; // struct atmosphere_data

static_assert(sizeof(atmosphere_data) == 128u);

// Mirrors shaders/frame_data.slang's volumetric_fog_data.
struct volumetric_fog_data {
  math::vector4 scattering;
  math::vector4 emission;
  std::float_t length;
  std::float_t detail_spread;
  std::float_t anisotropy;
  std::float_t ambient_inject;
  std::float_t sky_affect;
  std::uint32_t integrated_index;
  std::uint32_t volume_depth;
  std::uint32_t sampler_index;
  graphics::buffer::address_type volume_address;
  std::uint32_t volume_count;
  std::uint32_t volume_padding;
}; // struct volumetric_fog_data

static_assert(sizeof(volumetric_fog_data) == 80u);

inline constexpr auto atmosphere_enabled = std::uint32_t{1u << 0u};
inline constexpr auto atmosphere_tint_sun = std::uint32_t{1u << 1u};
inline constexpr auto atmosphere_debanding = std::uint32_t{1u << 2u};

struct frame_data {
  math::matrix4x4 view;
  math::matrix4x4 projection;
  math::vector4 camera_position;
  graphics::buffer::address_type light_address;
  std::uint32_t light_count;
  std::uint32_t culling_mask;
  graphics::buffer::address_type material_address;
  std::uint32_t irradiance_index;
  std::uint32_t brdf_lut_index;
  std::uint32_t prefiltered_index;
  std::uint32_t prefiltered_mip_count;
  std::float_t environment_intensity;
  std::float_t ambient_intensity;
  std::uint32_t directional_light_count;
  std::float_t cluster_scale;
  graphics::buffer::address_type cluster_range_address;
  graphics::buffer::address_type cluster_light_index_address;
  std::float_t cluster_bias;
  math::vector2 cluster_tile_size;
  math::vector4 cascade_splits;
  math::vector4 cascade_depth_bias_per_texel;
  math::vector4 cascade_texel_world_size;
  std::array<math::vector4, shadow_cascade_count> cascade_spheres;
  std::array<math::matrix4x4, shadow_cascade_count> light_view_projections;
  std::array<std::uint32_t, shadow_cascade_count> shadow_map_indices;
  std::uint32_t shadow_enabled;
  
  std::array<math::vector4, 6u> frustum_planes;

  std::uint32_t scene_depth_index;
  std::float_t near_plane;
  std::float_t far_plane;
  math::vector2 render_target_size;
  std::uint32_t shadow_sampler_index;
  std::uint32_t shadow_cascade_debug;
  std::float_t shadow_depth_bias;
  std::float_t shadow_normal_bias;
  std::float_t shadow_penumbra_scale;
  std::float_t contact_shadow_length;
  std::uint32_t ambient_occlusion_index;  // 0xFFFFFFFF: off
  std::uint32_t local_shadow_view_count;
  graphics::buffer::address_type local_shadow_view_address;
  std::uint32_t local_shadow_atlas_index;
  std::uint32_t local_shadow_padding;
  std::float_t lod_projection_scale;
  std::float_t lod_error_threshold;
  std::float_t shadow_lod_error_threshold;
  std::uint32_t camera_key;
  graphics::buffer::address_type occlusion_visibility_address;
  graphics::buffer::address_type occlusion_culled_counter_address;
  std::uint32_t hiz_index;
  std::uint32_t hiz_width;
  std::uint32_t hiz_height;
  std::uint32_t hiz_mip_count;
  std::uint32_t occlusion_enabled;
  std::uint32_t occlusion_padding;
  graphics::buffer::address_type decal_address;
  std::uint32_t decal_count;
  std::uint32_t decal_padding;
  graphics::buffer::address_type probe_address;
  std::uint32_t probe_count;
  std::uint32_t probe_padding;
  math::vector4 ambient_color;
  atmosphere_data atmosphere;
  volumetric_fog_data volumetric_fog;
  math::vector4 wind;
  math::vector4 wind_gust;
}; // struct frame_data

auto create_slotted_buffer(graphics::buffer_handle& buffer, std::array<graphics::buffer::address_type, graphics::swapchain::max_frames_in_flight>& addresses, std::size_t element_size, std::size_t slot_capacity, graphics::buffer_usage usage, graphics::memory_usage memory, std::string_view name) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  if (buffer.is_valid()) {
    registry.retire(buffer, graphics_module.frame_context().frame_index());
  }

  buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = element_size * slot_capacity * graphics::swapchain::max_frames_in_flight,
    .usage = usage,
    .memory = memory,
    .name = std::string{name}
  });

  const auto base = registry.get<graphics::buffer>(buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    addresses[slot] = base + slot * slot_capacity * element_size;
  }
}

struct cluster_aabb {
  math::vector4 min_view;
  math::vector4 max_view;
}; // struct cluster_aabb

// Mirrors frame_data.slang's cluster_range.
struct cluster_range {
  std::uint32_t offset;
  std::uint32_t light_count;
  std::uint32_t decal_count;
  std::uint32_t probe_count;
}; // struct cluster_range

// Index range of one detail level of a command's submesh.
auto lod_index_range(const draw_command& command, std::uint32_t level) -> std::pair<std::uint32_t, std::uint32_t> {
  if (!command.mesh.is_valid() || command.submesh_index >= command.mesh->submeshes().size()) {
    return {0u, 0u};
  }

  const auto& submesh = command.mesh->submeshes()[command.submesh_index];

  if (level == 0u || level - 1u >= submesh.lods.size()) {
    return {submesh.index_count, submesh.index_offset};
  }

  const auto& lod = submesh.lods[level - 1u];

  return {lod.index_count, lod.index_offset};
}

render_view::render_view(const view_shared_resources& shared, graphics::samples sample_count)
: _shared{shared},
  _sample_count{sample_count} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();
  auto& registry = graphics_module.resource_registry();

  _color_index = bindless_table.reserve_sampled_image();

  _final_image_index = bindless_table.reserve_sampled_image();

  _ldr_index = bindless_table.reserve_sampled_image();

  _accumulator_index = bindless_table.reserve_sampled_image();

  _revealage_index = bindless_table.reserve_sampled_image();

  _bloom_upsample_index = bindless_table.reserve_sampled_image();

  _scene_depth_index = bindless_table.reserve_sampled_image();

  _ambient_occlusion_raw_index = bindless_table.reserve_sampled_image();

  _ambient_occlusion_index = bindless_table.reserve_sampled_image();

  _selection_mask_index = bindless_table.reserve_sampled_image();

  for (auto& index : _jump_flood_indices) {
    index = bindless_table.reserve_sampled_image();
  }

  _frame_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<frame_data> * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::host_write,
    .name = "Frame Data"
  });

  const auto frame_base = registry.get<graphics::buffer>(_frame_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _frame_addresses[slot] = frame_base + slot * memory::stride_v<frame_data>;
  }

  _create_indirect_args_buffers();
  create_slotted_buffer(_culled_transform_buffer, _culled_transform_addresses, sizeof(transform_data), _culled_transform_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::device_local, "Culled Instance Transforms");
  create_slotted_buffer(_instanced_culled_buffer, _instanced_culled_addresses, sizeof(transform_data), _instanced_culled_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::device_local, "Culled Instanced Transforms");

  _cluster_aabb_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<cluster_aabb> * light_culling_pass::cluster_count * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::device_local,
    .name = "Cluster AABBs"
  });

  const auto cluster_aabb_base = registry.get<graphics::buffer>(_cluster_aabb_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _cluster_aabb_addresses[slot] = cluster_aabb_base + slot * light_culling_pass::cluster_count * memory::stride_v<cluster_aabb>;
  }

  _cluster_range_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<cluster_range> * light_culling_pass::cluster_count * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::device_local,
    .name = "Cluster Ranges"
  });

  const auto cluster_range_base = registry.get<graphics::buffer>(_cluster_range_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _cluster_range_addresses[slot] = cluster_range_base + slot * light_culling_pass::cluster_count * memory::stride_v<cluster_range>;
  }

  _cluster_light_index_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<std::uint32_t> * cluster_index_capacity * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::device_local,
    .name = "Cluster Light Indices"
  });

  const auto cluster_light_index_base = registry.get<graphics::buffer>(_cluster_light_index_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _cluster_light_index_addresses[slot] = cluster_light_index_base + slot * cluster_index_capacity * memory::stride_v<std::uint32_t>;
  }

  _cluster_counter_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<std::uint32_t> * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::host_write,
    .name = "Cluster Counter"
  });

  const auto cluster_counter_base = registry.get<graphics::buffer>(_cluster_counter_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _cluster_counter_addresses[slot] = cluster_counter_base + slot * memory::stride_v<std::uint32_t>;
  }
  for (auto cascade = std::size_t{0u}; cascade < shadow_cascade_count; ++cascade) {
    _shadow_map_images[cascade] = registry.emplace<graphics::image>(graphics::image::create_info{
      .extent = math::vector3u{shadow_map_resolution, shadow_map_resolution, 1u},
      .format = graphics::format::d32_sfloat,
      .usage = graphics::image_usage::depth_stencil_attachment | graphics::image_usage::sampled,
      .samples = graphics::samples::count_1,
      .name = "Shadow Cascade " + std::to_string(cascade)
    });

    _shadow_map_indices[cascade] = bindless_table.reserve_sampled_image();
    bindless_table.write_sampled_image(_shadow_map_indices[cascade], registry.get<graphics::image>(_shadow_map_images[cascade]).view());

    const auto grayscale = VkComponentMapping{VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE};
    _shadow_map_preview_views[cascade] = registry.get<graphics::image>(_shadow_map_images[cascade]).create_view(graphics::image_view_type::two_dimensional, 0u, 1u, 0u, 1u, grayscale);
  }

  // Occlusion culling: a fixed-size farthest-depth pyramid, sampled as a whole and written level by level.
  _hiz_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{hiz_width, hiz_height, 1u},
    .format = graphics::format::r32_sfloat,
    .usage = graphics::image_usage::storage | graphics::image_usage::sampled,
    .mip_levels = hiz_mip_count,
    .samples = graphics::samples::count_1,
    .name = "HiZ"
  });

  const auto& hiz = registry.get<graphics::image>(_hiz_image);

  _hiz_index = bindless_table.reserve_sampled_image();
  bindless_table.write_sampled_image(_hiz_index, hiz.view());

  for (auto level = std::uint32_t{0u}; level < hiz_mip_count; ++level) {
    _hiz_mip_views[level] = hiz.create_view(graphics::image_view_type::two_dimensional, level, 1u, 0u, 1u);
    _hiz_storage_indices[level] = bindless_table.register_storage_image(_hiz_mip_views[level]);
  }

  _create_occlusion_visibility_buffer();

  _occlusion_counter_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<std::uint32_t> * graphics::swapchain::max_frames_in_flight,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::host_read,
    .name = "Occlusion Culled Counter"
  });

  const auto occlusion_counter_base = registry.get<graphics::buffer>(_occlusion_counter_buffer).address();

  for (auto slot = std::size_t{0u}; slot < graphics::swapchain::max_frames_in_flight; ++slot) {
    _occlusion_counter_addresses[slot] = occlusion_counter_base + slot * memory::stride_v<std::uint32_t>;
  }

  _build_graph();
}

auto render_view::_create_indirect_args_buffers() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  create_slotted_buffer(_culled_indirect_args_buffer, _culled_indirect_args_addresses, sizeof(VkDrawIndexedIndirectCommand), _culled_indirect_args_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage | graphics::buffer_usage::indirect | graphics::buffer_usage::transfer_source | graphics::buffer_usage::transfer_destination, graphics::memory_usage::device_local, "Culled Draw Args");

  const auto size = sizeof(VkDrawIndexedIndirectCommand) * _culled_indirect_args_slot_capacity * graphics::swapchain::max_frames_in_flight;

  const auto replace = [&](graphics::buffer_handle& buffer, graphics::buffer_usage usage, graphics::memory_usage memory, const std::string& name) {
    if (buffer.is_valid()) {
      registry.retire(buffer, graphics_module.frame_context().frame_index());
    }

    buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
      .size = size,
      .usage = usage,
      .memory = memory,
      .name = name
    });
  };

  replace(_indirect_template_buffer, graphics::buffer_usage::transfer_source, graphics::memory_usage::host_write, "Culled Draw Args Template");
  replace(_lod_readback_buffer, graphics::buffer_usage::transfer_destination, graphics::memory_usage::host_read, "Culled Draw Args Readback");
}

auto render_view::_record_lod_readback(render_context& context) -> void {
  const auto stride = static_cast<VkDeviceSize>(context.culled_indirect_args_view_stride) * sizeof(VkDrawIndexedIndirectCommand);

  if (stride == 0u) {
    return;
  }

  auto& registry = core::engine::get_module<graphics::graphics_module>().resource_registry();

  auto& args = registry.get<graphics::buffer>(_culled_indirect_args_buffer);
  auto& readback = registry.get<graphics::buffer>(_lod_readback_buffer);

  auto to_transfer = VkMemoryBarrier2{};
  to_transfer.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
  to_transfer.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  to_transfer.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
  to_transfer.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  to_transfer.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  context.command_buffer->memory_dependency(to_transfer);

  const auto slot_offset = static_cast<VkDeviceSize>(context.culled_indirect_args_slot_offset) * sizeof(VkDrawIndexedIndirectCommand);

  // The camera view, and the late camera view after every regular one.
  for (const auto view : {0u, context.late_view_index}) {
    const auto offset = slot_offset + view * stride;

    context.command_buffer->copy_buffer(args.handle(), readback.handle(), VkBufferCopy{offset, offset, stride});
  }

  auto to_host = VkMemoryBarrier2{};
  to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
  to_host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
  to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
  context.command_buffer->memory_dependency(to_host);
}

render_view::~render_view() {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();
  auto& frame_context = graphics_module.frame_context();

  const auto frame_index = frame_context.frame_index();

  // The owner destroys a view only once the device is done with it, so the raw views go now and the rest is retired.
  for (const auto view : _shadow_map_preview_views) {
    if (view != VK_NULL_HANDLE) {
      vkDestroyImageView(graphics_module.logical_device(), view, nullptr);
    }
  }

  for (const auto view : _hiz_mip_views) {
    if (view != VK_NULL_HANDLE) {
      vkDestroyImageView(graphics_module.logical_device(), view, nullptr);
    }
  }

  _release_targets();
  _release_fog_volumes();

  if (registry.is_valid(_hiz_image)) {
    registry.retire(_hiz_image, frame_index);
  }

  for (const auto& lut : _atmosphere_luts) {
    if (registry.is_valid(lut.image)) {
      registry.retire(lut.image, frame_index);
      bindless_table.unregister_sampled_image(lut.sampled_index);
      bindless_table.unregister_storage_image(lut.storage_index);
    }
  }

  for (const auto image : _shadow_map_images) {
    if (registry.is_valid(image)) {
      registry.retire(image, frame_index);
    }
  }

  const auto buffers = std::array{_frame_buffer, _cluster_aabb_buffer, _cluster_range_buffer, _cluster_light_index_buffer, _cluster_counter_buffer, _culled_indirect_args_buffer, _indirect_template_buffer, _lod_readback_buffer, _culled_transform_buffer, _instanced_culled_buffer, _occlusion_visibility_buffer, _occlusion_counter_buffer};

  for (const auto buffer : buffers) {
    if (registry.is_valid(buffer)) {
      registry.retire(buffer, frame_index);
    }
  }

  bindless_table.unregister_sampled_image(_hiz_index);

  for (const auto index : _shadow_map_indices) {
    bindless_table.unregister_sampled_image(index);
  }

  for (const auto index : _hiz_storage_indices) {
    bindless_table.unregister_storage_image(index);
  }
}

auto render_view::_target_sampled_indices() -> std::array<std::reference_wrapper<std::uint32_t>, 12u> {
  return {std::ref(_scene_depth_index), std::ref(_color_index), std::ref(_accumulator_index), std::ref(_revealage_index), std::ref(_bloom_upsample_index), std::ref(_final_image_index), std::ref(_ldr_index), std::ref(_ambient_occlusion_raw_index), std::ref(_ambient_occlusion_index), std::ref(_selection_mask_index), std::ref(_jump_flood_indices[0]), std::ref(_jump_flood_indices[1])};
}

auto render_view::_release_targets() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();
  auto& frame_context = graphics_module.frame_context();

  const auto frame_index = frame_context.frame_index();

  const auto images = std::array{_depth_image, _scene_depth_image, _ambient_occlusion_raw_image, _ambient_occlusion_image, _color_image, _color_msaa_image, _accum_image, _accumulator_msaa_image, _revealage_image, _revealage_msaa_image, _bloom_downsample_image, _bloom_upsample_image, _selection_mask_image, _selection_depth_image, _jump_flood_images[0], _jump_flood_images[1], _ldr_image, _final_image};

  for (const auto image : images) {
    if (registry.is_valid(image)) {
      registry.retire(image, frame_index);
    }
  }

  for (auto index : _target_sampled_indices()) {
    bindless_table.unregister_sampled_image(index.get());
  }

  for (const auto index : {_ambient_occlusion_raw_storage_index, _ambient_occlusion_storage_index}) {
    if (index != 0xFFFFFFFFu) {
      bindless_table.unregister_storage_image(index);
    }
  }
}

auto render_view::set_sample_count(graphics::samples sample_count) -> void {
  _sample_count = sample_count;

  // The old passes retire their own per-frame buffers when the graph drops them.
  _build_graph();
}

auto render_view::prepare(const render_packet& packet, math::vector2u extent) -> void {
  _resize_targets(extent);
  _ensure_capacity(packet);
}

auto render_view::last_lod_triangles() const -> std::array<std::uint64_t, max_lod_levels> {
  auto result = std::array<std::uint64_t, max_lod_levels>{};

  for (auto level = std::size_t{0u}; level < max_lod_levels; ++level) {
    result[level] = _lod_triangles[level].load(std::memory_order_relaxed);
  }

  return result;
}

auto render_view::record(render_context& context, const scene_frame& scene) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto& view = *context.view;

  _has_rendered_shadows = false;

  // Reflection probes need the lookup table even without a sky.
  context.brdf_lut_index = assets_module.brdf_lut_index();
  context.environment_index = 0xFFFFFFFFu;
  context.irradiance_index = 0xFFFFFFFFu;
  context.prefiltered_index = 0xFFFFFFFFu;
  context.prefiltered_mip_count = 0u;

  const auto& environment = view.environment;
  const auto& sky = environment.sky.environment;

  if (sky.is_valid() && assets_module.is_resident(sky)) {
    context.environment_index = sky->radiance_index();

    if (environment.ambient_source == scenes::environment_ambient_source::sky) {
      context.irradiance_index = sky->irradiance_index();
    }

    if (environment.reflection_source == scenes::environment_reflection_source::sky) {
      context.prefiltered_index = sky->prefiltered_index();
      context.prefiltered_mip_count = sky->prefiltered_mip_count();
    }
  }

  const auto has_ambient = environment.ambient_source != scenes::environment_ambient_source::disabled;

  context.ambient_color = has_ambient ? environment.ambient_color : math::color{0.0f, 0.0f, 0.0f, 1.0f};
  context.environment_intensity = environment.sky.intensity;
  context.ambient_intensity = environment.ambient_intensity;
  context.extent = _target_extent;
  context.depth = _depth_image;
  context.scene_depth = _scene_depth_image;
  context.scene_depth_index = _scene_depth_index;
  context.ambient_occlusion_raw = _ambient_occlusion_raw_image;
  context.ambient_occlusion = _ambient_occlusion_image;
  context.ambient_occlusion_raw_index = _ambient_occlusion_raw_index;
  context.ambient_occlusion_index = _ambient_occlusion_index;
  context.ambient_occlusion_raw_storage_index = _ambient_occlusion_raw_storage_index;
  context.ambient_occlusion_storage_index = _ambient_occlusion_storage_index;
  context.color = _color_image;
  context.color_msaa = _color_msaa_image.is_valid() ? _color_msaa_image : _color_image;
  context.color_index = _color_index;
  context.ldr_index = _ldr_index;
  context.final_image = _final_image;
  context.final_image_index = _final_image_index;
  context.accumulator = _accum_image;
  context.accumulator_msaa = _accumulator_msaa_image.is_valid() ? _accumulator_msaa_image : _accum_image;
  context.accumulator_index = _accumulator_index;
  context.revealage = _revealage_image;
  context.revealage_msaa = _revealage_msaa_image.is_valid() ? _revealage_msaa_image : _revealage_image;
  context.revealage_index = _revealage_index;
  context.bloom_upsample = _bloom_upsample_image;
  context.bloom_upsample_index = _bloom_upsample_index;
  context.selection_mask_index = _selection_mask_index;
  context.jump_flood_indices = _jump_flood_indices;

  {
    SBX_PROFILE_SCOPE("render_view::prepare_frame");
    _prepare_frame(context, scene);
  }

  {
    SBX_PROFILE_SCOPE("render_graph::execute");
    _graph.execute(context);
  }

  _record_lod_readback(context);

  auto& registry = graphics_module.resource_registry();
  auto& final_image = registry.get<graphics::image>(_final_image);

  auto to_read = graphics::command_buffer::image_transition_data{};
  to_read.image = final_image;
  to_read.src_stage_mask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  to_read.src_access_mask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  to_read.dst_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  to_read.old_layout = graphics::image_layout::color_attachment_optimal;
  to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  to_read.aspect_mask = final_image.aspect();
  to_read.layer_count = 1u;
  context.command_buffer->transition_image_layout(to_read);
}


auto render_view::_build_graph() -> void {
  _graph.clear();

  _graph.add_pass<atmosphere_pass>();
  _graph.add_pass<skin_pass>();
  _graph.add_pass<frustum_cull_pass>();
  _graph.add_pass<depth_pre_pass>(_sample_count);
  _graph.add_pass<hiz_pass>();
  _graph.add_pass<frustum_cull_pass>(true);
  _graph.add_pass<depth_pre_pass>(_sample_count, true);
  _graph.add_pass<ambient_occlusion_pass>();
  _graph.add_pass<light_culling_pass>();
  _graph.add_pass<shadow_pass>();
  _graph.add_pass<local_shadow_pass>();
  _graph.add_pass<volumetric_fog_pass>();
  _graph.add_pass<opaque_pass>(_sample_count);
  _graph.add_pass<skybox_pass>(_sample_count);
  _graph.add_pass<grid_pass>(_sample_count);
  _graph.add_pass<debug_draw_pass>(_sample_count);
  _graph.add_pass<transparent_accumulate_pass>(_sample_count);
  _graph.add_pass<particle_simulate_pass>(*_shared.particle_pool_additive, *_shared.particle_pool_alpha_blend);
  _graph.add_pass<particle_pass>(_sample_count);
  _graph.add_pass<canvas_world_pass>(_sample_count);
  // After every MSAA pass: they resolve color_msaa over color, which would erase the transparents this composites into color.
  _graph.add_pass<transparent_resolve_pass>();
  _graph.add_pass<bloom_pass>();
  _graph.add_pass<tonemap_pass>();
  _graph.add_pass<fxaa_pass>();
  _graph.add_pass<selection_outline_pass>();

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  _graph.initialize_gpu_queries(graphics_module.physical_device(), graphics_module.logical_device());
}

auto render_view::set_skin_scratch_buffer(graphics::buffer_handle buffer) -> void {
  _shared.skin_scratch_buffer = buffer;

  // A view that has never recorded has no targets yet; its first compile picks the handle up.
  if (_target_extent != math::vector2u{0u, 0u}) {
    _graph.compile(_build_graph_resources());
  }
}

auto render_view::_build_graph_resources() const -> graph_resources {
  return graph_resources{
    .extent = _target_extent,
    .depth = _depth_image,
    .scene_depth = _scene_depth_image,
    .ambient_occlusion_raw = _ambient_occlusion_raw_image,
    .ambient_occlusion = _ambient_occlusion_image,
    .color = _color_image,
    .color_msaa = _color_msaa_image.is_valid() ? _color_msaa_image : _color_image,
    .ldr = _ldr_image,
    .final_image = _final_image,
    .accumulator = _accum_image,
    .accumulator_msaa = _accumulator_msaa_image.is_valid() ? _accumulator_msaa_image : _accum_image,
    .revealage = _revealage_image,
    .revealage_msaa = _revealage_msaa_image.is_valid() ? _revealage_msaa_image : _revealage_image,
    .bloom_downsample = _bloom_downsample_image,
    .bloom_upsample = _bloom_upsample_image,
    .shadow_maps = _shadow_map_images,
    .local_shadow_atlas = _shared.local_shadow_atlas,
    .hiz = _hiz_image,
    .selection_mask = _selection_mask_image,
    .selection_depth = _selection_depth_image,
    .jump_flood = _jump_flood_images,
    .frame_buffer = _frame_buffer,
    .cluster_aabb_buffer = _cluster_aabb_buffer,
    .cluster_range_buffer = _cluster_range_buffer,
    .cluster_light_index_buffer = _cluster_light_index_buffer,
    .cluster_counter_buffer = _cluster_counter_buffer,
    .culled_indirect_args_buffer = _culled_indirect_args_buffer,
    .culled_transform_buffer = _culled_transform_buffer,
    .instanced_culled_buffer = _instanced_culled_buffer,
    .skin_scratch_buffer = _shared.skin_scratch_buffer,
    .occlusion_visibility_buffer = _occlusion_visibility_buffer
  };
}

auto render_view::_create_occlusion_visibility_buffer() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  if (_occlusion_visibility_buffer.is_valid()) {
    registry.retire(_occlusion_visibility_buffer, graphics_module.frame_context().frame_index());
  }

  // One region shared by every frame: each frame's early cull reads what the previous frame's late cull wrote, and the graph orders them across frames.
  // A fresh buffer's flags are arbitrary, which only moves instances between the early and late draws for a frame.
  _occlusion_visibility_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = memory::stride_v<std::uint32_t> * _occlusion_visibility_capacity,
    .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
    .memory = graphics::memory_usage::device_local,
    .name = "Occlusion Visibility"
  });

  _occlusion_visibility_address = registry.get<graphics::buffer>(_occlusion_visibility_buffer).address();
}

auto render_view::_resize_targets(const math::vector2u extent) -> void {
  if (_target_extent == extent && _target_sample_count == _sample_count) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& surface = graphics_module.surface();
  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();

  if (_target_extent != math::vector2u{0u, 0u}) {
    _release_targets();

    // Fresh indices: in-flight frames still sample the old images through the old ones.
    for (auto index : _target_sampled_indices()) {
      index.get() = bindless_table.reserve_sampled_image();
    }
  }

  _depth_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::d32_sfloat,
    .usage = graphics::image_usage::depth_stencil_attachment | graphics::image_usage::transfer_source,
    .samples = _sample_count,
    .name = "Depth"
  });

  _scene_depth_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::d32_sfloat,
    .usage = graphics::image_usage::depth_stencil_attachment | graphics::image_usage::sampled | graphics::image_usage::transfer_destination,
    .samples = graphics::samples::count_1,
    .name = "Scene Depth"
  });

  bindless_table.write_sampled_image(_scene_depth_index, registry.get<graphics::image>(_scene_depth_image).view());

  // Ambient occlusion: half resolution RGBA8 (r used), the format bindless float4 storage images write.
  const auto ambient_occlusion_extent = math::vector2u{std::max(extent.x() / 2u, 1u), std::max(extent.y() / 2u, 1u)};

  for (auto [image, index, storage_index, name] : {
    std::tuple{&_ambient_occlusion_raw_image, &_ambient_occlusion_raw_index, &_ambient_occlusion_raw_storage_index, "Ambient Occlusion Raw"},
    std::tuple{&_ambient_occlusion_image, &_ambient_occlusion_index, &_ambient_occlusion_storage_index, "Ambient Occlusion"}
  }) {
    *image = registry.emplace<graphics::image>(graphics::image::create_info{
      .extent = math::vector3u{ambient_occlusion_extent, 1u},
      .format = graphics::format::r8g8b8a8_unorm,
      .usage = graphics::image_usage::storage | graphics::image_usage::sampled,
      .samples = graphics::samples::count_1,
      .name = name
    });

    const auto view = registry.get<graphics::image>(*image).view();
    bindless_table.write_sampled_image(*index, view);
    *storage_index = bindless_table.register_storage_image(view);
  }

  // Without MSAA, passes render straight into the single-sample images (see _build_graph_resources()).
  const auto has_msaa = _sample_count != graphics::samples::count_1;

  _color_msaa_image = !has_msaa ? graphics::image_handle{} : registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r16g16b16a16_sfloat,
    .usage = graphics::image_usage::color_attachment,
    .samples = _sample_count,
    .name = "HDR Color MSAA"
  });

  _color_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r16g16b16a16_sfloat,
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "HDR Color Resolve"
  });

  bindless_table.write_sampled_image(_color_index, registry.get<graphics::image>(_color_image).view());

  _accumulator_msaa_image = !has_msaa ? graphics::image_handle{} : registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r16g16b16a16_sfloat,
    .usage = graphics::image_usage::color_attachment,
    .samples = _sample_count,
    .name = "Transparent Accumulator MSAA"
  });

  _accum_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r16g16b16a16_sfloat,
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "Transparent Accumulator Resolve"
  });

  bindless_table.write_sampled_image(_accumulator_index, registry.get<graphics::image>(_accum_image).view());

  _revealage_msaa_image = !has_msaa ? graphics::image_handle{} : registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r16_sfloat,
    .usage = graphics::image_usage::color_attachment,
    .samples = _sample_count,
    .name = "Transparent Revealage MSAA"
  });

  _revealage_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r16_sfloat,
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "Transparent Revealage Resolve"
  });

  bindless_table.write_sampled_image(_revealage_index, registry.get<graphics::image>(_revealage_image).view());

  const auto bloom_extent = bloom_pass::extent_for(extent);
  const auto bloom_mip_count = bloom_pass::mip_count_for(extent);

  _bloom_downsample_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{bloom_extent, 1u},
    .format = graphics::format::r16g16b16a16_sfloat,
    .usage = graphics::image_usage::storage | graphics::image_usage::sampled,
    .mip_levels = bloom_mip_count,
    .samples = graphics::samples::count_1,
    .name = "Bloom Downsample"
  });

  _bloom_upsample_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{bloom_extent, 1u},
    .format = graphics::format::r16g16b16a16_sfloat,
    .usage = graphics::image_usage::storage | graphics::image_usage::sampled,
    .mip_levels = bloom_mip_count - 1u,
    .samples = graphics::samples::count_1,
    .name = "Bloom Upsample"
  });

  bindless_table.write_sampled_image(_bloom_upsample_index, registry.get<graphics::image>(_bloom_upsample_image).view());

  const auto final_image_format = static_cast<graphics::format>(surface.format().format);

  _final_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = final_image_format,
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled | graphics::image_usage::transfer_source,
    .samples = graphics::samples::count_1,
    .name = "Final Viewport Image"
  });

  bindless_table.write_sampled_image(_final_image_index, registry.get<graphics::image>(_final_image).view());

  _ldr_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = final_image_format,
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "LDR Image"
  });

  bindless_table.write_sampled_image(_ldr_index, registry.get<graphics::image>(_ldr_image).view());

  // Selection outline: only alpha > 0.5 of the mask matters; the jump flood targets hold (offset.xy, distance², side), so full float.
  _selection_mask_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::r8g8b8a8_unorm,
    .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
    .samples = graphics::samples::count_1,
    .name = "Selection Mask"
  });

  bindless_table.write_sampled_image(_selection_mask_index, registry.get<graphics::image>(_selection_mask_image).view());

  _selection_depth_image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{extent, 1u},
    .format = graphics::format::d32_sfloat,
    .usage = graphics::image_usage::depth_stencil_attachment,
    .samples = graphics::samples::count_1,
    .name = "Selection Depth"
  });

  for (auto i = std::size_t{0u}; i < _jump_flood_images.size(); ++i) {
    _jump_flood_images[i] = registry.emplace<graphics::image>(graphics::image::create_info{
      .extent = math::vector3u{extent, 1u},
      .format = graphics::format::r32g32b32a32_sfloat,
      .usage = graphics::image_usage::color_attachment | graphics::image_usage::sampled,
      .samples = graphics::samples::count_1,
      .name = "Jump Flood " + std::to_string(i)
    });

    bindless_table.write_sampled_image(_jump_flood_indices[i], registry.get<graphics::image>(_jump_flood_images[i]).view());
  }

  _target_extent = extent;
  _target_sample_count = _sample_count;

  // This frame's passes already use the new indices, so flush now instead of at the next begin_frame.
  bindless_table.flush_writes();

  _graph.compile(_build_graph_resources());
}

auto render_view::_ensure_capacity(const render_packet& packet) -> void {
  // Every cull view, plus the late camera view after them.
  const auto view_count = static_cast<std::size_t>(cull_view_count(packet));
  const auto args_stride = static_cast<std::size_t>(packet.cull_args_stride);
  const auto transform_stride = static_cast<std::size_t>(packet.cull_transform_stride);

  auto replaced_tracked = false;

  // Grows by half again beyond what's needed, so a scene that keeps growing doesn't reallocate every frame.
  const auto grow = [](std::size_t& capacity, std::size_t needed) {
    if (needed <= capacity) {
      return false;
    }

    capacity = std::max(needed, capacity + capacity / 2u);
    return true;
  };

  if (grow(_culled_indirect_args_slot_capacity, (view_count + 1u) * args_stride)) {
    // The recorded slots point into the old buffer.
    for (auto& layout : _lod_stat_layouts) {
      layout.clear();
    }

    _create_indirect_args_buffers();
    replaced_tracked = true;
  }

  if (grow(_culled_transform_slot_capacity, (view_count + 1u) * transform_stride)) {
    create_slotted_buffer(_culled_transform_buffer, _culled_transform_addresses, sizeof(transform_data), _culled_transform_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::device_local, "Culled Instance Transforms");
    replaced_tracked = true;
  }

  if (grow(_instanced_culled_slot_capacity, packet.instanced_culled_count)) {
    create_slotted_buffer(_instanced_culled_buffer, _instanced_culled_addresses, sizeof(transform_data), _instanced_culled_slot_capacity, graphics::buffer_usage::device_address | graphics::buffer_usage::storage, graphics::memory_usage::device_local, "Culled Instanced Transforms");
    replaced_tracked = true;
  }

  if (grow(_occlusion_visibility_capacity, packet.occlusion_instance_count)) {
    _create_occlusion_visibility_buffer();
    replaced_tracked = true;
  }

  // The graph's barriers name the cull buffers by handle.
  if (replaced_tracked) {
    _graph.compile(_build_graph_resources());
  }
}

/**
 * @brief The view's volumetric fog parameters for the shaders.
 *
 * @param settings The view's environment's volumetric fog.
 * @param targets This frame's fog volumes; inactive leaves the integrated index unset, which turns the fog off in every shader.
 * @param sampler_index A linear clamping sampler.
 * @param scene This frame's scene-wide data, with the fog volumes.
 *
 * @return The parameters.
 */
auto make_volumetric_fog_data(const scenes::world_environment::volumetric_fog_settings& settings, const volumetric_fog_targets& targets, std::uint32_t sampler_index, const scene_frame& scene) -> volumetric_fog_data {
  const auto density = std::max(settings.density, 0.0f);
  const auto emission = std::max(settings.emission_energy, 0.0f) * density;

  return volumetric_fog_data{
    .scattering = math::vector4{settings.albedo.r() * density, settings.albedo.g() * density, settings.albedo.b() * density, density},
    .emission = math::vector4{settings.emission.r() * emission, settings.emission.g() * emission, settings.emission.b() * emission, 0.0f},
    .length = std::max(settings.length, 0.1f),
    .detail_spread = std::clamp(settings.detail_spread, 0.1f, 8.0f),
    .anisotropy = std::clamp(settings.anisotropy, -0.9f, 0.9f),
    .ambient_inject = std::max(settings.ambient_inject, 0.0f),
    .sky_affect = std::clamp(settings.sky_affect, 0.0f, 1.0f),
    .integrated_index = targets.is_active ? targets.integrated.sampled_index : 0xFFFFFFFFu,
    .volume_depth = targets.size.z(),
    .sampler_index = sampler_index,
    .volume_address = scene.fog_volume_address,
    .volume_count = scene.fog_volume_count,
    .volume_padding = 0u
  };
}

/**
 * @brief The radical inverse of @p index in @p base: a low-discrepancy sequence in [0, 1).
 *
 * @param index The sequence index.
 * @param base A prime.
 *
 * @return The value.
 */
auto halton(std::uint64_t index, std::uint64_t base) -> std::float_t {
  auto result = 0.0f;
  auto fraction = 1.0f;

  for (auto i = index + 1u; i > 0u; i /= base) {
    fraction /= static_cast<std::float_t>(base);
    result += fraction * static_cast<std::float_t>(i % base);
  }

  return result;
}

/**
 * @brief The physical sky's parameters for a view, or all zero (disabled) unless its environment's sky is physical.
 *
 * @param packet The frame's packet, whose first light is the sun.
 * @param view The view.
 * @param directional_light_count How many of the packet's lights are directional.
 * @param luts The transmittance, multiple scattering and sky view tables.
 *
 * @return The parameters.
 */
auto make_atmosphere_data(const render_packet& packet, const view_packet& view, std::uint32_t directional_light_count, const std::array<storage_target, 3u>& luts) -> atmosphere_data {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto& sky = view.environment.sky;
  const auto& atmosphere = sky.atmosphere;

  auto result = atmosphere_data{};

  if (sky.mode != scenes::sky_mode::physical) {
    return result;
  }

  // The settings are per megameter; the shaders work per km.
  constexpr auto per_km = 1e-3f;

  const auto non_negative = [](const math::vector3& vector) {
    return math::vector3{std::max(vector.x(), 0.0f), std::max(vector.y(), 0.0f), std::max(vector.z(), 0.0f)};
  };

  result.rayleigh_scattering = math::vector4{non_negative(atmosphere.rayleigh_scattering) * per_km, std::max(atmosphere.rayleigh_scale_height, 0.01f)};
  result.mie = math::vector4{std::max(atmosphere.mie_scattering, 0.0f) * per_km, std::max(atmosphere.mie_absorption, 0.0f) * per_km, std::max(atmosphere.mie_scale_height, 0.01f), std::clamp(atmosphere.mie_eccentricity, 0.0f, 0.99f)};
  result.ozone_absorption = math::vector4{non_negative(atmosphere.ozone_absorption) * per_km, 0.0f};
  result.ground_albedo = math::vector4{atmosphere.ground_color.r(), atmosphere.ground_color.g(), atmosphere.ground_color.b(), 1.0f};
  result.planet_radius = std::max(atmosphere.planet_radius, 1.0f);
  result.top_radius = result.planet_radius + std::max(atmosphere.atmosphere_height, 0.1f);
  result.sun_direction = math::vector4{0.0f, 1.0f, 0.0f, 0.0f};

  const auto half_angle = math::to_radians(math::degree{packet.shadow_angular_diameter * 0.5f * std::max(atmosphere.sun_disk_scale, 0.0f)}).value();

  result.sun_illuminance = math::vector4{0.0f, 0.0f, 0.0f, std::cos(half_angle)};

  // The sun is the light the packet puts first: the shadow caster, else the first directional light.
  if (directional_light_count > 0u) {
    const auto& sun = packet.lights.front();
    const auto energy = sun.color.w() * std::max(atmosphere.energy_multiplier, 0.0f);

    result.sun_direction = math::vector4{math::vector3{sun.direction} * -1.0f, 0.0f};
    result.sun_illuminance = math::vector4{sun.color.x() * energy, sun.color.y() * energy, sun.color.z() * energy, std::cos(half_angle)};
  }

  const auto& night_sky = atmosphere.night_sky;

  result.transmittance_index = luts[0].sampled_index;
  result.multiscattering_index = luts[1].sampled_index;
  result.sky_view_index = luts[2].sampled_index;
  result.night_sky_index = night_sky.is_valid() && assets_module.is_resident(night_sky) ? night_sky->index() : 0xFFFFFFFFu;
  result.flags = atmosphere_enabled | (atmosphere.tint_sun ? atmosphere_tint_sun : 0u) | (atmosphere.use_debanding ? atmosphere_debanding : 0u);

  return result;
}

auto render_view::_prepare_volumetric_fog(render_context& context, const math::matrix4x4& view_projection) -> void {
  const auto& settings = context.view->environment.volumetric_fog;
  auto& targets = context.volumetric_fog;

  targets = volumetric_fog_targets{};

  const auto previous_view_projection = std::exchange(_previous_view_projection, view_projection);

  if (!settings.enabled || !context.view->camera.is_active || context.is_capture) {
    _fog_has_history = false;
    return;
  }

  const auto has_project = core::engine::has_project();
  const auto volume_size = has_project ? core::engine::project().volumetric_fog_volume_size() : core::project::default_volumetric_fog_volume_size;
  const auto volume_depth = has_project ? core::engine::project().volumetric_fog_volume_depth() : core::project::default_volumetric_fog_volume_depth;
  const auto use_filter = has_project ? core::engine::project().volumetric_fog_use_filter() : core::project::default_volumetric_fog_use_filter;
  const auto size = math::vector3u{volume_size, volume_size, volume_depth};

  _ensure_fog_volumes(size, use_filter);

  _fog_lighting_slot ^= 1u;

  const auto is_temporal = settings.temporal_reprojection_enabled && _fog_has_history;

  targets.is_active = true;
  targets.use_filter = use_filter;
  targets.size = size;
  targets.lighting = _fog_volumes[_fog_lighting_slot];
  targets.history = _fog_volumes[_fog_lighting_slot ^ 1u];
  targets.filtered = _fog_volumes[2u];
  targets.integrated = _fog_volumes[3u];
  targets.previous_view_projection = previous_view_projection;

  // A new point inside every froxel each frame, which the history averages over; without history, the center.
  if (is_temporal) {
    const auto frame = context.frame_index;
    targets.jitter = math::vector4{halton(frame, 2u), halton(frame, 3u), halton(frame, 5u), std::clamp(settings.temporal_reprojection_amount, 0.5f, 0.99f)};
  }

  _fog_has_history = true;
}

auto render_view::_ensure_atmosphere_luts() -> void {
  if (_atmosphere_luts[0u].image.is_valid()) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();

  const auto sizes = std::array{transmittance_lut_size, multiscattering_lut_size, sky_view_lut_size};
  const auto names = std::array{"Atmosphere Transmittance", "Atmosphere Multiple Scattering", "Atmosphere Sky View"};

  for (auto index = std::size_t{0u}; index < _atmosphere_luts.size(); ++index) {
    auto& lut = _atmosphere_luts[index];

    lut.image = registry.emplace<graphics::image>(graphics::image::create_info{
      .extent = math::vector3u{sizes[index], 1u},
      .format = graphics::format::r16g16b16a16_sfloat,
      .usage = graphics::image_usage::storage | graphics::image_usage::sampled,
      .samples = graphics::samples::count_1,
      .name = names[index]
    });

    const auto view = registry.get<graphics::image>(lut.image).view();

    lut.sampled_index = bindless_table.reserve_sampled_image();
    bindless_table.write_sampled_image(lut.sampled_index, view);
    lut.storage_index = bindless_table.register_storage_image(view);
  }

  // This frame's descriptor flush already ran, and atmosphere_pass writes the tables this frame.
  bindless_table.flush_writes();
}

auto render_view::_ensure_fog_volumes(const math::vector3u& size, bool use_filter) -> void {
  if (_fog_volume_size == size && _fog_volumes[0u].image.is_valid() && _fog_volumes[2u].image.is_valid() == use_filter) {
    return;
  }

  _release_fog_volumes();

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();

  const auto names = std::array{"Volumetric Fog Lighting A", "Volumetric Fog Lighting B", "Volumetric Fog Filtered", "Volumetric Fog Integrated"};

  for (auto index = std::size_t{0u}; index < _fog_volumes.size(); ++index) {
    if (index == 2u && !use_filter) {
      continue;
    }

    auto& volume = _fog_volumes[index];

    volume.image = registry.emplace<graphics::image>(graphics::image::create_info{
      .extent = size,
      .format = graphics::format::r16g16b16a16_sfloat,
      .usage = graphics::image_usage::storage | graphics::image_usage::sampled,
      .view_type = graphics::image_view_type::three_dimensional,
      .samples = graphics::samples::count_1,
      .name = names[index]
    });

    const auto view = registry.get<graphics::image>(volume.image).view();

    volume.sampled_index = bindless_table.register_sampled_volume(view);
    volume.storage_index = bindless_table.register_storage_volume(view);
  }

  // This frame's descriptor flush already ran, and the fog pass uses the volumes this frame.
  bindless_table.flush_writes();

  _fog_volume_size = size;
  _fog_has_history = false;
}

auto render_view::_release_fog_volumes() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();
  auto& frame_context = graphics_module.frame_context();

  for (auto& volume : _fog_volumes) {
    if (!volume.image.is_valid()) {
      continue;
    }

    registry.retire(volume.image, frame_context.frame_index());
    bindless_table.unregister_sampled_volume(volume.sampled_index);
    bindless_table.unregister_storage_volume(volume.storage_index);

    volume = storage_target{};
  }
}

auto render_view::_prepare_frame(render_context& context, const scene_frame& scene) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto& registry = graphics_module.resource_registry();

  const auto aspect = static_cast<std::float_t>(context.extent.x()) / static_cast<std::float_t>(context.extent.y());
  const auto projection = scenes::projection_matrix(context.view->camera, aspect);

  // _ensure_capacity sized every per-slot region for this packet.
  const auto view_count = cull_view_count(*context.packet);
  const auto command_stride = context.packet->cull_args_stride;

  // The late camera view sits after every regular cull view.
  const auto occlusion_enabled = context.view->camera.is_active && (core::engine::has_project() ? core::engine::project().occlusion_culling() : core::project::default_occlusion_culling);
  context.occlusion_enabled = occlusion_enabled;
  context.late_view_index = view_count;
  context.hiz = _hiz_image;
  context.hiz_index = _hiz_index;
  context.hiz_storage_indices = _hiz_storage_indices;

  auto& indirect_template_buffer = registry.get<graphics::buffer>(_indirect_template_buffer);

  const auto reset_culled_indirect_args = [&](const std::vector<draw_command>& commands, std::uint32_t view) {
    SBX_PROFILE_SCOPE("render_view::reset_culled_indirect_args");

    if (commands.empty()) {
      return;
    }

    // One per command and detail level, at the slots assign_lod_layout gave them; frustum_cull fills instanceCount.
    auto indirect_commands = std::vector<VkDrawIndexedIndirectCommand>(command_stride, VkDrawIndexedIndirectCommand{});

    for (const auto& command : commands) {
      for (auto level = std::uint32_t{0u}; level < command.lod_count; ++level) {
        const auto [index_count, first_index] = lod_index_range(command, level);

        auto& indirect_command = indirect_commands[command.lod_args_offset + level];
        indirect_command.indexCount = index_count;
        indirect_command.firstIndex = first_index;
      }
    }

    const auto offset = (context.slot * _culled_indirect_args_slot_capacity + static_cast<std::size_t>(view) * command_stride) * sizeof(VkDrawIndexedIndirectCommand);

    indirect_template_buffer.write(indirect_commands.data(), indirect_commands.size() * sizeof(VkDrawIndexedIndirectCommand), offset);
  };

  // Before this slot's camera-view args are overwritten: the frame that last used it has finished, so its instance counts are final.
  {
    auto& readback = registry.get<graphics::buffer>(_lod_readback_buffer);

    if (!_lod_stat_layouts[context.slot].empty()) {
      const auto slot_size = _culled_indirect_args_slot_capacity * sizeof(VkDrawIndexedIndirectCommand);

      readback.invalidate(slot_size, context.slot * slot_size);
    }

    const auto* args = static_cast<const std::byte*>(readback.mapped());

    auto triangles = std::array<std::uint64_t, max_lod_levels>{};

    for (const auto& entry : _lod_stat_layouts[context.slot]) {
      auto indirect_command = VkDrawIndexedIndirectCommand{};
      std::memcpy(&indirect_command, args + entry.args_index * sizeof(VkDrawIndexedIndirectCommand), sizeof(indirect_command));

      triangles[entry.level] += static_cast<std::uint64_t>(indirect_command.instanceCount) * entry.triangles_per_instance;
    }

    for (auto level = std::size_t{0u}; level < max_lod_levels; ++level) {
      _lod_triangles[level].store(triangles[level], std::memory_order_relaxed);
    }

    auto& layout = _lod_stat_layouts[context.slot];
    layout.clear();

    // The camera view, and with occlusion culling the late camera view's additions.
    for (const auto view : {0u, occlusion_enabled ? view_count : 0xFFFFFFFFu}) {
      if (view == 0xFFFFFFFFu) {
        continue;
      }

      for (const auto& command : context.packet->opaque_commands) {
        for (auto level = std::uint32_t{0u}; level < command.lod_count; ++level) {
          layout.push_back(lod_stat_entry{
            .args_index = context.slot * _culled_indirect_args_slot_capacity + static_cast<std::size_t>(view) * command_stride + command.lod_args_offset + level,
            // An impostor counts as the level it stands for, not as the first level of its own quad.
            .level = command.impostor == impostor_role::billboard ? command.impostor_level : level,
            .triangles_per_instance = lod_index_range(command, level).first / 3u
          });
        }
      }
    }
  }

  reset_culled_indirect_args(context.packet->opaque_commands, 0u);

  if (occlusion_enabled) {
    reset_culled_indirect_args(context.packet->opaque_commands, view_count);
  }

  // Like the LOD stats: the frame that last used this slot has finished, so its count is final.
  {
    auto& occlusion_counter_buffer = registry.get<graphics::buffer>(_occlusion_counter_buffer);
    auto* counter = static_cast<std::byte*>(occlusion_counter_buffer.mapped()) + context.slot * memory::stride_v<std::uint32_t>;

    auto culled = std::uint32_t{0u};
    occlusion_counter_buffer.invalidate(sizeof(culled), context.slot * memory::stride_v<std::uint32_t>);
    std::memcpy(&culled, counter, sizeof(culled));
    _occlusion_culled.store(culled, std::memory_order_relaxed);

    const auto reset = std::uint32_t{0u};
    std::memcpy(counter, &reset, sizeof(reset));
  }

  // A camera can opt out of the sun's cascades, e.g. a minimap.
  const auto has_sun_shadows = context.packet->has_shadow_caster && context.view->camera.render_shadows;

  if (has_sun_shadows) {
    for (auto cascade = std::uint32_t{0u}; cascade < shadow_cascade_count; ++cascade) {
      reset_culled_indirect_args(context.packet->shadow_caster_commands, 1u + cascade);
    }
  }

  // Local light tiles cull independently of the sun, so they don't depend on has_shadow_caster.
  for (auto tile = shadow_cascade_count; tile + 1u < view_count; ++tile) {
    const auto local_tile = tile - shadow_cascade_count;
    const auto& dirty = context.packet->local_shadow_dirty;

    // Only dirty tiles are culled and drawn.
    if (local_tile < dirty.size() && dirty[local_tile] == 0u) {
      continue;
    }

    reset_culled_indirect_args(context.packet->shadow_caster_commands, 1u + tile);
  }

  const auto directional_light_count = scene.directional_light_count;

  const auto& camera = context.view->camera;
  const auto slice_ratio = std::log2(camera.far_plane / camera.near_plane);
  const auto cluster_scale = static_cast<std::float_t>(light_culling_pass::cluster_dimensions.z()) / slice_ratio;
  const auto cluster_bias = -static_cast<std::float_t>(light_culling_pass::cluster_dimensions.z()) * std::log2(camera.near_plane) / slice_ratio;

  const auto cluster_tile_size = math::vector2{
    static_cast<std::float_t>(context.extent.x()) / static_cast<std::float_t>(light_culling_pass::cluster_dimensions.x()),
    static_cast<std::float_t>(context.extent.y()) / static_cast<std::float_t>(light_culling_pass::cluster_dimensions.y())
  };

  const auto counter_reset = std::uint32_t{0u};
  auto& cluster_counter_buffer = registry.get<graphics::buffer>(_cluster_counter_buffer);
  cluster_counter_buffer.write(&counter_reset, sizeof(counter_reset), context.slot * memory::stride_v<std::uint32_t>);

  auto shadow_enabled = std::uint32_t{0u};
  auto cascade_splits = math::vector4{0.0f, 0.0f, 0.0f, 0.0f};
  auto cascade_depth_bias_per_texel = math::vector4{0.0f, 0.0f, 0.0f, 0.0f};
  auto cascade_texel_world_size = math::vector4{0.0f, 0.0f, 0.0f, 0.0f};
  auto cascade_spheres = std::array<math::vector4, shadow_cascade_count>{};
  auto light_view_projections = std::array<math::matrix4x4, shadow_cascade_count>{};

  if (has_sun_shadows && directional_light_count > 0u) {
    const auto light_direction = math::vector3{context.packet->lights[0].direction};
    const auto cascades = compute_cascades(camera, aspect, light_direction, context.packet->shadow_distance);

    for (auto i = std::size_t{0u}; i < shadow_cascade_count; ++i) {
      light_view_projections[i] = cascades[i].view_projection;
      cascade_spheres[i] = cascades[i].bounding_sphere;
    }

    cascade_splits = math::vector4{cascades[0].split_distance, cascades[1].split_distance, cascades[2].split_distance, cascades[3].split_distance};
    cascade_depth_bias_per_texel = math::vector4{cascades[0].depth_bias_per_texel, cascades[1].depth_bias_per_texel, cascades[2].depth_bias_per_texel, cascades[3].depth_bias_per_texel};
    cascade_texel_world_size = math::vector4{cascades[0].texel_world_size, cascades[1].texel_world_size, cascades[2].texel_world_size, cascades[3].texel_world_size};
    shadow_enabled = 1u;
  }

  context.has_shadow_caster = shadow_enabled != 0u;
  _has_rendered_shadows = context.has_shadow_caster;
  context.shadow_maps = _shadow_map_images;
  context.shadow_map_indices = _shadow_map_indices;

  context.view_planes.clear();
  context.view_planes.push_back(math::extract_frustum_planes(projection * context.view->camera.view));

  for (const auto& view_projection : light_view_projections) {
    context.view_planes.push_back(math::extract_frustum_planes(view_projection));
  }

  for (const auto& view : context.packet->local_shadow_views) {
    context.view_planes.push_back(math::extract_frustum_planes(view.view_projection));
  }

  auto data = frame_data{};
  data.view = context.view->camera.view;
  data.projection = projection;
  data.camera_position = math::vector4{context.view->camera.position, 1.0f};
  data.light_address = scene.light_address;
  data.light_count = scene.light_count;
  data.culling_mask = camera.culling_mask.bits;
  data.camera_key = context.view->camera_key;
  data.material_address = assets_module.material_buffer_address();
  data.irradiance_index = context.irradiance_index;
  data.brdf_lut_index = context.brdf_lut_index;
  data.prefiltered_index = context.prefiltered_index;
  data.prefiltered_mip_count = context.prefiltered_mip_count;
  data.environment_intensity = context.environment_intensity;
  data.ambient_intensity = context.ambient_intensity;
  data.ambient_color = math::vector4{context.ambient_color.r(), context.ambient_color.g(), context.ambient_color.b(), 1.0f};
  if (context.view->environment.sky.mode == scenes::sky_mode::physical) {
    _ensure_atmosphere_luts();
    context.atmosphere_luts = _atmosphere_luts;
  }

  data.atmosphere = make_atmosphere_data(*context.packet, *context.view, directional_light_count, _atmosphere_luts);
  context.sun_direction = math::vector3{data.atmosphere.sun_direction};

  _prepare_volumetric_fog(context, projection * context.view->camera.view);

  data.volumetric_fog = make_volumetric_fog_data(context.view->environment.volumetric_fog, context.volumetric_fog, context.clamp_sampler_index, scene);

  const auto& wind = context.view->environment.wind;
  const auto wind_direction = wind.direction.length() > 1e-6f ? math::vector3::normalized(wind.direction) : math::vector3{1.0f, 0.0f, 0.0f};

  data.wind = math::vector4{wind_direction.x(), wind_direction.y(), wind_direction.z(), wind.speed};
  data.wind_gust = math::vector4{wind.turbulence, wind.gust_frequency, 0.0f, 0.0f};
  data.directional_light_count = directional_light_count;
  data.cluster_scale = cluster_scale;
  data.cluster_range_address = _cluster_range_addresses[context.slot];
  data.cluster_light_index_address = _cluster_light_index_addresses[context.slot];
  data.cluster_bias = cluster_bias;
  data.cluster_tile_size = cluster_tile_size;
  data.cascade_splits = cascade_splits;
  data.cascade_depth_bias_per_texel = cascade_depth_bias_per_texel;
  data.cascade_texel_world_size = cascade_texel_world_size;
  data.cascade_spheres = cascade_spheres;
  data.light_view_projections = light_view_projections;
  data.shadow_map_indices = _shadow_map_indices;
  data.shadow_enabled = shadow_enabled;
  data.frustum_planes = context.view_planes.front();
  data.scene_depth_index = _scene_depth_index;
  data.near_plane = camera.near_plane;
  data.far_plane = camera.far_plane;
  data.render_target_size = math::vector2{static_cast<std::float_t>(context.extent.x()), static_cast<std::float_t>(context.extent.y())};
  data.shadow_sampler_index = scene.shadow_sampler_index;
  data.shadow_cascade_debug = scene.is_shadow_cascade_debug_enabled ? 1u : 0u;
  data.shadow_depth_bias = context.packet->shadow_depth_bias;
  data.shadow_normal_bias = context.packet->shadow_normal_bias;
  data.shadow_penumbra_scale = std::tan(math::to_radians(math::degree{context.packet->shadow_angular_diameter}).value() * 0.5f);
  data.contact_shadow_length = context.packet->contact_shadow_length;
  data.ambient_occlusion_index = context.view->camera.post_process.ambient_occlusion.enabled ? _ambient_occlusion_index : 0xFFFFFFFFu;
  data.local_shadow_view_count = scene.local_shadow_view_count;
  data.local_shadow_view_address = scene.local_shadow_view_address;
  data.local_shadow_atlas_index = scene.local_shadow_atlas_index;

  // An error of e world units at distance d covers e * lod_projection_scale / d pixels; for an orthographic camera, e * lod_projection_scale at every distance.
  const auto lod_bias = core::engine::has_project() ? core::engine::project().lod_bias() : core::project::default_lod_bias;
  data.lod_projection_scale = static_cast<std::float_t>(context.extent.y()) / (2.0f * scenes::half_height_at(camera, 1.0f));
  // Above 1 tolerates less error, keeping detail longer.
  data.lod_error_threshold = lod_error_pixels / std::max(lod_bias, 0.01f);
  data.shadow_lod_error_threshold = data.lod_error_threshold * shadow_lod_error_scale;

  data.occlusion_visibility_address = _occlusion_visibility_address;
  data.occlusion_culled_counter_address = _occlusion_counter_addresses[context.slot];
  data.hiz_index = _hiz_index;
  data.hiz_width = hiz_width;
  data.hiz_height = hiz_height;
  data.hiz_mip_count = hiz_mip_count;
  data.occlusion_enabled = occlusion_enabled ? 1u : 0u;

  data.decal_address = scene.decal_address;
  data.decal_count = scene.decal_count;

  data.probe_address = scene.probe_address;
  data.probe_count = scene.probe_count;

  auto& frame_buffer = registry.get<graphics::buffer>(_frame_buffer);
  frame_buffer.write(&data, sizeof(frame_data), context.slot * memory::stride_v<frame_data>);

  context.frame_address = _frame_addresses[context.slot];
  context.inverse_view_projection = math::matrix4x4::inverted(projection * context.view->camera.view);

  context.cluster_aabb_address = _cluster_aabb_addresses[context.slot];
  context.cluster_range_address = data.cluster_range_address;
  context.cluster_light_index_address = data.cluster_light_index_address;
  context.cluster_counter_address = _cluster_counter_addresses[context.slot];

  context.culled_indirect_args_buffer = _culled_indirect_args_buffer;
  context.indirect_template_buffer = _indirect_template_buffer;
  context.culled_indirect_args_address = _culled_indirect_args_addresses[context.slot];
  context.culled_indirect_args_slot_offset = static_cast<std::uint32_t>(context.slot * _culled_indirect_args_slot_capacity);
  context.culled_transform_address = _culled_transform_addresses[context.slot];
  context.culled_indirect_args_view_stride = command_stride;
  context.culled_transform_view_stride = context.packet->cull_transform_stride;
  context.instanced_culled_address = _instanced_culled_addresses[context.slot];
}

} // namespace sbx::render
