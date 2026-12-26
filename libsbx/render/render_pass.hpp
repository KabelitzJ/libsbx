// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_RENDER_PASS_HPP_
#define LIBSBX_RENDER_RENDER_PASS_HPP_

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/utility/noncopyable.hpp>
#include <libsbx/memory/observer_ptr.hpp>
#include <libsbx/memory/bytes.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>
#include <libsbx/graphics/pipeline/graphics_pipeline.hpp>
#include <libsbx/graphics/pipeline/compute_pipeline.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/shader_graph.hpp>

#include <libsbx/render/render_packet.hpp>

namespace sbx::render {

inline constexpr auto shadow_cascade_count = std::uint32_t{4u};
inline constexpr auto shadow_map_resolution = std::uint32_t{2048u};

// The camera view's second pass under two-phase occlusion culling: instances the depth pyramid revealed after the early depth pass.
// Passed where a shadow view or 0xFFFFFFFF (the camera) goes; drawing it pushes 0xFFFFFFFF, since shaders see a camera draw.
inline constexpr auto late_camera_view = std::uint32_t{0xFFFFFFFEu};

// The depth pyramid for occlusion culling: a fixed size, scaled from whatever the render resolution is.
inline constexpr auto hiz_width = std::uint32_t{1024u};
inline constexpr auto hiz_height = std::uint32_t{512u};
inline constexpr auto hiz_mip_count = std::uint32_t{11u}; // down to 1x1

// Detail levels a draw command can pick from: the submesh and up to 4 cooked simplifications. Mirrored by frustum_cull_common.slang.
inline constexpr auto max_lod_levels = std::uint32_t{5u};

// A detail level is used while its error stays under this many pixels on screen, divided by the project's LOD bias.
inline constexpr auto lod_error_pixels = 1.0f;

// Shadow views accept this much more error: shadows are blurred and seen at an angle, so coarser casters rarely show.
// An impostor's error is multiplied by it in the shadow list, so the impostor casts shadows no sooner than it is seen.
inline constexpr auto shadow_lod_error_scale = 2.0f;

// The local light shadow atlas (spot and point lights): one square depth image their tiles are packed into.
inline constexpr auto local_shadow_atlas_resolution = std::uint32_t{4096u};

/**
 * @brief How many views frustum_cull_pass culls this frame.
 *
 * View 0 is the camera (opaque_commands); view 1 + s is shadow view s (shadow_caster_commands), where s below shadow_cascade_count is a sun cascade and the rest are the packet's local light shadow tiles.
 *
 * @param packet The frame's packet.
 *
 * @return The view count.
 */
[[nodiscard]] inline auto cull_view_count(const render_packet& packet) -> std::uint32_t {
  return 1u + shadow_cascade_count + static_cast<std::uint32_t>(packet.local_shadow_views.size());
}

// The physical sky's lookup tables (atmosphere_pass); mirrored by shaders/atmosphere.slang.
inline constexpr auto transmittance_lut_size = math::vector2u{256u, 64u};
inline constexpr auto multiscattering_lut_size = math::vector2u{32u, 32u};
inline constexpr auto sky_view_lut_size = math::vector2u{192u, 108u};

// PCF quality tier for cascaded shadows; must match shaders/shadows/csm.slang (0 = 4 taps, 1 = 8, 2 = 16).
inline constexpr auto shadow_pcf_quality = std::uint32_t{0u};

/** @brief Per-frame state handed to every pass, filled once by the module before the pass list runs. */
/** @brief One camera's finished image as the screen output composites it. */
struct screen_view {
  scenes::pixel_rect rect{};
  std::uint32_t image_index{0u};
  bool is_transparent{false};
}; // struct screen_view

/** @brief An image a compute pass writes, with its sampled and storage bindless indices. */
struct storage_target {
  graphics::image_handle image{};
  std::uint32_t sampled_index{0u};
  std::uint32_t storage_index{0u};
}; // struct storage_target

/** @brief What volumetric_fog_pass works on this frame; the volumes belong to render_view. */
struct volumetric_fog_targets {
  bool is_active{false};
  bool use_filter{true};
  math::vector3u size{};
  storage_target lighting{};   // this frame's lit froxels
  storage_target history{};    // last frame's lit froxels, shader-readable
  storage_target filtered{};   // only with use_filter
  storage_target integrated{}; // what the forward shaders sample
  math::matrix4x4 previous_view_projection{math::matrix4x4::identity};
  math::vector4 jitter{0.5f, 0.5f, 0.5f, 0.0f}; // xyz: where in each froxel this frame samples; w: how much of history to keep, 0 without one
}; // struct volumetric_fog_targets

struct render_context {
  memory::observer_ptr<graphics::command_buffer> command_buffer;
  memory::observer_ptr<const render_packet> packet;
  memory::observer_ptr<const view_packet> view;

  // The screen output's inputs, in drawing order; only set while the output is recorded.
  std::span<const screen_view> screen_views{};

  std::uint64_t frame_index{0u};
  std::uint32_t slot{0u};

  std::float_t time{0.0f};
  std::float_t delta_time{0.0f};

  math::vector2u extent{};

  math::vector2u swapchain_extent{};

  std::uint32_t environment_index{0xFFFFFFFFu};
  std::float_t environment_intensity{1.0f};
  std::float_t ambient_intensity{1.0f};
  math::color ambient_color{0.0f, 0.0f, 0.0f, 1.0f}; // the ambient light where irradiance_index is unset
  std::uint32_t irradiance_index{0xFFFFFFFFu};
  std::uint32_t brdf_lut_index{0xFFFFFFFFu};
  std::uint32_t prefiltered_index{0xFFFFFFFFu};
  std::uint32_t prefiltered_mip_count{0u};
  math::matrix4x4 inverse_view_projection{math::matrix4x4::identity};

  graphics::image_handle depth{};
  // Single-sample depth (depth_pre_pass's resolve, or its copy without MSAA), shader_read_only_optimal after that pass.
  graphics::image_handle scene_depth{};
  std::uint32_t scene_depth_index{0u};

  // ambient_occlusion_pass's half-resolution targets (raw -> blurred): sampled and storage indices.
  graphics::image_handle ambient_occlusion_raw{};
  graphics::image_handle ambient_occlusion{};
  std::uint32_t ambient_occlusion_raw_index{0u};
  std::uint32_t ambient_occlusion_index{0u};
  std::uint32_t ambient_occlusion_raw_storage_index{0u};
  std::uint32_t ambient_occlusion_storage_index{0u};
  graphics::image_handle color{};
  graphics::image_handle color_msaa{};
  std::uint32_t color_index{0u};

  // tonemap_pass's output, which fxaa_pass reads.
  std::uint32_t ldr_index{0u};

  // The tonemapped, presentable result, shader-readable before any compositor runs. Only fresh when a camera was active.
  graphics::image_handle final_image{};
  std::uint32_t final_image_index{0u};

  graphics::image_handle accumulator{};
  graphics::image_handle accumulator_msaa{};
  std::uint32_t accumulator_index{0u};
  graphics::image_handle revealage{};
  graphics::image_handle revealage_msaa{};
  std::uint32_t revealage_index{0u};

  // Half-resolution blurred bloom, shader-readable by the time tonemap_pass runs even if bloom is off.
  graphics::image_handle bloom_upsample{};
  std::uint32_t bloom_upsample_index{0u};

  // selection_outline_pass: the selected-geometry mask and the jump flood ping-pong targets.
  std::uint32_t selection_mask_index{0u};
  std::array<std::uint32_t, 2u> jump_flood_indices{};

  graphics::buffer::address_type frame_address{0u};
  graphics::buffer::address_type transform_address{0u};
  std::uint32_t instance_count{0u};
  std::uint32_t sampler_index{0u};
  std::uint32_t clamp_sampler_index{0u};

  // frustum_cull_pass output for opaque_commands: one indirect draw per command and the compacted visible transforms. Only depth_pre_pass and opaque_pass use these.
  graphics::buffer_handle culled_indirect_args_buffer{};
  // The CPU writes this frame's reset args here; the early frustum_cull_pass copies them into culled_indirect_args_buffer.
  graphics::buffer_handle indirect_template_buffer{};
  graphics::buffer::address_type culled_indirect_args_address{0u};
  // This frame's slot in the shared indirect args ring buffer, in commands, not bytes.
  std::uint32_t culled_indirect_args_slot_offset{0u};
  graphics::buffer::address_type culled_transform_address{0u};
  // Per cull view strides: view v's args start v * culled_indirect_args_view_stride commands in, its transforms v * culled_transform_view_stride transforms in.
  std::uint32_t culled_indirect_args_view_stride{0u};
  std::uint32_t culled_transform_view_stride{0u};
  // This slot's region of the instanced culled pool; see instanced_transform_address.
  graphics::buffer::address_type instanced_culled_address{0u};

  // This frame's region of the joint palette, written by the CPU every frame and read by skin_pass.
  graphics::buffer::address_type joint_palette_address{0u};

  graphics::buffer::address_type cluster_aabb_address{0u};
  graphics::buffer::address_type cluster_range_address{0u};
  graphics::buffer::address_type cluster_light_index_address{0u};
  graphics::buffer::address_type cluster_counter_address{0u};

  // GPU-path particle pools, ping-ponged by frame_index % 2. draw_args is only valid after particle_simulate_pass has run.
  graphics::buffer::address_type particle_additive_particles_address{0u};
  graphics::buffer::address_type particle_additive_alive_list_address{0u};
  graphics::buffer::address_type particle_additive_emitters_address{0u};
  graphics::buffer_handle particle_additive_draw_args{};
  graphics::buffer::address_type particle_alpha_particles_address{0u};
  graphics::buffer::address_type particle_alpha_alive_list_address{0u};
  graphics::buffer::address_type particle_alpha_emitters_address{0u};
  graphics::buffer_handle particle_alpha_draw_args{};

  bool show_grid{false};

  bool wireframe{false}; // opaque_pass draws with line pipelines
  bool is_capture{false}; // a cubemap capture face: editor overlays stay out of it

  bool has_shadow_caster{false};
  std::array<graphics::image_handle, shadow_cascade_count> shadow_maps{};
  std::array<std::uint32_t, shadow_cascade_count> shadow_map_indices{};

  // Two-phase occlusion culling of the camera view (see frustum_cull_pass); off means a plain frustum cull.
  bool occlusion_enabled{false};
  // The late camera view's block in the culled buffers: right after every regular cull view.
  std::uint32_t late_view_index{0u};
  graphics::image_handle hiz{};
  std::uint32_t hiz_index{0u};
  std::array<std::uint32_t, hiz_mip_count> hiz_storage_indices{};

  // atmosphere_pass's lookup tables: transmittance, multiple scattering, sky view; set while the view's sky is physical.
  std::array<storage_target, 3u> atmosphere_luts{};
  // Toward the physical sky's sun.
  math::vector3 sun_direction{0.0f, 1.0f, 0.0f};

  volumetric_fog_targets volumetric_fog{};

  // The frustum planes of the camera, then of every shadow view; see is_outside_view.
  std::vector<std::array<math::vector4, 6u>> view_planes{};
}; // struct render_context

/**
 * @brief Whether a cull view can't see a command at all, so neither its cull dispatch nor its draws need recording.
 *
 * Only commands with a single instance are tested; the GPU culls the others instance by instance.
 *
 * @param context The frame's render context.
 * @param command The draw command.
 * @param cascade_index A shadow view, 0xFFFFFFFF for the camera, or late_camera_view.
 *
 * @return True if the command's only instance lies outside the view.
 */
[[nodiscard]] auto is_outside_view(const render_context& context, const draw_command& command, std::uint32_t cascade_index) -> bool;

/**
 * @brief Which block of the culled buffers a draw or cull of @p cascade_index uses.
 *
 * @param context The frame's render context.
 * @param cascade_index A shadow view, 0xFFFFFFFF for the camera, or late_camera_view.
 *
 * @return 0 for the camera, context.late_view_index for the late camera view, 1 + the shadow view otherwise.
 */
[[nodiscard]] auto cull_view_index(const render_context& context, std::uint32_t cascade_index) -> std::uint32_t;

/**
 * @brief Where an instanced draw's visible transforms for a cull view live in the instanced culled pool; frustum_cull_pass writes them there.
 *
 * @param context The frame's render context.
 * @param command The instanced draw command.
 * @param cascade_index The shadow view (see cull_view_count), or 0xFFFFFFFF for the camera view.
 * @param level The LOD level.
 *
 * @return The address of the visible transforms.
 */
auto instanced_transform_address(const render_context& context, const draw_command& command, std::uint32_t cascade_index, std::uint32_t level) -> graphics::buffer::address_type;

struct push_constants {
  graphics::buffer::address_type frame_address;
  graphics::buffer::address_type vertex_address;
  graphics::buffer::address_type transform_address;
  std::uint32_t transform_offset;
  std::uint32_t material_index;
  std::uint32_t sampler_index;
  std::uint32_t clamp_sampler_index;
  std::uint32_t cascade_index{0xFFFFFFFFu}; // the shadow view being drawn (see cull_view_count), 0xFFFFFFFF for the camera

  // Only for shader graph Time/Delta Time nodes; other shaders declare a prefix of this struct.
  std::float_t time{0.0f};
  std::float_t delta_time{0.0f};
}; // struct push_constants

static_assert(sizeof(push_constants) <= 128u, "Push constants must not exceed 128 bytes.");

/** @brief A render stage using dynamic rendering. Owns its pipelines, targets and barriers; the module owns only the swapchain transitions. */
class render_pass : public utility::noncopyable {

public:

  inline static constexpr auto hdr_format = graphics::format::r16g16b16a16_sfloat;

  virtual ~render_pass() = default;

  [[nodiscard]] virtual auto name() const -> std::string_view = 0;

  virtual auto execute(render_context& context) -> void = 0;

}; // class render_pass

/** @brief What a custom material compiles: a shader graph's generated file or a hand-written surface shader. */
struct material_shader_source {
  std::string path;
  // Part of the shader_cache key, so an edited code shader compiles anew. 0 for graphs, whose path already changes per generation.
  std::uint64_t generation{0u};
  // Without depth_vertex_main/depth_fragment_main, the depth pre-pass and shadow pass draw the material with their built-in pipeline instead.
  bool has_depth_entry_points{true};
  // A code shader's generated load_properties, appended to its source when it compiles; null for graphs and code shaders without a `properties` struct.
  std::shared_ptr<const std::string> material_loader{};
  // Whether the opaque pass may draw this material with a depth test of equal: it is alpha masked, its depth entry points clip like its color stage, and both come from the same vertex positions.
  // The color stage still tests alpha itself, so it never shades a fragment it would not keep.
  bool depth_equal{false};
}; // struct material_shader_source

/**
 * @brief Resolves a custom material's pipeline on demand, swapping its shader and cull mode into the pass's own pipeline template.
 *
 * Returns null when the shader has no usable pipeline (codegen or compilation failed); the caller skips the draw.
 * Every depth or color writing pass supplies one, since a custom vertex stage can displace the mesh.
 */
using custom_pipeline_resolver = std::function<memory::observer_ptr<graphics::graphics_pipeline>(const material_shader_source& source, bool is_double_sided)>;

/**
 * @brief The shader a custom material renders with.
 *
 * Reads only fields of the shader the main thread doesn't rewrite on reload — callable from the render thread.
 *
 * @param material The material.
 *
 * @return The source, or nullopt for built-in materials, when nothing is assigned, while the shader graph or code shader is still loading, or when the code shader isn't a surface shader.
 */
[[nodiscard]] auto shader_source_of(const assets::material& material) -> std::optional<material_shader_source>;

/**
 * @brief Shared body of every pass's custom pipeline resolver: compiles the shader on first use, fills it into @p pipeline_template and fetches the pipeline from pipeline_cache.
 *
 * @param source The shader to use.
 * @param entry_points The entry points to request.
 * @param pipeline_template The pass's pipeline state, already set up.
 * @param pass_label Used for the pipeline name and warnings.
 *
 * @return The pipeline, or null (after a warning) if @p source fails to compile.
 */
[[nodiscard]] auto resolve_custom_pipeline(const material_shader_source& source, std::span<const graphics::shader_compiler::entry_point_request> entry_points, graphics::graphics_pipeline::create_info pipeline_template, std::string_view pass_label) -> memory::observer_ptr<graphics::graphics_pipeline>;

/**
 * @brief Draws unculled commands directly, one draw per command, skipping instanced ones (which only exist culled).
 *
 * Camera draws skip commands whose layer is outside the view camera's culling mask.
 *
 * @param context The frame's render context.
 * @param commands The commands to draw.
 * @param pipelines The pass's pipelines, indexed by draw_command::pipeline_id (bit 0 double-sided, bit 1 unlit).
 * @param cascade_index The shadow view drawn into, or 0xFFFFFFFF for the camera.
 * @param resolve_custom_pipeline Resolver for custom-shader materials.
 */
auto submit_draw_commands(render_context& context, const std::vector<draw_command>& commands, const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, std::uint32_t cascade_index = 0xFFFFFFFFu, const custom_pipeline_resolver& resolve_custom_pipeline = {}) -> void;

/**
 * @brief Like submit_draw_commands, but for commands frustum_cull_pass already culled: draws indirectly from the culled args and fetches instances from the compacted transforms.
 *
 * @param context The frame's render context.
 * @param commands The culled command list (opaque_commands, or shadow_caster_commands per cascade).
 * @param pipelines The pass's pipelines, indexed by draw_command::pipeline_id (bit 0 double-sided, bit 1 unlit).
 * @param resolve_custom_pipeline Resolver for custom-shader materials.
 * @param cascade_index The shadow view whose cull results to draw (see cull_view_count), or 0xFFFFFFFF for the camera.
 * @param solid_pipelines Depth passes' pipelines without a fragment stage, used for built-in materials that never discard: not alpha masked and with one detail level. Null to always use @p pipelines.
 * @param masked_pipelines The pipelines for built-in alpha masked materials, used instead of @p pipelines for them; the opaque pass passes the ones with a depth test of equal. Null to always use @p pipelines.
 */
auto submit_draw_commands_indirect(render_context& context, const std::vector<draw_command>& commands, const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, const custom_pipeline_resolver& resolve_custom_pipeline = {}, std::uint32_t cascade_index = 0xFFFFFFFFu, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>> solid_pipelines = {}, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>> masked_pipelines = {}) -> void;

/**
 * @brief Retires every valid handle in @p buffers, for the destructor of a pass that grows its own per-frame buffers.
 *
 * The render graph is only torn down after a device wait, so retiring at the current frame is safe.
 *
 * @tparam Size The number of buffers.
 *
 * @param buffers The pass's buffers; each is reset to an invalid handle.
 */
template<std::size_t Size>
auto retire_buffers(std::array<graphics::buffer_handle, Size>& buffers) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  const auto frame_index = graphics_module.frame_context().frame_index();

  for (auto& buffer : buffers) {
    if (buffer.is_valid()) {
      graphics_module.resource_registry().retire(buffer, frame_index);
      buffer = graphics::buffer_handle{};
    }
  }
}

/**
 * @brief Compiles one compute entry point of an engine shader and fetches its pipeline from the cache.
 *
 * @param path The shader, e.g. engine://shaders/passes/atmosphere_luts.slang.
 * @param entry_point The compute entry point.
 * @param name The pipeline's debug name.
 *
 * @return The pipeline.
 */
auto load_compute_pipeline(std::string_view path, std::string_view entry_point, std::string_view name) -> memory::observer_ptr<graphics::compute_pipeline>;

/**
 * @brief Records a layout transition of a single-mip, single-layer image.
 *
 * @param command_buffer The command buffer to record into.
 * @param image The image.
 * @param from The current layout, or undefined to discard the contents.
 * @param to The new layout.
 * @param src_stage The stages that must finish before the transition.
 * @param src_access The writes those stages made that must be visible.
 * @param dst_stage The stages that wait for the transition.
 * @param dst_access The accesses those stages make.
 */
auto transition(graphics::command_buffer& command_buffer, graphics::image& image, graphics::image_layout from, graphics::image_layout to, VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) -> void;

auto bind_globals(render_context& context) -> void;

auto bind_globals(render_context& context, const math::vector2u& extent) -> void;

auto bind_compute_globals(render_context& context) -> void;

template<typename Type>
auto write_push_constants(render_context& context, const Type& data) -> void {
  context.command_buffer->push_constants(memory::as_bytes(data));
}

/**
 * @brief Fills a single-mip storage image with one compute dispatch: discards its contents once earlier compute and fragment reads are done, dispatches, and leaves it readable by compute and fragment shaders.
 *
 * @tparam Push The pipeline's push constants.
 *
 * @param context The frame's render context.
 * @param pipeline The compute pipeline.
 * @param image The image the dispatch writes.
 * @param push The push constants.
 * @param groups The workgroup counts.
 */
template<typename Push>
auto dispatch_to_image(render_context& context, graphics::compute_pipeline& pipeline, graphics::image_handle image, const Push& push, const math::vector3u& groups) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();
  auto& command_buffer = *context.command_buffer;
  auto& target = registry.get<graphics::image>(image);

  constexpr auto readers = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

  transition(command_buffer, target, graphics::image_layout::undefined, graphics::image_layout::general, readers, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

  command_buffer.bind_pipeline(pipeline);

  write_push_constants(context, push);

  command_buffer.dispatch(groups.x(), groups.y(), groups.z());

  transition(command_buffer, target, graphics::image_layout::general, graphics::image_layout::shader_read_only_optimal, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, readers, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

} // namespace sbx::render

#endif // LIBSBX_RENDER_RENDER_PASS_HPP_
