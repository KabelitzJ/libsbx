// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/render_pass.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <libsbx/utility/logger.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>

namespace sbx::render {

auto shader_source_of(const assets::material& material) -> std::optional<material_shader_source> {
  if (material.shading() != assets::shading_model::custom) {
    return std::nullopt;
  }

  // Until its shader has loaded, a custom material isn't drawn: a graph's source is only generated once it loads, and a code shader's reflected loader only exists then.
  if (const auto* graph = std::get_if<assets::shader_graph_handle>(&material.shader()); graph != nullptr && graph->is_valid()) {
    if (!graph->is_loaded()) {
      return std::nullopt;
    }

    auto source = material_shader_source{assets::shader_graph_generated_path((*graph)->id(), (*graph)->generation())};

    // A graph's depth fragment clips with the graph's own alpha, like its color fragment.
    source.depth_equal = material.alpha() == assets::alpha_mode::mask;

    return source;
  }

  if (const auto* code = std::get_if<assets::shader_handle>(&material.shader()); code != nullptr && code->is_valid() && code->is_loaded() && (*code)->kind() == assets::shader_kind::surface) {
    auto source = material_shader_source{(*code)->path().generic_string(), (*code)->generation(), (*code)->has_depth_entry_points(), (*code)->material_loader()};

    // A masked material's own depth stages have to match its color stages; without them the built-in depth pipeline draws it, whose positions and clipping may differ.
    source.depth_equal = source.has_depth_entry_points && material.alpha() == assets::alpha_mode::mask;

    return source;
  }

  return std::nullopt;
}

auto resolve_custom_pipeline(const material_shader_source& source, std::span<const graphics::shader_compiler::entry_point_request> entry_points, graphics::graphics_pipeline::create_info pipeline_template, std::string_view pass_label) -> memory::observer_ptr<graphics::graphics_pipeline> {
  // shader_compiler throws on a bad user shader and nothing upstream catches it mid-frame; skip the draw instead.
  try {
    auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
    auto& shader_cache = graphics_module.shader_cache();
    auto& pipeline_cache = graphics_module.pipeline_cache();

    const auto requests = std::vector<graphics::shader_compiler::entry_point_request>{entry_points.begin(), entry_points.end()};

    pipeline_template.shader = shader_cache.get({source.path, requests, source.generation, source.material_loader ? std::string_view{*source.material_loader} : std::string_view{}});

    // Failed before, and was warned about then.
    if (!pipeline_template.shader) {
      return {};
    }

    pipeline_template.name = fmt::format("{} Custom {}", pass_label, std::filesystem::path{source.path}.stem().string());

    return pipeline_cache.get(pipeline_template);
  } catch (const std::exception& exception) {
    utility::logger<"render">::warn("'{}' failed to compile ({}) -- skipping {} for it until it's fixed", source.path, exception.what(), pass_label);
    return {};
  }
}

auto cull_view_index(const render_context& context, std::uint32_t cascade_index) -> std::uint32_t {
  if (cascade_index == 0xFFFFFFFFu) {
    return 0u;
  }

  return cascade_index == late_camera_view ? context.late_view_index : 1u + cascade_index;
}

auto is_outside_view(const render_context& context, const draw_command& command, std::uint32_t cascade_index) -> bool {
  if (command.instances || command.instance_count != 1u || command.transform_offset >= context.packet->transforms.size()) {
    return false;
  }

  const auto is_camera = cascade_index == 0xFFFFFFFFu || cascade_index == late_camera_view;
  const auto view = is_camera ? 0u : 1u + cascade_index;

  if (view >= context.view_planes.size()) {
    return false;
  }

  const auto bounds = math::volume::transformed(command.local_bounds, context.packet->transforms[command.transform_offset].model);
  const auto center = bounds.center();
  const auto extent = (bounds.max() - bounds.min()) * 0.5f;

  // The same test as aabb_in_frustum in frustum_cull_common.slang.
  for (auto index = std::size_t{0u}; index < 6u; ++index) {
    // Shadow casters in front of a shadow view's near plane still cast.
    if (!is_camera && index == 4u) {
      continue;
    }

    const auto& plane = context.view_planes[view][index];
    const auto radius = extent.x() * std::abs(plane.x()) + extent.y() * std::abs(plane.y()) + extent.z() * std::abs(plane.z());
    const auto distance = plane.x() * center.x() + plane.y() * center.y() + plane.z() * center.z() + plane.w();

    if (distance + radius < 0.0f) {
      return true;
    }
  }

  return false;
}

auto instanced_transform_address(const render_context& context, const draw_command& command, std::uint32_t cascade_index, std::uint32_t level) -> graphics::buffer::address_type {
  // An instanced command reserves only the views it's culled in, with the late camera view last.
  const auto view = cascade_index == late_camera_view ? command.instanced_view_blocks - 1u : (cascade_index == 0xFFFFFFFFu ? 0u : 1u + cascade_index);
  const auto block = static_cast<graphics::buffer::address_type>(view) * command.lod_count + level;

  return context.instanced_culled_address + (static_cast<graphics::buffer::address_type>(command.culled_offset) + block * command.instance_count) * sizeof(transform_data);
}

// The pipeline each custom material resolved to, including the ones that resolved to none.
// Lives for one submit call, so there is nothing to invalidate.
using custom_pipeline_map = std::unordered_map<const assets::material*, memory::observer_ptr<graphics::graphics_pipeline>>;

// Shared prologue of submit_draw_commands/_indirect: validity checks, pipeline resolution, bind-state tracking across the command list, and every push constant except transform_address and cascade_index.
// Returns false to skip the command: invalid, out-of-range instances, or a custom shader without a usable pipeline.
static auto prepare_draw_command(graphics::resource_registry& registry, render_context& context, const draw_command& command, const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, const custom_pipeline_resolver& resolve_custom_pipeline, custom_pipeline_map& custom_pipelines, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>> solid_pipelines, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>> masked_pipelines, bool& bound, const graphics::graphics_pipeline*& current_pipeline, memory::observer_ptr<const assets::mesh>& current_mesh, push_constants& values) -> bool {
  if (!command.mesh.is_valid() || !command.material.is_valid() || !command.resident) {
    return false;
  }

  if (!command.instances && command.transform_offset + command.instance_count > context.instance_count) {
    return false;
  }

  auto pipeline = memory::observer_ptr<graphics::graphics_pipeline>{};

  if (command.material->shading() == assets::shading_model::custom) {
    // Double-sidedness belongs to the material, so the material alone is the key.
    const auto [entry, is_new] = custom_pipelines.try_emplace(&*command.material);

    if (is_new && resolve_custom_pipeline) {
      if (const auto source = shader_source_of(*command.material)) {
        entry->second = resolve_custom_pipeline(*source, command.material->is_double_sided());
      }
    }

    pipeline = entry->second;

    if (!pipeline) {
      return false; // no usable pipeline for this shader yet
    }
  } else {
    // A fragment stage is only needed to discard: the alpha cutout, or the crossfade between detail levels.
    const auto is_masked = command.material->alpha() == assets::alpha_mode::mask;
    const auto is_solid = solid_pipelines && command.lod_count == 1u && !is_masked;

    if (masked_pipelines && is_masked) {
      pipeline = (*masked_pipelines)[command.pipeline_id];
    } else {
      pipeline = is_solid ? (*solid_pipelines)[command.pipeline_id] : pipelines[command.pipeline_id];
    }
  }

  if (!bound || current_pipeline != pipeline.get()) {
    context.command_buffer->bind_pipeline(*pipeline);
    current_pipeline = pipeline.get();
    bound = true;
  }

  const auto& mesh = *command.mesh;

  if (current_mesh.get() != &mesh) {
    auto& index_buffer = registry.get<graphics::buffer>(mesh.index_buffer());
    context.command_buffer->bind_index_buffer(index_buffer, 0u, VK_INDEX_TYPE_UINT32);
    current_mesh = &mesh;
  }

  values.frame_address = context.frame_address;
  values.vertex_address = command.vertex_address_override ? command.vertex_address_override : mesh.vertex_address();
  values.transform_offset = command.transform_offset;
  values.material_index = command.material->index();
  values.sampler_index = context.sampler_index;
  values.clamp_sampler_index = context.clamp_sampler_index;
  values.time = context.time;
  values.delta_time = context.delta_time;

  return true;
}

auto submit_draw_commands(render_context& context, const std::vector<draw_command>& commands, const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, std::uint32_t cascade_index, const custom_pipeline_resolver& resolve_custom_pipeline) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();

  auto bound = false;
  auto current_pipeline = static_cast<const graphics::graphics_pipeline*>(nullptr);
  auto current_mesh = memory::make_observer<const assets::mesh>(nullptr);
  auto custom_pipelines = custom_pipeline_map{};

  // Camera draws only show the layers in its culling mask.
  const auto& culling_mask = context.view->camera.culling_mask;

  for (const auto& command : commands) {
    if (cascade_index == 0xFFFFFFFFu && !culling_mask.test(command.layer)) {
      continue;
    }

    auto values = push_constants{};
    values.cascade_index = cascade_index;

    // Instanced draws only exist culled.
    if (command.instances || !prepare_draw_command(registry, context, command, pipelines, resolve_custom_pipeline, custom_pipelines, {}, {}, bound, current_pipeline, current_mesh, values)) {
      continue;
    }

    values.transform_address = context.transform_address;

    context.command_buffer->push_constants(memory::as_bytes(values));

    const auto& submesh = command.mesh->submeshes()[command.submesh_index];
    context.command_buffer->draw_indexed(submesh.index_count, command.instance_count, submesh.index_offset, 0, 0u);
  }
}

auto submit_draw_commands_indirect(render_context& context, const std::vector<draw_command>& commands, const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>& pipelines, const custom_pipeline_resolver& resolve_custom_pipeline, std::uint32_t cascade_index, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>> solid_pipelines, memory::observer_ptr<const std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u>> masked_pipelines) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();
  auto& indirect_args_buffer = registry.get<graphics::buffer>(context.culled_indirect_args_buffer);

  const auto view = cull_view_index(context, cascade_index);
  const auto args_offset = context.culled_indirect_args_slot_offset + view * context.culled_indirect_args_view_stride;
  const auto transform_address = context.culled_transform_address + view * context.culled_transform_view_stride * sizeof(transform_data);
  auto bound = false;
  auto current_pipeline = static_cast<const graphics::graphics_pipeline*>(nullptr);
  auto current_mesh = memory::make_observer<const assets::mesh>(nullptr);
  auto custom_pipelines = custom_pipeline_map{};

  for (const auto& command : commands) {
    // Laid out by scene_renderer_module, which sized the view's args for every command.
    if (command.lod_args_offset + command.lod_count > context.culled_indirect_args_view_stride) {
      continue;
    }

    if (is_outside_view(context, command, cascade_index)) {
      continue;
    }

    auto values = push_constants{};
    values.cascade_index = cascade_index == late_camera_view ? 0xFFFFFFFFu : cascade_index; // shaders only know the camera

    if (!prepare_draw_command(registry, context, command, pipelines, resolve_custom_pipeline, custom_pipelines, solid_pipelines, masked_pipelines, bound, current_pipeline, current_mesh, values)) {
      continue;
    }

    // One indirect draw per detail level; frustum_cull left zero instances in the levels nothing picked.
    for (auto level = std::uint32_t{0u}; level < command.lod_count; ++level) {
      if (command.instances) {
        // An instanced draw's visible transforms are its own block of the instanced pool, from 0.
        values.transform_address = instanced_transform_address(context, command, cascade_index, level);
        values.transform_offset = 0u;
      } else {
        values.transform_address = transform_address;
        values.transform_offset = command.lod_culled_offset + level * command.instance_count;
      }

      context.command_buffer->push_constants(memory::as_bytes(values));
      context.command_buffer->draw_indexed_indirect(indirect_args_buffer, args_offset + command.lod_args_offset + level, 1u);
    }
  }
}

auto load_compute_pipeline(std::string_view path, std::string_view entry_point, std::string_view name) -> memory::observer_ptr<graphics::compute_pipeline> {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& shader_cache = graphics_module.shader_cache();
  auto& compute_pipeline_cache = graphics_module.compute_pipeline_cache();

  const auto shader = shader_cache.get({std::string{path}, std::vector<graphics::shader_compiler::entry_point_request>{{VK_SHADER_STAGE_COMPUTE_BIT, std::string{entry_point}}}});

  return compute_pipeline_cache.get(graphics::compute_pipeline::create_info{
    .shader = shader,
    .name = std::string{name}
  });
}

auto transition(graphics::command_buffer& command_buffer, graphics::image& image, graphics::image_layout from, graphics::image_layout to, VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) -> void {
  auto data = graphics::command_buffer::image_transition_data{};
  data.image = image.handle();
  data.src_stage_mask = src_stage;
  data.src_access_mask = src_access;
  data.dst_stage_mask = dst_stage;
  data.dst_access_mask = dst_access;
  data.old_layout = from;
  data.new_layout = to;
  data.aspect_mask = image.aspect();
  data.mip_levels = 1u;
  command_buffer.transition_image_layout(data);
}

auto bind_globals(render_context& context) -> void {
  bind_globals(context, context.extent);
}

auto bind_globals(render_context& context, const math::vector2u& extent) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();

  const auto descriptor_set = bindless_table.descriptor_set();
  vkCmdBindDescriptorSets(*context.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, bindless_table.pipeline_layout(), 0u, 1u, &descriptor_set, 0u, nullptr);

  const auto viewport = VkViewport{0.0f, 0.0f, static_cast<std::float_t>(extent.x()), static_cast<std::float_t>(extent.y()), 0.0f, 1.0f};
  context.command_buffer->set_viewport(viewport);

  const auto scissor = VkRect2D{VkOffset2D{0, 0}, VkExtent2D{extent.x(), extent.y()}};
  context.command_buffer->set_scissor(scissor);
}

auto bind_compute_globals(render_context& context) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();

  const auto descriptor_set = bindless_table.descriptor_set();

  vkCmdBindDescriptorSets(*context.command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, bindless_table.pipeline_layout(), 0u, 1u, &descriptor_set, 0u, nullptr);
}

} // namespace sbx::render
