// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/opaque_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

namespace sbx::render {

auto opaque_pass::_make_pipeline(memory::observer_ptr<const graphics::shader> shader, graphics::cull_mode cull, const std::string& name, graphics::polygon_mode polygon_mode, std::optional<graphics::depth_bias> depth_bias, bool depth_equal) -> memory::observer_ptr<graphics::graphics_pipeline> {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& pipeline_cache = graphics_module.pipeline_cache();

  return pipeline_cache.get(graphics::graphics_pipeline::create_info{
    .shader = shader,
    .color_formats = {render_pass::hdr_format},
    .depth_format = graphics::format::d32_sfloat,
    .polygon_mode = polygon_mode,
    .cull_mode = cull,
    .front_face = graphics::front_face::counter_clockwise,
    .depth_bias = depth_bias,
    .depth_test = true,
    .depth_write = false,
    .depth_compare = depth_equal ? graphics::compare_operation::equal : graphics::compare_operation::less_or_equal,
    .samples = _samples,
    .specialization_constants = {{0u, shadow_pcf_quality}},
    .name = name
  });
}

auto opaque_pass::_resolve_custom_pipeline(const material_shader_source& source, bool is_double_sided) -> memory::observer_ptr<graphics::graphics_pipeline> {
  const auto entry_points = std::array<graphics::shader_compiler::entry_point_request, 2u>{
    graphics::shader_compiler::entry_point_request{VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    graphics::shader_compiler::entry_point_request{VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main", "opaque_shading_policy"}
  };

  const auto use_depth_equal = _masked_depth_equal && source.depth_equal;

  return resolve_custom_pipeline(source, entry_points, graphics::graphics_pipeline::create_info{
    .color_formats = {render_pass::hdr_format},
    .depth_format = graphics::format::d32_sfloat,
    .cull_mode = is_double_sided ? graphics::cull_mode::none : graphics::cull_mode::back,
    .front_face = graphics::front_face::counter_clockwise,
    .depth_test = true,
    .depth_write = false,
    .depth_compare = use_depth_equal ? graphics::compare_operation::equal : graphics::compare_operation::less_or_equal,
    .samples = _samples,
    .specialization_constants = {{0u, shadow_pcf_quality}},
  }, use_depth_equal ? "Mesh Opaque Depth Equal" : "Mesh Opaque");
}

opaque_pass::opaque_pass(graphics::samples samples)
: _samples{samples} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();

  const auto pbr_entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main_pbr", "opaque_shading_policy"}
  };

  const auto unlit_entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main_unlit", "opaque_shading_policy"}
  };

  const auto wireframe_entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main_wireframe", "opaque_shading_policy"}
  };

  const auto& pbr_shader = shader_cache.get({"engine://shaders/pbr/geometry.slang", pbr_entry_points});
  const auto& unlit_shader = shader_cache.get({"engine://shaders/pbr/geometry.slang", unlit_entry_points});
  const auto& wireframe_shader = shader_cache.get({"engine://shaders/pbr/geometry.slang", wireframe_entry_points});

  _pipelines[0] = _make_pipeline(pbr_shader, graphics::cull_mode::back, "Mesh Opaque");
  _pipelines[1] = _make_pipeline(pbr_shader, graphics::cull_mode::none, "Mesh Opaque Double-Sided");
  _pipelines[2] = _make_pipeline(unlit_shader, graphics::cull_mode::back, "Mesh Opaque Unlit");
  _pipelines[3] = _make_pipeline(unlit_shader, graphics::cull_mode::none, "Mesh Opaque Unlit Double-Sided");

  _masked_pipelines[0] = _make_pipeline(pbr_shader, graphics::cull_mode::back, "Mesh Opaque Masked", graphics::polygon_mode::fill, std::nullopt, true);
  _masked_pipelines[1] = _make_pipeline(pbr_shader, graphics::cull_mode::none, "Mesh Opaque Masked Double-Sided", graphics::polygon_mode::fill, std::nullopt, true);
  _masked_pipelines[2] = _make_pipeline(unlit_shader, graphics::cull_mode::back, "Mesh Opaque Masked Unlit", graphics::polygon_mode::fill, std::nullopt, true);
  _masked_pipelines[3] = _make_pipeline(unlit_shader, graphics::cull_mode::none, "Mesh Opaque Masked Unlit Double-Sided", graphics::polygon_mode::fill, std::nullopt, true);

  const auto wireframe_depth_bias = std::optional{graphics::depth_bias{.constant_factor = -2.0f, .slope_factor = -2.0f}};

  _wireframe_pipelines[0] = _make_pipeline(wireframe_shader, graphics::cull_mode::back, "Mesh Opaque Wireframe", graphics::polygon_mode::line, wireframe_depth_bias);
  _wireframe_pipelines[1] = _make_pipeline(wireframe_shader, graphics::cull_mode::none, "Mesh Opaque Double-Sided Wireframe", graphics::polygon_mode::line, wireframe_depth_bias);
  _wireframe_pipelines[2] = _wireframe_pipelines[0];
  _wireframe_pipelines[3] = _wireframe_pipelines[1];
}

auto opaque_pass::declare(graphics_pass_builder& builder, const graph_resources& resources) -> void {
  builder.reads_buffer(resources.culled_indirect_args_buffer, graphics::pipeline_stage::draw_indirect, graphics::access::indirect_command_read);
  builder.reads_buffer(resources.culled_transform_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.instanced_culled_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.skin_scratch_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.cluster_range_buffer, graphics::pipeline_stage::fragment_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.cluster_light_index_buffer, graphics::pipeline_stage::fragment_shader, graphics::access::shader_read);

  // Sampled through bindless by the ambient term.
  builder.reads_image(resources.ambient_occlusion, graphics::pipeline_stage::fragment_shader, graphics::access::shader_sampled_read, graphics::image_layout::shader_read_only_optimal);

  // Sampled through bindless by the sun's lighting (csm.slang).
  for (const auto shadow_map : resources.shadow_maps) {
    builder.reads_image(shadow_map, graphics::pipeline_stage::fragment_shader, graphics::access::shader_sampled_read, graphics::image_layout::shader_read_only_optimal);
  }

  // Sampled through bindless by spot and point lights (shadows/local.slang).
  builder.reads_image(resources.local_shadow_atlas, graphics::pipeline_stage::fragment_shader, graphics::access::shader_sampled_read, graphics::image_layout::shader_read_only_optimal);

  auto group = render_attachment_group{.extent = resources.extent};

  group.colors.push_back(color_attachment_slot{
    .image = resources.color_msaa,
    .store_op = graphics::attachment_store_op::store,
    .clear_value = math::color{0.05f, 0.05f, 0.08f, 1.0f},
    .resolve_image = resources.color
  });

  // depth_pre_pass wrote it, so the compiler emits the barrier here even though this slot only reads.
  group.depth = depth_attachment_slot{.image = resources.depth};

  builder.add_group(group);
}

auto opaque_pass::execute(render_context& context, std::uint32_t /*group*/) -> void {
  SBX_PROFILE_SCOPE("opaque_pass::execute");
  SBX_STATS_SCOPE("opaque_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "opaque_pass::execute");

  if (!context.view->camera.is_active) {
    return;
  }

  bind_globals(context);

  _masked_depth_equal = core::engine::has_project() ? core::engine::project().masked_depth_equal() : core::project::default_masked_depth_equal;

  const auto masked_pipelines = _masked_depth_equal ? memory::make_observer<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>>(_masked_pipelines) : memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>>{};

  const auto resolve_custom_pipeline = [this](const material_shader_source& source, bool is_double_sided) { return _resolve_custom_pipeline(source, is_double_sided); };

  // The camera view, then what the occlusion cull found the early depth pass had missed.
  const auto draw = [&](const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, auto masked) {
    submit_draw_commands_indirect(context, context.packet->opaque_commands, pipelines, resolve_custom_pipeline, 0xFFFFFFFFu, {}, masked);

    if (context.occlusion_enabled) {
      submit_draw_commands_indirect(context, context.packet->opaque_commands, pipelines, resolve_custom_pipeline, late_camera_view, {}, masked);
    }
  };

  draw(_pipelines, masked_pipelines);

  // Overlay: retraces edges on top of the fill, depth-biased to avoid z-fighting.
  if (context.wireframe) {
    draw(_wireframe_pipelines, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>>{});
  }
}

} // namespace sbx::render
