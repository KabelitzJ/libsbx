// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/render_graph.hpp>

#include <algorithm>
#include <optional>
#include <ranges>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <libsbx/utility/profiler.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/resources/resource_registry.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>

namespace sbx::render {

inline constexpr auto pipeline_statistics_flags = VkQueryPipelineStatisticFlags{
  VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_VERTICES_BIT |
  VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_PRIMITIVES_BIT |
  VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT |
  VK_QUERY_PIPELINE_STATISTIC_CLIPPING_INVOCATIONS_BIT |
  VK_QUERY_PIPELINE_STATISTIC_CLIPPING_PRIMITIVES_BIT |
  VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT
};

namespace detail {

auto resource_builder::reads_image(graphics::image_handle image, graphics::pipeline_stage stage, graphics::access access, graphics::image_layout layout, std::uint32_t group_index) -> void {
  _operations.push_back(recorded_operation{.kind = operation_kind::read_image, .group_index = group_index, .image = image, .stage = stage, .access = access, .layout = layout});
}

auto resource_builder::writes_image(graphics::image_handle image, graphics::pipeline_stage stage, graphics::access access, graphics::image_layout layout, std::uint32_t group_index) -> void {
  _operations.push_back(recorded_operation{.kind = operation_kind::write_image, .group_index = group_index, .image = image, .stage = stage, .access = access, .layout = layout});
}

auto resource_builder::reads_buffer(graphics::buffer_handle buffer, graphics::pipeline_stage stage, graphics::access access, std::uint32_t group_index) -> void {
  _operations.push_back(recorded_operation{.kind = operation_kind::read_buffer, .group_index = group_index, .buffer = buffer, .stage = stage, .access = access});
}

auto resource_builder::writes_buffer(graphics::buffer_handle buffer, graphics::pipeline_stage stage, graphics::access access, std::uint32_t group_index) -> void {
  _operations.push_back(recorded_operation{.kind = operation_kind::write_buffer, .group_index = group_index, .buffer = buffer, .stage = stage, .access = access});
}

auto resource_builder::declares_image_ready(graphics::image_handle image, graphics::pipeline_stage stage, graphics::access access, graphics::image_layout layout, std::uint32_t group_index) -> void {
  _operations.push_back(recorded_operation{.kind = operation_kind::declare_image_ready, .group_index = group_index, .image = image, .stage = stage, .access = access, .layout = layout});
}

} // namespace detail

auto graphics_pass_builder::add_group(const render_attachment_group& group) -> std::uint32_t {
  const auto index = _group_count++;
  _group_extents.push_back(group.extent);

  for (const auto& color : group.colors) {
    _operations.push_back(detail::recorded_operation{
      .kind = detail::operation_kind::color_attachment,
      .group_index = index,
      .image = color.image,
      .resolve_image = color.resolve_image,
      .stage = color.stage_mask,
      .access = color.access_mask,
      .layout = graphics::image_layout::color_attachment_optimal,
      .store_op = color.store_op,
      .clear_color = color.clear_value
    });
  }

  if (group.depth) {
    _operations.push_back(detail::recorded_operation{
      .kind = detail::operation_kind::depth_attachment,
      .group_index = index,
      .image = group.depth->image,
      .resolve_image = group.depth->resolve_image,
      .resolve_mode = group.depth->resolve_mode,
      .stage = group.depth->stage_mask,
      .access = group.depth->access_mask,
      .layout = graphics::image_layout::depth_attachment_optimal,
      .store_op = group.depth->store_op,
      .clear_depth = group.depth->clear_value,
      .preserve_contents = group.depth->preserve_contents
    });
  }

  return index;
}

auto graphics_pass_builder::transitions_after(std::uint32_t group_index, graphics::image_handle image, graphics::pipeline_stage dst_stage, graphics::access dst_access, graphics::image_layout dst_layout) -> void {
  _operations.push_back(detail::recorded_operation{
    .kind = detail::operation_kind::transition_after,
    .group_index = group_index,
    .image = image,
    .stage = dst_stage,
    .access = dst_access,
    .layout = dst_layout
  });
}

/**
 * @brief Per-resource sync state the linear compiler tracks while walking the pass list in order.
 *
 * write_stage/write_access: the last write (or layout transition, or declared-ready point) that
 * every later access waits on. read_stages/read_accesses: every read since then that has already
 * been made to wait on it -- a later read in a stage/access not covered yet still needs its own
 * barrier, and a later write has to wait on all of them, not only on the most recent one.
 *
 * touched=false means the first declared access this frame, so the synthesized barrier is a fresh
 * write (old_layout=undefined) that waits on the carried end-of-previous-frame scope.
 */
struct sync_scope {
  graphics::pipeline_stage stage;
  graphics::access access;
}; // struct sync_scope

struct sync_state {
  // How the previous frame left this resource (see compile()); the first barrier this frame waits on it.
  std::optional<sync_scope> carried{};
  graphics::pipeline_stage write_stage{graphics::pipeline_stage::none};
  graphics::access write_access{graphics::access::none};
  graphics::pipeline_stage read_stages{graphics::pipeline_stage::none};
  graphics::access read_accesses{graphics::access::none};
  bool touched{false};
}; // struct sync_state

struct image_state : sync_state {
  graphics::image_layout layout{graphics::image_layout::undefined};

  // For a preserved image: the layout the previous frame left it in, so the first barrier keeps its contents instead of discarding them.
  std::optional<graphics::image_layout> carried_layout{};
}; // struct image_state

using buffer_state = sync_state;

// What a later frame's first access to the resource has to wait on.
[[nodiscard]] auto end_of_frame_scope(const sync_state& state) -> sync_scope {
  return sync_scope{state.write_stage | state.read_stages, state.write_access};
}

struct declared_pass {
  std::vector<detail::recorded_operation> operations;
  std::vector<math::vector2u> group_extents;
}; // struct declared_pass

inline constexpr auto write_access_mask =
  graphics::access::shader_write |
  graphics::access::shader_storage_write |
  graphics::access::color_attachment_write |
  graphics::access::depth_stencil_attachment_write |
  graphics::access::transfer_write |
  graphics::access::host_write |
  graphics::access::memory_write;

[[nodiscard]] auto is_write_access(graphics::access access) noexcept -> bool {
  return (access & write_access_mask) != graphics::access::none;
}

// The source scope the barrier before this access needs, or nullopt when an earlier barrier already covers it. Advances state; a layout transition counts as a write.
[[nodiscard]] auto advance_sync(sync_state& state, graphics::pipeline_stage stage, graphics::access access, bool is_transition) -> std::optional<sync_scope> {
  const auto writes = is_write_access(access);
  const auto is_write = writes || is_transition;

  auto result = std::optional<sync_scope>{};

  if (!state.touched) {
    result = state.carried.value_or(sync_scope{stage, graphics::access::none});
  } else if (is_write) {
    result = sync_scope{state.write_stage | state.read_stages, state.write_access};
  } else if ((state.read_stages & stage) != stage || (state.read_accesses & access) != access) {
    result = sync_scope{state.write_stage, state.write_access};
  }

  if (is_write || !state.touched) {
    // A read that transitioned or first-touched the resource: later accesses chain from this barrier.
    state.write_stage = stage;
    state.write_access = writes ? access : graphics::access::none;
    state.read_stages = writes ? graphics::pipeline_stage::none : stage;
    state.read_accesses = writes ? graphics::access::none : access;
  } else {
    state.read_stages = state.read_stages | stage;
    state.read_accesses = state.read_accesses | access;
  }

  state.touched = true;

  return result;
}

// What a pass's declares_*_ready promises: it made the resource visible to (stage, access) itself.
auto mark_ready(sync_state& state, graphics::pipeline_stage stage, graphics::access access) -> void {
  state.write_stage = stage;
  state.write_access = graphics::access::none;
  state.read_stages = stage;
  state.read_accesses = access;
  state.touched = true;
}

auto render_graph::clear() -> void {
  _compiled.clear();
  _passes.clear();
  _pass_timings.clear();
  _frames_executed = 0u;
}

auto render_graph::compile(const graph_resources& resources) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  // Every pass declares once (declare() may have side effects, e.g. bloom_pass rebuilding its views).
  auto declared = std::vector<declared_pass>{};
  declared.reserve(_passes.size());

  for (auto& pass : _passes) {
    if (pass->kind() == pass_kind::graphics) {
      auto builder = graphics_pass_builder{};
      pass->declare_resources(&builder, nullptr, resources);

      auto extents = std::vector<math::vector2u>{};

      for (auto group_index = std::uint32_t{0u}; group_index < builder.group_count(); ++group_index) {
        extents.push_back(builder.group_extent(group_index));
      }

      declared.push_back(declared_pass{builder.operations(), std::move(extents)});
    } else {
      auto builder = compute_pass_builder{};
      pass->declare_resources(nullptr, &builder, resources);

      declared.push_back(declared_pass{builder.operations(), {}});
    }
  }

  // Walked twice: round 0 finds each resource's end-of-frame state, round 1 compiles with each first barrier waiting on it, since the previous frame may still be running.
  // Buffers aren't carried: graph-tracked buffers have one region per frame slot.
  auto carried_images = std::unordered_map<graphics::image_handle, sync_scope>{};
  auto carried_layouts = std::unordered_map<graphics::image_handle, graphics::image_layout>{};
  auto preserved_images = std::unordered_set<graphics::image_handle>{};

  for (auto round = 0u; round < 2u; ++round) {
    _compiled.clear();
    _resolve_chain_count = 0u;

    // Resolve target -> the chain of color resolves into it that no other access has ended yet.
    auto open_chains = std::unordered_map<graphics::image_handle, std::uint32_t>{};

    auto image_states = std::unordered_map<graphics::image_handle, image_state>{};
    auto buffer_states = std::unordered_map<graphics::buffer_handle, buffer_state>{};

    for (const auto& [image, scope] : carried_images) {
      image_states[image].carried = scope;
    }

    for (const auto& [image, layout] : carried_layouts) {
      image_states[image].carried_layout = layout;
    }

    // Image -> (entry, group) whose first use cleared it; an entry index of _compiled.size() is the entry being built.
    auto cleared_by = std::unordered_map<graphics::image_handle, std::pair<std::size_t, std::uint32_t>>{};

    const auto record_clear = [&](graphics::image_handle image, std::uint32_t group_index) -> void {
      cleared_by[image] = {_compiled.size(), group_index};
    };

    const auto note_dependent_use = [&](compiled_entry& current, graphics::image_handle image) -> void {
      if (const auto clearer = cleared_by.find(image); clearer != cleared_by.end()) {
        const auto [entry_index, group_index] = clearer->second;
        auto& owner = (entry_index == _compiled.size()) ? current : _compiled[entry_index];
        owner.groups[group_index].clear_on_skip = true;
      }
    };

  // A read in an already-covered stage needs no barrier.
    const auto touch_image = [&](graphics::image_handle image, graphics::pipeline_stage stage, graphics::access access, graphics::image_layout layout) -> std::optional<graphics::command_buffer::image_transition_data> {
      auto& state = image_states[image];

      const auto old_layout = state.touched ? state.layout : state.carried_layout.value_or(graphics::image_layout::undefined);
      const auto scope = advance_sync(state, stage, access, state.touched && state.layout != layout);

      state.layout = layout;

      if (!scope) {
        return std::nullopt;
      }

      auto& img = registry.get<graphics::image>(image);

      auto data = graphics::command_buffer::image_transition_data{};
      data.image = img.handle();
      data.src_stage_mask = graphics::to_vk_enum<VkPipelineStageFlags2>(scope->stage);
      data.src_access_mask = graphics::to_vk_enum<VkAccessFlags2>(scope->access);
      data.dst_stage_mask = graphics::to_vk_enum<VkPipelineStageFlags2>(stage);
      data.dst_access_mask = graphics::to_vk_enum<VkAccessFlags2>(access);
      data.old_layout = old_layout;
      data.new_layout = layout;
      data.aspect_mask = img.aspect();
      data.layer_count = 1u;

      return data;
    };

    const auto touch_buffer = [&](graphics::buffer_handle buffer, graphics::pipeline_stage stage, graphics::access access) -> std::optional<VkMemoryBarrier2> {
      const auto scope = advance_sync(buffer_states[buffer], stage, access, false);

      if (!scope) {
        return std::nullopt;
      }

      auto data = VkMemoryBarrier2{};
      data.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
      data.srcStageMask = graphics::to_vk_enum<VkPipelineStageFlags2>(scope->stage);
      data.srcAccessMask = graphics::to_vk_enum<VkAccessFlags2>(scope->access);
      data.dstStageMask = graphics::to_vk_enum<VkPipelineStageFlags2>(stage);
      data.dstAccessMask = graphics::to_vk_enum<VkAccessFlags2>(access);

      return data;
    };

    const auto apply_op = [&](compiled_entry& entry, const detail::recorded_operation& op) -> void {
      using detail::operation_kind;

      open_chains.erase(op.image);

      switch (op.kind) {
        case operation_kind::color_attachment: {
          auto& group = entry.groups[op.group_index];
          group.has_rendering = true;

          // The first touch this compile clears; later touches load. Checked before touch_image marks it.
          const auto is_first_use = !image_states[op.image].touched;

          if (is_first_use) {
            record_clear(op.image, op.group_index);
          } else {
            note_dependent_use(entry, op.image);
          }

          if (const auto barrier = touch_image(op.image, op.stage, op.access, op.layout)) {
            group.entry_image_barriers.push_back(*barrier);
          }

          auto& image = registry.get<graphics::image>(op.image);

          auto info = VkRenderingAttachmentInfo{};
          info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
          info.imageView = image.view();
          info.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
          info.loadOp = is_first_use ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
          info.storeOp = graphics::to_vk_enum<VkAttachmentStoreOp>(op.store_op);
          info.clearValue.color = VkClearColorValue{{op.clear_color.r(), op.clear_color.g(), op.clear_color.b(), op.clear_color.a()}};

          // Without MSAA a pass's multisampled target is its resolve target, so there's nothing to resolve.
          if (op.resolve_image.is_valid() && op.resolve_image != op.image) {
            if (!image_states[op.resolve_image].touched) {
              record_clear(op.resolve_image, op.group_index); // first written by this group's resolve
            }

            if (const auto resolve_barrier = touch_image(op.resolve_image, op.stage, op.access, op.layout)) {
              group.entry_image_barriers.push_back(*resolve_barrier);
            }

            auto& resolve_image = registry.get<graphics::image>(op.resolve_image);

            info.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            info.resolveImageView = resolve_image.view();
            info.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

            group.resolve_views[group.color_attachment_count] = resolve_image.view();

            const auto [chain, is_new] = open_chains.try_emplace(op.resolve_image, _resolve_chain_count);

            if (is_new) {
              ++_resolve_chain_count;
            }

            group.resolve_chains[group.color_attachment_count] = chain->second;
          }

          group.color_attachments[group.color_attachment_count++] = info;

          break;
        }

        case operation_kind::depth_attachment: {
          auto& group = entry.groups[op.group_index];
          group.has_rendering = true;

          // A preserved image is never cleared: its first use this frame loads what the previous frame left.
          const auto is_first_use = !image_states[op.image].touched && !op.preserve_contents;

          if (op.preserve_contents) {
            preserved_images.insert(op.image);
          }

          if (is_first_use) {
            record_clear(op.image, op.group_index);
          } else {
            note_dependent_use(entry, op.image);
          }

          if (const auto barrier = touch_image(op.image, op.stage, op.access, op.layout)) {
            group.entry_image_barriers.push_back(*barrier);
          }

          auto& image = registry.get<graphics::image>(op.image);

          auto info = VkRenderingAttachmentInfo{};
          info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
          info.imageView = image.view();
          info.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
          info.loadOp = is_first_use ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
          info.storeOp = graphics::to_vk_enum<VkAttachmentStoreOp>(op.store_op);
          info.clearValue.depthStencil = VkClearDepthStencilValue{op.clear_depth.depth, op.clear_depth.stencil};

          if (op.resolve_image.is_valid()) {
            if (!image_states[op.resolve_image].touched) {
              record_clear(op.resolve_image, op.group_index); // first written by this group's resolve
            }

            if (const auto resolve_barrier = touch_image(op.resolve_image, graphics::pipeline_stage::color_attachment_output, graphics::access::color_attachment_write, graphics::image_layout::general)) {
              group.entry_image_barriers.push_back(*resolve_barrier);
            }

            auto& resolve_image = registry.get<graphics::image>(op.resolve_image);

            info.resolveMode = graphics::to_vk_enum<VkResolveModeFlagBits>(op.resolve_mode);
            info.resolveImageView = resolve_image.view();
            info.resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL;
          }

          group.depth_attachment = info;
          group.has_depth = true;

          break;
        }

        case operation_kind::read_image:
        case operation_kind::write_image: {
          auto& group = entry.groups[op.group_index];

          note_dependent_use(entry, op.image);

          if (const auto barrier = touch_image(op.image, op.stage, op.access, op.layout)) {
            group.entry_image_barriers.push_back(*barrier);
          }

          break;
        }

        case operation_kind::read_buffer:
        case operation_kind::write_buffer: {
          auto& group = entry.groups[op.group_index];

          if (const auto barrier = touch_buffer(op.buffer, op.stage, op.access)) {
            group.entry_buffer_barriers.push_back(*barrier);
          }

          break;
        }

        case operation_kind::declare_image_ready: {
          auto& state = image_states[op.image];
          mark_ready(state, op.stage, op.access);
          state.layout = op.layout;

          break;
        }

        case operation_kind::transition_after: {
          auto& group = entry.groups[op.group_index];

          if (const auto barrier = touch_image(op.image, op.stage, op.access, op.layout)) {
            group.exit_image_barriers.push_back(*barrier);
          }

          break;
        }
      }
    };

    for (auto pass_index = std::size_t{0u}; pass_index < _passes.size(); ++pass_index) {
      const auto& pass = declared[pass_index];

      auto entry = compiled_entry{memory::make_observer(_passes[pass_index].get()), {}};

      entry.groups.resize(std::max(pass.group_extents.size(), std::size_t{1u}));

      for (auto group_index = std::size_t{0u}; group_index < pass.group_extents.size(); ++group_index) {
        entry.groups[group_index].extent = pass.group_extents[group_index];
      }

      for (const auto& op : pass.operations) {
        apply_op(entry, op);
      }

      _compiled.push_back(std::move(entry));
    }

    if (round == 0u) {
      for (const auto& [image, state] : image_states) {
        carried_images[image] = end_of_frame_scope(state);

        if (preserved_images.contains(image)) {
          carried_layouts[image] = state.layout;
        }
      }
    }
  }
}

auto render_graph::initialize_gpu_queries(const graphics::physical_device& physical_device, const graphics::logical_device& logical_device) -> void {
  _timestamp_period_ns = physical_device.properties().limits.timestampPeriod;

  const auto pass_count = static_cast<std::uint32_t>(_passes.size());
  const auto timestamp_count = pass_count * 2u * graphics::swapchain::max_frames_in_flight;

  _timestamp_pool = std::make_unique<graphics::query_pool>(logical_device, VK_QUERY_TYPE_TIMESTAMP, timestamp_count);

  if (logical_device.enabled_features().core().pipelineStatisticsQuery) {
    _pipeline_stats_pool = std::make_unique<graphics::query_pool>(logical_device, VK_QUERY_TYPE_PIPELINE_STATISTICS, graphics::swapchain::max_frames_in_flight, pipeline_statistics_flags);
  }

  _pass_timings.resize(pass_count);

  for (auto index = std::size_t{0u}; index < _passes.size(); ++index) {
    _pass_timings[index].name = _passes[index]->name();
  }
}

// One dependency for the whole set, unless an image is in it twice: its second barrier has to follow the first.
static auto record_barriers(graphics::command_buffer& command_buffer, std::span<const graphics::command_buffer::image_transition_data> images, std::span<const VkMemoryBarrier2> memory_barriers) -> void {
  for (auto index = std::size_t{1u}; index < images.size(); ++index) {
    const auto earlier = images.first(index);

    if (std::ranges::find(earlier, images[index].image, &graphics::command_buffer::image_transition_data::image) != earlier.end()) {
      for (const auto& image : images) {
        command_buffer.transition_image_layout(image);
      }

      command_buffer.pipeline_barrier({}, memory_barriers);
      return;
    }
  }

  command_buffer.pipeline_barrier(images, memory_barriers);
}

auto render_graph::_select_resolves(const render_context& context) -> void {
  auto resolved_chains = std::vector<bool>(_resolve_chain_count, false);

  // Walked backwards, so the first rendering group met in a chain is its last one.
  for (auto& entry : std::views::reverse(_compiled)) {
    for (auto group_index = static_cast<std::uint32_t>(entry.groups.size()); group_index-- > 0u;) {
      auto& group = entry.groups[group_index];

      const auto has_chain = std::ranges::any_of(group.resolve_chains, [](const auto& chain) { return chain.has_value(); });

      if (!has_chain || !(group.clear_on_skip || entry.pass->is_group_enabled(context, group_index))) {
        continue;
      }

      for (auto index = std::uint32_t{0u}; index < group.color_attachment_count; ++index) {
        const auto chain = group.resolve_chains[index];

        if (!chain) {
          continue;
        }

        auto& attachment = group.color_attachments[index];

        // The spec ignores a resolve view under VK_RESOLVE_MODE_NONE, and validation warns about it.
        const auto resolves = !resolved_chains[*chain];

        attachment.resolveMode = resolves ? VK_RESOLVE_MODE_AVERAGE_BIT : VK_RESOLVE_MODE_NONE;
        attachment.resolveImageView = resolves ? group.resolve_views[index] : VkImageView{VK_NULL_HANDLE};
        resolved_chains[*chain] = true;
      }
    }
  }
}

auto render_graph::execute(render_context& context) -> void {
  _select_resolves(context);

  const auto pass_count = static_cast<std::uint32_t>(_passes.size());
  const auto has_gpu_queries = _timestamp_pool && _pipeline_stats_pool;

  // (slot * pass_count + pass_index) * 2 + is_end; the query pool is sized for this up front.
  const auto timestamp_base = context.slot * pass_count * 2u;

  if (has_gpu_queries) {
    context.command_buffer->reset_query_pool(*_timestamp_pool, timestamp_base, pass_count * 2u);
    context.command_buffer->reset_query_pool(*_pipeline_stats_pool, context.slot, 1u);
    context.command_buffer->begin_query(*_pipeline_stats_pool, context.slot);
  }

  for (auto pass_index = std::size_t{0u}; pass_index < _compiled.size(); ++pass_index) {
    auto& entry = _compiled[pass_index];

    SBX_PROFILE_SCOPE("render_graph::pass");
    [[maybe_unused]] const auto pass_name = entry.pass->name();
    SBX_PROFILE_SET_ZONE_TEXT(pass_name.data(), pass_name.size());

    auto wrote_begin_timestamp = false;

    for (auto group_index = std::uint32_t{0u}; group_index < entry.groups.size(); ++group_index) {
      const auto& group = entry.groups[group_index];

      // A disabled group still issues its barriers, since compile() assumed they ran, and still renders (drawing nothing) when a later group depends on its clear.
      const auto is_enabled = entry.pass->is_group_enabled(context, group_index);
      const auto runs_rendering = group.has_rendering && (is_enabled || group.clear_on_skip);

      if (is_enabled && has_gpu_queries && !wrote_begin_timestamp) {
        context.command_buffer->write_timestamp(*_timestamp_pool, timestamp_base + static_cast<std::uint32_t>(pass_index) * 2u, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT);
        wrote_begin_timestamp = true;
      }

      record_barriers(*context.command_buffer, group.entry_image_barriers, group.entry_buffer_barriers);

      if (runs_rendering) {
        auto rendering_info = VkRenderingInfo{};
        rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering_info.renderArea = VkRect2D{VkOffset2D{0, 0}, VkExtent2D{group.extent.x(), group.extent.y()}};
        rendering_info.layerCount = 1u;
        rendering_info.colorAttachmentCount = group.color_attachment_count;
        rendering_info.pColorAttachments = group.color_attachment_count > 0u ? group.color_attachments.data() : nullptr;
        rendering_info.pDepthAttachment = group.has_depth ? &group.depth_attachment : nullptr;

        context.command_buffer->begin_rendering(rendering_info);
      }

      if (is_enabled) {
        entry.pass->execute_group(context, group_index);
      }

      if (runs_rendering) {
        context.command_buffer->end_rendering();
      }

      record_barriers(*context.command_buffer, group.exit_image_barriers, {});
    }

    if (has_gpu_queries && wrote_begin_timestamp) {
      context.command_buffer->write_timestamp(*_timestamp_pool, timestamp_base + static_cast<std::uint32_t>(pass_index) * 2u + 1u, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
    }
  }

  if (!has_gpu_queries) {
    return;
  }

  context.command_buffer->end_query(*_pipeline_stats_pool, context.slot);

  SBX_PROFILE_SCOPE("render_graph::read_gpu_queries");

  ++_frames_executed;

  if (_frames_executed <= graphics::swapchain::max_frames_in_flight) {
    return;
  }

  auto raw_timestamps = std::vector<std::uint64_t>{};

  for (auto pass_index = std::size_t{0u}; pass_index < _pass_timings.size(); ++pass_index) {
    // This slot's previous frame has finished, so unavailable queries mean the pass was skipped then and took no GPU time.
    if (!_timestamp_pool->try_read_results(timestamp_base + static_cast<std::uint32_t>(pass_index) * 2u, 2u, raw_timestamps)) {
      _pass_timings[pass_index].milliseconds = 0.0f;
      continue;
    }

    const auto begin_ticks = raw_timestamps[0];
    const auto end_ticks = raw_timestamps[1];

    const auto elapsed_ticks = end_ticks >= begin_ticks ? (end_ticks - begin_ticks) : std::uint64_t{0u};

    _pass_timings[pass_index].milliseconds = static_cast<std::float_t>(elapsed_ticks) * _timestamp_period_ns / 1.0e6f;
  }

  auto raw_stats = std::vector<std::uint64_t>{};

  if (_pipeline_stats_pool->try_read_results(context.slot, 1u, raw_stats) && raw_stats.size() >= 6u) {
    _pipeline_stats.input_assembly_vertices = raw_stats[0];
    _pipeline_stats.input_assembly_primitives = raw_stats[1];
    _pipeline_stats.vertex_shader_invocations = raw_stats[2];
    _pipeline_stats.clipping_invocations = raw_stats[3];
    _pipeline_stats.clipping_primitives = raw_stats[4];
    _pipeline_stats.fragment_shader_invocations = raw_stats[5];
  }
}

} // namespace sbx::render
