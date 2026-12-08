// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/screen_composite_pass.hpp>

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>

#include <libsbx/memory/bytes.hpp>

#include <libsbx/graphics/profiler.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

namespace sbx::render {

// Mirrors shaders/passes/present.slang's push_data.
struct screen_composite_push {
  std::uint32_t color_index;
  std::uint32_t sampler_index;
  std::uint32_t is_transparent;
}; // struct screen_composite_push

screen_composite_pass::screen_composite_pass() {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& pipeline_cache = graphics_module.pipeline_cache();
  auto& surface = graphics_module.surface();

  const auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main"}
  };

  const auto& shader = shader_cache.get({"engine://shaders/passes/present.slang", entry_points});

  _pipeline = pipeline_cache.get(graphics::graphics_pipeline::create_info{
    .shader = shader,
    .color_formats = {static_cast<graphics::format>(surface.format().format)},
    .cull_mode = graphics::cull_mode::none,
    .depth_test = false,
    .depth_write = false,
    .color_blend_attachments = {graphics::blend_attachment{
      .enable = true,
      .source_color = graphics::blend_factor::source_alpha,
      .destination_color = graphics::blend_factor::one_minus_source_alpha,
      .color_operation = graphics::blend_operation::add,
      .source_alpha = graphics::blend_factor::one,
      .destination_alpha = graphics::blend_factor::one_minus_source_alpha,
      .alpha_operation = graphics::blend_operation::add
    }},
    .name = "Screen Composite"
  });
}

auto screen_composite_pass::declare(graphics_pass_builder& builder, const graph_resources& resources) -> void {
  auto group = render_attachment_group{.extent = resources.extent};

  // Black wherever no camera draws.
  group.colors.push_back(color_attachment_slot{
    .image = resources.final_image,
    .store_op = graphics::attachment_store_op::store,
    .clear_value = math::color{0.0f, 0.0f, 0.0f, 1.0f}
  });

  builder.add_group(group);
}

auto screen_composite_pass::execute(render_context& context, std::uint32_t /*group*/) -> void {
  SBX_PROFILE_SCOPE("screen_composite_pass::execute");
  SBX_STATS_SCOPE("screen_composite_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "screen_composite_pass::execute");

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();

  bind_globals(context);

  context.command_buffer->bind_pipeline(*_pipeline);

  for (const auto& view : context.screen_views) {
    const auto& rect = view.rect;

    const auto viewport = VkViewport{static_cast<std::float_t>(rect.offset.x()), static_cast<std::float_t>(rect.offset.y()), static_cast<std::float_t>(rect.extent.x()), static_cast<std::float_t>(rect.extent.y()), 0.0f, 1.0f};
    context.command_buffer->set_viewport(viewport);

    const auto scissor = VkRect2D{VkOffset2D{static_cast<std::int32_t>(rect.offset.x()), static_cast<std::int32_t>(rect.offset.y())}, VkExtent2D{rect.extent.x(), rect.extent.y()}};
    context.command_buffer->set_scissor(scissor);

    const auto values = screen_composite_push{view.image_index, context.clamp_sampler_index, view.is_transparent ? 1u : 0u};

    context.command_buffer->push_constants(bindless_table.pipeline_layout(), graphics::bindless_table::push_constant_stages, 0u, memory::as_bytes(values));

    context.command_buffer->draw(3u, 1u, 0u, 0u);
  }
}

} // namespace sbx::render
