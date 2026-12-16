// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/volumetric_fog_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

namespace sbx::render {

// Mirrors shaders/passes/volumetric_fog.slang's push_data.
struct volumetric_fog_push {
  math::matrix4x4 previous_view_projection;
  math::vector4 jitter;
  graphics::buffer::address_type frame_address;
  std::uint32_t input_index;
  std::uint32_t output_index;
}; // struct volumetric_fog_push

static_assert(sizeof(volumetric_fog_push) <= 128u);

volumetric_fog_pass::volumetric_fog_pass()
: _light_pipeline{load_compute_pipeline("engine://shaders/passes/volumetric_fog.slang", "light_main", "Volumetric Fog Light")},
  _filter_pipeline{load_compute_pipeline("engine://shaders/passes/volumetric_fog.slang", "filter_main", "Volumetric Fog Filter")},
  _integrate_pipeline{load_compute_pipeline("engine://shaders/passes/volumetric_fog.slang", "integrate_main", "Volumetric Fog Integrate")} { }

auto volumetric_fog_pass::declare(compute_pass_builder& builder, const graph_resources& resources) -> void {
  builder.reads_buffer(resources.cluster_range_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read);
  builder.reads_buffer(resources.cluster_light_index_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read);

  for (const auto shadow_map : resources.shadow_maps) {
    builder.reads_image(shadow_map, graphics::pipeline_stage::compute_shader, graphics::access::shader_sampled_read, graphics::image_layout::shader_read_only_optimal);
  }

  builder.reads_image(resources.local_shadow_atlas, graphics::pipeline_stage::compute_shader, graphics::access::shader_sampled_read, graphics::image_layout::shader_read_only_optimal);
}

auto volumetric_fog_pass::should_execute(const render_context& context) const -> bool {
  return context.volumetric_fog.is_active;
}

auto volumetric_fog_pass::execute(render_context& context) -> void {
  SBX_PROFILE_SCOPE("volumetric_fog_pass::execute");
  SBX_STATS_SCOPE("volumetric_fog_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "volumetric_fog_pass::execute");

  bind_compute_globals(context);

  const auto& fog = context.volumetric_fog;
  const auto size = fog.size;
  const auto froxel_groups = math::vector3u{(size.x() + 3u) / 4u, (size.y() + 3u) / 4u, (size.z() + 3u) / 4u};

  const auto push = [&](const storage_target& output, std::uint32_t input_index) {
    return volumetric_fog_push{fog.previous_view_projection, fog.jitter, context.frame_address, input_index, output.storage_index};
  };

  {
    SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "volumetric_fog_pass::light");
    dispatch_to_image(context, *_light_pipeline, fog.lighting.image, push(fog.lighting, fog.history.sampled_index), froxel_groups);
  }

  auto lit = fog.lighting.sampled_index;

  if (fog.use_filter) {
    SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "volumetric_fog_pass::filter");
    dispatch_to_image(context, *_filter_pipeline, fog.filtered.image, push(fog.filtered, lit), froxel_groups);
    lit = fog.filtered.sampled_index;
  }

  {
    SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "volumetric_fog_pass::integrate");
    dispatch_to_image(context, *_integrate_pipeline, fog.integrated.image, push(fog.integrated, lit), math::vector3u{(size.x() + 7u) / 8u, (size.y() + 7u) / 8u, 1u});
  }
}

} // namespace sbx::render
