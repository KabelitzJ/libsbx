// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/skybox_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <array>
#include <span>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/memory/bytes.hpp>

#include <libsbx/graphics/frame_context.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

namespace sbx::render {

// What the skybox shader draws: mirrors skybox.slang's sky_background, sky_panorama and sky_physical.
enum class sky_source : std::uint32_t {
  background,
  panorama,
  physical
}; // enum class sky_source

// Mirrors skybox.slang's push_data.
struct skybox_push {
  math::matrix4x4 inverse_view_projection;
  std::uint32_t environment_index;
  std::uint32_t sampler_index;
  std::float_t environment_intensity;
  sky_source sky;
  math::color background;
  graphics::buffer::address_type frame_address;
  std::uint32_t clamp_sampler_index;
}; // struct skybox_push

static_assert(sizeof(skybox_push) <= 128u);

skybox_pass::skybox_pass(graphics::samples samples)
: _samples{samples} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& pipeline_cache = graphics_module.pipeline_cache();

  const auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_VERTEX_BIT, "vertex_main"},
    {VK_SHADER_STAGE_FRAGMENT_BIT, "fragment_main"}
  };

  const auto& shader = shader_cache.get({"engine://shaders/passes/skybox.slang", entry_points});

  _pipeline = pipeline_cache.get(graphics::graphics_pipeline::create_info{
    .shader = shader,
    .color_formats = {render_pass::hdr_format},
    .depth_format = graphics::format::d32_sfloat,
    .cull_mode = graphics::cull_mode::none,
    .depth_test = true,
    .depth_write = false,
    .depth_compare = graphics::compare_operation::less_or_equal,
    .samples = _samples,
    .name = "Skybox"
  });
}

auto skybox_pass::declare(graphics_pass_builder& builder, const graph_resources& resources) -> void {
  auto group = render_attachment_group{.extent = resources.extent};

  // A continuation write: opaque_pass already wrote color this frame.
  group.colors.push_back(color_attachment_slot{
    .image = resources.color_msaa,
    .access_mask = graphics::access::color_attachment_write | graphics::access::color_attachment_read,
    .store_op = graphics::attachment_store_op::store,
    .resolve_image = resources.color
  });

  // Depth stays in attachment layout since opaque_pass; read-after-read needs no barrier.
  group.depth = depth_attachment_slot{.image = resources.depth};

  builder.add_group(group);
}

auto skybox_pass::execute(render_context& context, std::uint32_t /*group*/) -> void {
  SBX_PROFILE_SCOPE("skybox_pass::execute");
  SBX_STATS_SCOPE("skybox_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "skybox_pass::execute");

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  if (!context.view->camera.is_active) {
    return;
  }

  auto& bindless_table = graphics_module.bindless_table();

  bind_globals(context);

  context.command_buffer->bind_pipeline(*_pipeline);

  const auto& camera = context.view->camera;
  const auto& environment = context.view->environment;

  const auto shows_environment = camera.clear_mode == scenes::camera_clear_mode::environment;

  const auto shows_sky = shows_environment && environment.background == scenes::environment_background::sky;

  // Drawn behind everything at the far plane, so it fills exactly what a clear to this background would.
  auto sky = sky_source::background;

  if (shows_sky && environment.sky.mode == scenes::sky_mode::physical) {
    sky = sky_source::physical;
  } else if (shows_sky && context.environment_index != 0xFFFFFFFFu) {
    sky = sky_source::panorama;
  }

  auto background = shows_environment ? environment.background_color : camera.background_color;

  if (camera.clear_mode == scenes::camera_clear_mode::transparent) {
    background = math::color{0.0f, 0.0f, 0.0f, 0.0f};
  }

  auto values = skybox_push{context.inverse_view_projection, context.environment_index, context.sampler_index, context.environment_intensity, sky, background, context.frame_address, context.clamp_sampler_index};

  context.command_buffer->push_constants(bindless_table.pipeline_layout(), graphics::bindless_table::push_constant_stages, 0u, memory::as_bytes(values));

  context.command_buffer->draw(3u, 1u, 0u, 0u);
}

} // namespace sbx::render
