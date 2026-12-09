// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/canvas_world_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <array>
#include <cstring>
#include <span>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

#include <libsbx/canvas/canvas_draw_list.hpp>

namespace sbx::render {

constexpr auto growth_factor = 1.5f;

// Mirrors shaders/passes/canvas.slang's push_data.
struct canvas_world_push {
  graphics::buffer::address_type vertex_address;
  std::uint32_t sampler_index;
  graphics::buffer::address_type frame_address;
}; // struct canvas_world_push

canvas_world_pass::canvas_world_pass(graphics::samples samples)
: _samples{samples} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& pipeline_cache = graphics_module.pipeline_cache();

  const auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main_world"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main_world"}
  };

  const auto text_entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main_world"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main_text_world"}
  };

  const auto& shader = shader_cache.get({"engine://shaders/passes/canvas.slang", entry_points});
  const auto& text_shader = shader_cache.get({"engine://shaders/passes/canvas.slang", text_entry_points});

  const auto blend = graphics::blend_attachment{
    .enable = true,
    .source_color = graphics::blend_factor::source_alpha,
    .destination_color = graphics::blend_factor::one_minus_source_alpha,
    .color_operation = graphics::blend_operation::add,
    .source_alpha = graphics::blend_factor::one,
    .destination_alpha = graphics::blend_factor::one_minus_source_alpha,
    .alpha_operation = graphics::blend_operation::add,
  };

  _pipeline = pipeline_cache.get(graphics::graphics_pipeline::create_info{
    .shader = shader,
    .color_formats = {render_pass::hdr_format},
    .depth_format = graphics::format::d32_sfloat,
    .cull_mode = graphics::cull_mode::none,
    .depth_test = true,
    .depth_write = false,
    .depth_compare = graphics::compare_operation::less_or_equal,
    .samples = _samples,
    .color_blend_attachments = {blend},
    .name = "Canvas World"
  });

  _text_pipeline = pipeline_cache.get(graphics::graphics_pipeline::create_info{
    .shader = text_shader,
    .color_formats = {render_pass::hdr_format},
    .depth_format = graphics::format::d32_sfloat,
    .cull_mode = graphics::cull_mode::none,
    .depth_test = true,
    .depth_write = false,
    .depth_compare = graphics::compare_operation::less_or_equal,
    .samples = _samples,
    .color_blend_attachments = {blend},
    .name = "Canvas World Text"
  });
}

canvas_world_pass::~canvas_world_pass() {
  retire_buffers(_buffers);
  retire_buffers(_glyph_buffers);
}

auto canvas_world_pass::declare(graphics_pass_builder& builder, const graph_resources& resources) -> void {
  auto group = render_attachment_group{.extent = resources.extent};

  group.colors.push_back(color_attachment_slot{
    .image = resources.color_msaa,
    .access_mask = graphics::access::color_attachment_write | graphics::access::color_attachment_read,
    .store_op = graphics::attachment_store_op::store,
    .resolve_image = resources.color
  });

  group.depth = depth_attachment_slot{.image = resources.depth};

  builder.add_group(group);
}

auto canvas_world_pass::should_execute(const render_context& context, std::uint32_t /*group*/) const -> bool {
  const auto& draw_list = context.packet->canvas;

  return context.view->camera.is_active && (!draw_list.world_vertices().empty() || !draw_list.world_glyph_vertices().empty());
}

auto canvas_world_pass::_draw(render_context& context, graphics::graphics_pipeline& pipeline, std::array<graphics::buffer_handle, graphics::swapchain::max_frames_in_flight>& buffers, std::array<std::size_t, graphics::swapchain::max_frames_in_flight>& capacities, const std::vector<canvas::canvas_vertex>& vertices) -> void {
  if (vertices.empty()) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  const auto slot = context.slot;

  if (vertices.size() > capacities[slot]) {
    if (buffers[slot].is_valid()) {
      registry.retire<graphics::buffer>(buffers[slot], context.frame_index);
    }

    const auto new_capacity = static_cast<std::size_t>(static_cast<std::float_t>(vertices.size()) * growth_factor) + 1u;

    buffers[slot] = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
      .size = new_capacity * sizeof(canvas::canvas_vertex),
      .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
      .memory = graphics::memory_usage::host_write,
      .name = "Canvas World Vertices"
    });

    capacities[slot] = new_capacity;
  }

  auto& buffer = registry.get<graphics::buffer>(buffers[slot]);

  buffer.write(std::span{vertices});

  context.command_buffer->bind_pipeline(pipeline);

  write_push_constants(context, canvas_world_push{buffer.address(), context.sampler_index, context.frame_address});

  context.command_buffer->draw(static_cast<std::uint32_t>(vertices.size()), 1u, 0u, 0u);
}

auto canvas_world_pass::execute(render_context& context, std::uint32_t /*group*/) -> void {
  SBX_PROFILE_SCOPE("canvas_world_pass::execute");
  SBX_STATS_SCOPE("canvas_world_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "canvas_world_pass::execute");

  const auto& draw_list = context.packet->canvas;

  bind_globals(context);

  _draw(context, *_pipeline, _buffers, _capacities, draw_list.world_vertices());
  _draw(context, *_text_pipeline, _glyph_buffers, _glyph_capacities, draw_list.world_glyph_vertices());
}

} // namespace sbx::render
