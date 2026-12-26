// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/frustum_cull_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <algorithm>
#include <array>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/math/vector4.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

#include <libsbx/render/scene_renderer_module.hpp>

namespace sbx::render {

inline constexpr auto threads_per_group = std::uint32_t{64u};

// Mirror frustum_cull_common.slang's occlusion_mode_*.
inline constexpr auto occlusion_mode_none = std::uint32_t{0u};
inline constexpr auto occlusion_mode_early = std::uint32_t{1u};
inline constexpr auto occlusion_mode_late = std::uint32_t{2u};

frustum_cull_pass::frustum_cull_pass(bool late)
: _late{late} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& compute_pipeline_cache = graphics_module.compute_pipeline_cache();

  const auto entry_points = std::vector<graphics::shader_compiler::entry_point_request>{
    {VK_SHADER_STAGE_COMPUTE_BIT, "compute_main"}
  };

  const auto shader = shader_cache.get({"engine://shaders/passes/frustum_cull.slang", entry_points});

  _pipeline = compute_pipeline_cache.get(graphics::compute_pipeline::create_info{
    .shader = shader,
    .name = "Frustum Cull"
  });

  _instanced_pipeline = compute_pipeline_cache.get(graphics::compute_pipeline::create_info{
    .shader = shader_cache.get({"engine://shaders/passes/frustum_cull_instanced.slang", entry_points}),
    .name = "Frustum Cull Instanced"
  });
}

// Mirrors frustum_cull.slang's push_data. dest_transforms and indirect_args point at the command's level 0; level k follows at + k * instance_count transforms and + k args.
struct frustum_cull_push_data {
  graphics::buffer::address_type frame_address;
  graphics::buffer::address_type source_transforms;
  graphics::buffer::address_type dest_transforms;
  graphics::buffer::address_type indirect_args;
  math::vector4 local_bounds_min; // .w unused
  math::vector4 local_bounds_max; // .w unused
  std::array<std::float_t, 4u> lod_errors;
  std::uint32_t transform_offset;
  std::uint32_t instance_count;
  std::uint32_t cascade_index;
  std::uint32_t lod_count;
  std::uint32_t occlusion_offset;
  std::uint32_t occlusion_mode;
  std::uint32_t impostor_mode;  // an impostor_role
  std::uint32_t impostor_level; // which of the levels lod_count counts is the impostor
}; // struct frustum_cull_push_data

// Mirrors frustum_cull_instanced.slang's push_data; the padding puts the float4s at offset 48, since math::vector4 is only 4-byte aligned.
struct frustum_cull_instanced_push_data {
  graphics::buffer::address_type frame_address;
  graphics::buffer::address_type node_transforms;
  graphics::buffer::address_type instances;
  graphics::buffer::address_type dest_transforms;
  graphics::buffer::address_type indirect_args;
  std::uint64_t padding{0u};
  math::vector4 local_bounds_min; // .w unused
  math::vector4 local_bounds_max; // .w unused
  std::array<std::float_t, 4u> lod_errors;
  std::uint32_t node_index;
  std::uint32_t instance_count;
  std::uint32_t cascade_index;
  std::uint32_t lod_count;
  std::uint32_t occlusion_offset;
  std::uint32_t occlusion_mode;
  std::uint32_t impostor_mode;  // an impostor_role
  std::uint32_t impostor_level; // which of the levels lod_count counts is the impostor
}; // struct frustum_cull_instanced_push_data

static_assert(sizeof(frustum_cull_push_data) <= 128u && sizeof(frustum_cull_instanced_push_data) <= 128u, "Cull push constants must fit the shared 128-byte push-constant range.");

auto frustum_cull_pass::declare(compute_pass_builder& builder, const graph_resources& resources) -> void {
  // instanceCount is bumped atomically, hence read|write; the consumers' declared reads place the barrier.
  builder.writes_buffer(resources.culled_indirect_args_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read | graphics::access::shader_write);
  builder.writes_buffer(resources.culled_transform_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_write);
  builder.writes_buffer(resources.instanced_culled_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_write);

  // The visibility flags persist across frames: the early cull reads what the previous frame's late cull wrote.
  if (_late) {
    builder.reads_image(resources.hiz, graphics::pipeline_stage::compute_shader, graphics::access::shader_sampled_read, graphics::image_layout::general);
    builder.writes_buffer(resources.occlusion_visibility_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read | graphics::access::shader_write);
  } else {
    builder.reads_buffer(resources.occlusion_visibility_buffer, graphics::pipeline_stage::compute_shader, graphics::access::shader_read);
  }
}

auto frustum_cull_pass::execute(render_context& context) -> void {
  SBX_PROFILE_SCOPE("frustum_cull_pass::execute");
  SBX_STATS_SCOPE("frustum_cull_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "frustum_cull_pass::execute");

  // The early pass runs first each frame, so it fills every view's args, the late camera view's included.
  if (!_late) {
    _reset_indirect_args(context);
  }

  if (!context.view->camera.is_active) {
    return;
  }

  bind_compute_globals(context);

  if (_late) {
    _cull_view(context, context.packet->opaque_commands, late_camera_view, occlusion_mode_late);
    return;
  }

  _cull_view(context, context.packet->opaque_commands, 0xFFFFFFFFu, context.occlusion_enabled ? occlusion_mode_early : occlusion_mode_none);

  if (context.has_shadow_caster) {
    for (auto cascade = std::uint32_t{0u}; cascade < shadow_cascade_count; ++cascade) {
      _cull_view(context, context.packet->shadow_caster_commands, cascade, occlusion_mode_none);
    }
  }

  // Local light tiles are shadow views after the cascades, culled whether or not the sun casts, and only by the primary view that draws them.
  const auto local_view_count = context.view->is_primary ? static_cast<std::uint32_t>(context.packet->local_shadow_views.size()) : 0u;

  // Clean tiles keep last frame's depth and draw nothing, so there's nothing to cull for them.
  const auto& dirty = context.packet->local_shadow_dirty;

  for (auto tile = std::uint32_t{0u}; tile < local_view_count; ++tile) {
    if (tile < dirty.size() && dirty[tile] == 0u) {
      continue;
    }

    _cull_view(context, context.packet->shadow_caster_commands, shadow_cascade_count + tile, occlusion_mode_none);
  }
}

auto frustum_cull_pass::_reset_indirect_args(render_context& context) -> void {
  // Every cull view, then the late camera view.
  const auto size = static_cast<VkDeviceSize>(context.late_view_index + 1u) * context.culled_indirect_args_view_stride * sizeof(VkDrawIndexedIndirectCommand);

  if (size == 0u) {
    return;
  }

  auto& registry = core::engine::get_module<graphics::graphics_module>().resource_registry();

  auto& source = registry.get<graphics::buffer>(context.indirect_template_buffer);
  auto& destination = registry.get<graphics::buffer>(context.culled_indirect_args_buffer);

  const auto offset = static_cast<VkDeviceSize>(context.culled_indirect_args_slot_offset) * sizeof(VkDrawIndexedIndirectCommand);

  context.command_buffer->copy_buffer(source.handle(), destination.handle(), VkBufferCopy{offset, offset, size});

  auto barrier = VkMemoryBarrier2{};
  barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
  barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  barrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
  barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
  context.command_buffer->memory_dependency(barrier);
}

auto frustum_cull_pass::_cull_view(render_context& context, const std::vector<draw_command>& commands, std::uint32_t cascade_index, std::uint32_t occlusion_mode) -> void {
  const auto view = cull_view_index(context, cascade_index);
  // The late view culls against the camera frustum, as the camera.
  const auto frustum = cascade_index == late_camera_view ? 0xFFFFFFFFu : cascade_index;
  const auto dest_transforms = context.culled_transform_address + view * context.culled_transform_view_stride * sizeof(transform_data);
  const auto indirect_args = context.culled_indirect_args_address + view * context.culled_indirect_args_view_stride * sizeof(VkDrawIndexedIndirectCommand);

  // The camera and its sun cascades draw only the layers in its culling mask; a local light tile, shared by every camera, draws the layers in its light's shadow_caster_mask.
  const auto is_camera_view = cascade_index == 0xFFFFFFFFu || cascade_index == late_camera_view || cascade_index < shadow_cascade_count;
  const auto& caster_masks = context.packet->local_shadow_caster_masks;
  const auto local_tile = is_camera_view ? 0u : cascade_index - shadow_cascade_count;
  const auto culling_mask = is_camera_view ? context.view->camera.culling_mask : (local_tile < caster_masks.size() ? caster_masks[local_tile] : scenes::layer_mask::everything());

  // Commands of both kinds interleave, so only rebind on change.
  auto bound = memory::observer_ptr<graphics::compute_pipeline>{};

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& resource_registry = graphics_module.resource_registry();

  for (const auto& command : commands) {
    // Same skip conditions as submit_draw_commands_indirect.
    if (!command.mesh.is_valid() || !command.material.is_valid() || !command.resident || command.instance_count == 0u || command.lod_args_offset + command.lod_count > context.culled_indirect_args_view_stride) {
      continue;
    }

    // Left at zero instances: _prepare_frame reset every command's args.
    if (!culling_mask.test(command.layer) || is_outside_view(context, command, cascade_index)) {
      continue;
    }

    const auto& bounds = command.local_bounds;

    // With an impostor the cull chooses among the drawn levels and the impostor; its billboard command draws that last one.
    const auto cull_lod_count = command.cull_lod_count != 0u ? command.cull_lod_count : command.lod_count;
    const auto groups = (command.instance_count + threads_per_group - 1u) / threads_per_group;
    const auto command_args = indirect_args + command.lod_args_offset * sizeof(VkDrawIndexedIndirectCommand);

    if (command.instances) {
      if (bound != _instanced_pipeline) {
        context.command_buffer->bind_pipeline(*_instanced_pipeline);
        bound = _instanced_pipeline;
      }

      const auto& instances_buffer = resource_registry.get<graphics::buffer>(command.instances->buffer());

      const auto push = frustum_cull_instanced_push_data{
        context.frame_address,
        context.transform_address,
        instances_buffer.address(),
        instanced_transform_address(context, command, cascade_index, 0u),
        command_args,
        0u,
        math::vector4{bounds.min(), 0.0f},
        math::vector4{bounds.max(), 0.0f},
        command.lod_errors,
        command.transform_offset,
        command.instance_count,
        frustum,
        cull_lod_count,
        command.occlusion_offset,
        occlusion_mode,
        static_cast<std::uint32_t>(command.impostor),
        command.impostor_level
      };

      write_push_constants(context, push);
      context.command_buffer->dispatch(groups, 1u, 1u);
      continue;
    }

    if (command.transform_offset + command.instance_count > context.instance_count) {
      continue;
    }

    if (bound != _pipeline) {
      context.command_buffer->bind_pipeline(*_pipeline);
      bound = _pipeline;
    }

    const auto push = frustum_cull_push_data{
      context.frame_address,
      context.transform_address,
      dest_transforms + static_cast<graphics::buffer::address_type>(command.lod_culled_offset) * sizeof(transform_data),
      command_args,
      math::vector4{bounds.min(), 0.0f},
      math::vector4{bounds.max(), 0.0f},
      command.lod_errors,
      command.transform_offset,
      command.instance_count,
      frustum,
      cull_lod_count,
      command.occlusion_offset,
      occlusion_mode,
      static_cast<std::uint32_t>(command.impostor),
      command.impostor_level
    };

    write_push_constants(context, push);
    context.command_buffer->dispatch(groups, 1u, 1u);
  }
}

} // namespace sbx::render
