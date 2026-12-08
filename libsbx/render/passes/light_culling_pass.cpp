// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/light_culling_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

#include <libsbx/render/scene_renderer_module.hpp>

namespace sbx::render {

inline constexpr auto threads_per_group = std::uint32_t{8u};

light_culling_pass::light_culling_pass() {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& compute_pipeline_cache = graphics_module.compute_pipeline_cache();

  const auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_COMPUTE_BIT, "compute_main"}
  };

  const auto build_clusters_shader = shader_cache.get({"engine://shaders/clusters/build_clusters.slang", entry_points});

  _build_clusters_pipeline = compute_pipeline_cache.get(graphics::compute_pipeline::create_info{
    .shader = build_clusters_shader,
    .name = "Build Clusters"
  });

  const auto cull_lights_shader = shader_cache.get({"engine://shaders/clusters/cull_lights.slang", entry_points});

  _cull_lights_pipeline = compute_pipeline_cache.get(graphics::compute_pipeline::create_info{
    .shader = cull_lights_shader,
    .name = "Cull Lights"
  });
}

// Mirrors shaders/clusters/build_clusters.slang's push_data.
struct build_cluster_push_data {
  graphics::buffer::address_type clusters;
  std::float_t half_height;
  std::float_t aspect;
  std::float_t near_plane;
  std::float_t far_plane;
  std::uint32_t is_orthographic;
}; // struct build_cluster_push_data

struct cull_lights_push_data {
  graphics::buffer::address_type frame;
  graphics::buffer::address_type clusters;
  graphics::buffer::address_type counter;
}; // struct cull_lights_push_data

auto light_culling_pass::declare(compute_pass_builder& builder, const graph_resources& resources) -> void {
  // The build_clusters -> cull_lights barrier is hand-written in execute(); consumers declare their reads, so the graph places the hand-off.
  builder.writes_buffer(resources.cluster_aabb_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read | graphics::access::shader_write);
  builder.writes_buffer(resources.cluster_counter_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read | graphics::access::shader_write);
  builder.writes_buffer(resources.cluster_range_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_write);
  builder.writes_buffer(resources.cluster_light_index_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_write);
}

auto light_culling_pass::execute(render_context& context) -> void {
  SBX_PROFILE_SCOPE("light_culling_pass::execute");
  SBX_STATS_SCOPE("light_culling_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "light_culling_pass::execute");

  if (!context.view->camera.is_active) {
    return;
  }

  bind_compute_globals(context);

  const auto& camera = context.view->camera;
  const auto aspect = static_cast<std::float_t>(context.extent.x()) / static_cast<std::float_t>(context.extent.y());

  const auto groups_x = (cluster_dimensions.x() + threads_per_group - 1u) / threads_per_group;
  const auto groups_y = (cluster_dimensions.y() + threads_per_group - 1u) / threads_per_group;

  context.command_buffer->bind_pipeline(*_build_clusters_pipeline);

  const auto build_cluster_data = build_cluster_push_data{
    context.cluster_aabb_address,
    scenes::half_height_at(camera, 1.0f),
    aspect,
    camera.near_plane,
    camera.far_plane,
    camera.projection == scenes::camera_projection::orthographic ? 1u : 0u
  };

  write_push_constants(context, build_cluster_data);
  
  context.command_buffer->dispatch(groups_x, groups_y, cluster_dimensions.z());

  auto aabb_ready = VkMemoryBarrier2{};
  aabb_ready.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
  aabb_ready.srcStageMask = graphics::to_vk_enum<VkPipelineStageFlags2>(graphics::pipeline_stage::compute_shader);
  aabb_ready.srcAccessMask = graphics::to_vk_enum<VkAccessFlags2>(graphics::access::shader_write);
  aabb_ready.dstStageMask = graphics::to_vk_enum<VkPipelineStageFlags2>(graphics::pipeline_stage::compute_shader);
  aabb_ready.dstAccessMask = graphics::to_vk_enum<VkAccessFlags2>(graphics::access::shader_read);
  context.command_buffer->memory_dependency(aabb_ready);

  context.command_buffer->bind_pipeline(*_cull_lights_pipeline);

  const auto cull_lights_data = cull_lights_push_data{
    context.frame_address,
    context.cluster_aabb_address,
    context.cluster_counter_address
  };

  write_push_constants(context, cull_lights_data);

  context.command_buffer->dispatch(groups_x, groups_y, cluster_dimensions.z());
}

} // namespace sbx::render
