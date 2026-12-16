// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/depth_pre_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/devices/physical_device.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

namespace sbx::render {

depth_pre_pass::depth_pre_pass(graphics::samples samples, bool late)
: _samples{samples},
  _late{late} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& pipeline_cache = graphics_module.pipeline_cache();

  const auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main"}
  };

  const auto& shader = shader_cache.get({"engine://shaders/passes/depth_pre.slang", entry_points});

  const auto& solid_shader = shader_cache.get({"engine://shaders/passes/depth_pre.slang", {{VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"}}});

  const auto make = [&](memory::observer_ptr<const graphics::shader> stages, graphics::cull_mode cull, const std::string& name) {
    return pipeline_cache.get(graphics::graphics_pipeline::create_info{
      .shader = stages,
      .color_formats = {},
      .depth_format = graphics::format::d32_sfloat,
      .cull_mode = cull,
      .front_face = graphics::front_face::counter_clockwise,
      .depth_test = true,
      .depth_write = true,
      .depth_compare = graphics::compare_operation::less_or_equal,
      .samples = _samples,
      .name = name
    });
  };

  _pipelines[0] = make(shader, graphics::cull_mode::back, "Depth Pre");
  _pipelines[1] = make(shader, graphics::cull_mode::none, "Depth Pre Double-Sided");
  _pipelines[2] = _pipelines[0]; // shading model doesn't affect depth
  _pipelines[3] = _pipelines[1];

  _solid_pipelines[0] = make(solid_shader, graphics::cull_mode::back, "Depth Pre Solid");
  _solid_pipelines[1] = make(solid_shader, graphics::cull_mode::none, "Depth Pre Solid Double-Sided");
  _solid_pipelines[2] = _solid_pipelines[0];
  _solid_pipelines[3] = _solid_pipelines[1];

  // Only sample_zero is guaranteed for depth resolves; use min when this device supports it.
  auto resolve_properties = VkPhysicalDeviceDepthStencilResolveProperties{};
  resolve_properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES;

  auto properties = VkPhysicalDeviceProperties2{};
  properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
  properties.pNext = &resolve_properties;

  vkGetPhysicalDeviceProperties2(graphics_module.physical_device().handle(), &properties);

  _scene_depth_resolve_mode = (resolve_properties.supportedDepthResolveModes & VK_RESOLVE_MODE_MIN_BIT) != 0u
    ? graphics::resolve_mode::min
    : graphics::resolve_mode::sample_zero;
}

auto depth_pre_pass::_resolve_custom_pipeline(const material_shader_source& source, bool is_double_sided) -> memory::observer_ptr<graphics::graphics_pipeline> {
  // Like Unity's fallback shadow caster: no depth entry points draws the undisplaced mesh with the built-in pipeline, so it still occludes and casts.
  if (!source.has_depth_entry_points) {
    return _pipelines[is_double_sided ? 1u : 0u];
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
    .depth_test = true,
    .depth_write = true,
    .depth_compare = graphics::compare_operation::less_or_equal,
    .samples = _samples,
  }, "Depth Pre");
}

auto depth_pre_pass::declare(graphics_pass_builder& builder, const graph_resources& resources) -> void {
  builder.reads_buffer(resources.culled_indirect_args_buffer, graphics::pipeline_stage::draw_indirect, graphics::access::indirect_command_read);
  builder.reads_buffer(resources.culled_transform_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.instanced_culled_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.skin_scratch_buffer, graphics::pipeline_stage::vertex_shader, graphics::access::shader_read);

  auto group = render_attachment_group{.extent = resources.extent};

  group.depth = depth_attachment_slot{
    .image = resources.depth,
    .access_mask = graphics::access::depth_stencil_attachment_write | graphics::access::depth_stencil_attachment_read,
    .store_op = graphics::attachment_store_op::store,
    .clear_value = graphics::depth_stencil_clear_value{1.0f, 0u}
  };

  // Vulkan can't resolve a single-sample image, so without MSAA a second group copies depth into scene depth.
  if (_samples != graphics::samples::count_1) {
    group.depth->resolve_image = resources.scene_depth;
    group.depth->resolve_mode = _scene_depth_resolve_mode;
  }

  auto group_index = builder.add_group(group);

  if (_samples == graphics::samples::count_1) {
    group_index = builder.add_group(render_attachment_group{.extent = resources.extent});

    builder.reads_image(resources.depth, graphics::pipeline_stage::transfer, graphics::access::transfer_read, graphics::image_layout::transfer_source_optimal, group_index);
    builder.writes_image(resources.scene_depth, graphics::pipeline_stage::transfer, graphics::access::transfer_write, graphics::image_layout::transfer_destination_optimal, group_index);
  }

  // No pass declares a read of scene_depth (it's sampled through bindless), so transition it here.
  builder.transitions_after(group_index, resources.scene_depth, graphics::pipeline_stage::fragment_shader, graphics::access::shader_read, graphics::image_layout::shader_read_only_optimal);
}

auto depth_pre_pass::execute(render_context& context, std::uint32_t group) -> void {
  SBX_PROFILE_SCOPE("depth_pre_pass::execute");
  SBX_STATS_SCOPE("depth_pre_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "depth_pre_pass::execute");

  if (group == 1u) {
    _copy_scene_depth(context);
    return;
  }

  if (!context.view->camera.is_active) {
    return;
  }

  bind_globals(context);
  submit_draw_commands_indirect(context, context.packet->opaque_commands, _pipelines, [this](const material_shader_source& source, bool is_double_sided) { return _resolve_custom_pipeline(source, is_double_sided); }, _late ? late_camera_view : 0xFFFFFFFFu, memory::make_observer<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>>(_solid_pipelines));
}

auto depth_pre_pass::_copy_scene_depth(render_context& context) -> void {
  auto& registry = core::engine::get_module<graphics::graphics_module>().resource_registry();

  const auto& depth = registry.get<graphics::image>(context.depth);
  const auto& scene_depth = registry.get<graphics::image>(context.scene_depth);

  const auto subresource = VkImageSubresourceLayers{VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 0u, 1u};

  auto region = VkImageCopy{};
  region.srcSubresource = subresource;
  region.dstSubresource = subresource;
  region.extent = VkExtent3D{depth.extent().x(), depth.extent().y(), 1u};

  vkCmdCopyImage(context.command_buffer->handle(), depth.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, scene_depth.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &region);
}

} // namespace sbx::render
