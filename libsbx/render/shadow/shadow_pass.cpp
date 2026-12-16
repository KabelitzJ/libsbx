// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/shadow/shadow_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <array>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <vulkan/vulkan.h>

#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

namespace sbx::render {

auto create_shadow_caster_pipelines(std::string_view name, bool has_fragment_stage) -> std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u> {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& pipeline_cache = graphics_module.pipeline_cache();

  auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"}
  };

  if (has_fragment_stage) {
    entry_points.push_back({VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main"});
  }

  const auto& shader = shader_cache.get({"engine://shaders/passes/shadow.slang", entry_points});

  const auto make = [&](graphics::cull_mode cull, const std::string& pipeline_name) {
    return pipeline_cache.get(graphics::graphics_pipeline::create_info{
      .shader = shader,
      .color_formats = {},
      .depth_format = graphics::format::d32_sfloat,
      .cull_mode = cull,
      .front_face = graphics::front_face::counter_clockwise,
      .depth_clamp = true,
      .depth_test = true,
      .depth_write = true,
      .depth_compare = graphics::compare_operation::less_or_equal,
      .samples = graphics::samples::count_1,
      .name = pipeline_name
    });
  };

  // Back-face culling like the color pass: culling front faces would drop open meshes' entire light-facing surface. The receiver normal offset and bias handle acne.
  auto pipelines = std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>{};
  pipelines[0] = make(graphics::cull_mode::back, std::string{name});
  pipelines[1] = make(graphics::cull_mode::none, fmt::format("{} Double-Sided", name));
  pipelines[2] = pipelines[0];
  pipelines[3] = pipelines[1];

  return pipelines;
}

auto resolve_shadow_caster_pipeline(const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, const material_shader_source& source, bool is_double_sided, std::string_view name) -> memory::observer_ptr<graphics::graphics_pipeline> {
  if (!source.has_depth_entry_points) {
    return pipelines[is_double_sided ? 1u : 0u];
  }

  const auto entry_points = std::array<graphics::shader_compiler::entry_point_request, 2u>{
    graphics::shader_compiler::entry_point_request{VK_SHADER_STAGE_VERTEX_BIT, "depth_vertex_main"},
    graphics::shader_compiler::entry_point_request{VK_SHADER_STAGE_FRAGMENT_BIT, "depth_fragment_main"}
  };

  return resolve_custom_pipeline(source, entry_points, graphics::graphics_pipeline::create_info{
    .color_formats = {},
    .depth_format = graphics::format::d32_sfloat,
    .cull_mode = is_double_sided ? graphics::cull_mode::none : graphics::cull_mode::back,
    .front_face = graphics::front_face::counter_clockwise,
    .depth_clamp = true,
    .depth_test = true,
    .depth_write = true,
    .depth_compare = graphics::compare_operation::less_or_equal,
    .samples = graphics::samples::count_1,
  }, name);
}

shadow_pass::shadow_pass()
: _pipelines{create_shadow_caster_pipelines("Shadow Cascade")},
  _solid_pipelines{create_shadow_caster_pipelines("Shadow Cascade Solid", false)} { }

auto shadow_pass::declare(graphics_pass_builder& builder, const graph_resources& resources) -> void {
  builder.reads_buffer(resources.culled_indirect_args_buffer, graphics::pipeline_stage::draw_indirect, graphics::access::indirect_command_read);
  builder.reads_buffer(resources.culled_transform_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.instanced_culled_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.skin_scratch_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);

  const auto shadow_extent = math::vector2u{shadow_map_resolution, shadow_map_resolution};

  for (auto cascade = std::uint32_t{0u}; cascade < shadow_cascade_count; ++cascade) {
    auto group = render_attachment_group{.extent = shadow_extent};

    group.depth = depth_attachment_slot{
      .image = resources.shadow_maps[cascade],
      .access_mask = graphics::access::depth_stencil_attachment_write | graphics::access::depth_stencil_attachment_read,
      .store_op = graphics::attachment_store_op::store,
      .clear_value = graphics::depth_stencil_clear_value{1.0f, 0u}
    };

    builder.add_group(group);
  }
}

auto shadow_pass::should_execute(const render_context& context, std::uint32_t /*cascade*/) const -> bool {
  return context.has_shadow_caster;
}

auto shadow_pass::execute(render_context& context, std::uint32_t cascade) -> void {
  SBX_PROFILE_SCOPE("shadow_pass::execute");
  SBX_STATS_SCOPE("shadow_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "shadow_pass::execute");

  const auto shadow_extent = math::vector2u{shadow_map_resolution, shadow_map_resolution};

  bind_globals(context, shadow_extent);
  submit_draw_commands_indirect(context, context.packet->shadow_caster_commands, _pipelines, [this](const material_shader_source& source, bool is_double_sided) { return resolve_shadow_caster_pipeline(_pipelines, source, is_double_sided, "Shadow Cascade"); }, cascade, memory::make_observer<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>>(_solid_pipelines));
}

} // namespace sbx::render
