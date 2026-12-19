// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/graphics/commands/command_buffer.hpp>
#include <libsbx/graphics/commands/fence.hpp>

#include <algorithm>
#include <array>
#include <vector>

#include <libsbx/core/engine.hpp>

#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/logger.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/validate.hpp>

namespace sbx::graphics {

inline static constexpr auto submit_pipeline_stages = VkPipelineStageFlags{VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};

command_buffer::command_buffer(const queue::type type, bool should_begin, VkCommandBufferLevel buffer_level)
: _queue_type{type},
  _is_recording{false} {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& logical_device = graphics_module.logical_device();

  _command_pool = graphics_module.command_pool(type);

  auto command_buffer_allocate_info = VkCommandBufferAllocateInfo{};
	command_buffer_allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	command_buffer_allocate_info.commandPool = *_command_pool;
	command_buffer_allocate_info.level = buffer_level;
	command_buffer_allocate_info.commandBufferCount = 1;

  validate(vkAllocateCommandBuffers(logical_device, &command_buffer_allocate_info, &_handle), "vkAllocateCommandBuffers");

  logical_device.set_debug_name(_handle, "Command Buffer");

  if (should_begin) {
    begin();
  }
}

command_buffer::command_buffer(command_buffer&& other) noexcept
: _command_pool{std::move(other._command_pool)},
  _handle{std::exchange(other._handle, nullptr)},
  _queue_type{other._queue_type},
  _is_recording{std::exchange(other._is_recording, false)} { }

command_buffer::~command_buffer() {
  if (!_command_pool || !_handle) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& logical_device = graphics_module.logical_device();

  vkFreeCommandBuffers(logical_device, *_command_pool, 1, &_handle);
}

auto command_buffer::operator=(command_buffer&& other) noexcept -> command_buffer& {
  if (this != &other) {
    // Same guarded free as the destructor -- freeing unconditionally here (as this used to, right
    // after the guarded free above it) double-frees the handle when the guard was true, and
    // dereferences a null _command_pool when it was false (default-constructed/already-moved-from).
    if (_command_pool && _handle != VK_NULL_HANDLE) {
      auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
      auto& logical_device = graphics_module.logical_device();

      vkFreeCommandBuffers(logical_device, *_command_pool, 1u, &_handle);
    }

    _command_pool = std::move(other._command_pool);
    _handle = std::exchange(other._handle, nullptr);
    _queue_type = other._queue_type;
    _is_recording = std::exchange(other._is_recording, false);
  }

  return *this;
}

auto command_buffer::handle() const noexcept -> VkCommandBuffer {
  return _handle;
}

command_buffer::operator VkCommandBuffer() const noexcept {
  return _handle;
}

auto command_buffer::type() const noexcept -> queue::type {
  return _queue_type;
}

auto command_buffer::is_running() const noexcept -> bool {
  return _is_recording;
}

auto command_buffer::begin(VkCommandBufferUsageFlags usage) -> void {
  if (_is_recording) {
    utility::logger<"graphics">::warn("Tried to begin recording a command buffer that was already beeing recorded");
    return;
  }

  auto command_buffer_begin_info = VkCommandBufferBeginInfo{};
	command_buffer_begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	command_buffer_begin_info.flags = usage;

	validate(vkBeginCommandBuffer(_handle, &command_buffer_begin_info), "vkBeginCommandBuffer");

	_is_recording = true;
}

auto command_buffer::end() -> void {
  if (!_is_recording) {
    utility::logger<"graphics">::warn("Tried to stop recording a command buffer that was not beeing recorded");
    return;
  }

  validate(vkEndCommandBuffer(_handle), "vkEndCommandBuffer");

  _is_recording = false;
}

auto command_buffer::submit_idle() -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto& logical_device = graphics_module.logical_device();
	const auto& selected_queue = logical_device.queue(_queue_type);

	if (_is_recording) {
		end();
  }

	auto submit_info = VkSubmitInfo{};
	submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit_info.commandBufferCount = 1;
	submit_info.pCommandBuffers = &_handle;

  // Per-thread and reused, so concurrent submit_idle calls on different threads never share it.
  auto& done = graphics_module.submit_fence();

  {
    const auto lock = selected_queue.lock();
    validate(vkQueueSubmit(selected_queue, 1, &submit_info, done), "vkQueueSubmit");
  }

  done.wait();
  done.reset();
}

auto command_buffer::submit(const std::vector<wait_semaphore>& wait_semaphores, const VkSemaphore& signal_semaphore, const VkFence& fence, std::uint64_t signal_value) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto& logical_device = graphics_module.logical_device();
	const auto& selected_queue = logical_device.queue(_queue_type);

	if (_is_recording) {
		end();
  }

  auto submit_info = VkSubmitInfo{};
	submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit_info.commandBufferCount = 1;
	submit_info.pCommandBuffers = &_handle;

  auto stages = std::vector<VkPipelineStageFlags>{};
  auto semaphores = std::vector<VkSemaphore>{};

  if (!wait_semaphores.empty()) {
    semaphores.reserve(wait_semaphores.size());
    stages.reserve(wait_semaphores.size());

    for (const auto& data : wait_semaphores) {
      semaphores.push_back(data.semaphore);
      stages.push_back(data.stage);
    }

		submit_info.waitSemaphoreCount = static_cast<std::uint32_t>(semaphores.size());
		submit_info.pWaitSemaphores = semaphores.data();
		submit_info.pWaitDstStageMask = stages.data();
	}

	if (signal_semaphore) {
		submit_info.signalSemaphoreCount = 1;
		submit_info.pSignalSemaphores = &signal_semaphore;
	}

  auto timeline_submit_info = VkTimelineSemaphoreSubmitInfo{};

  if (signal_semaphore && signal_value != 0u) {
    timeline_submit_info.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    timeline_submit_info.signalSemaphoreValueCount = 1u;
    timeline_submit_info.pSignalSemaphoreValues = &signal_value;

    submit_info.pNext = &timeline_submit_info;
  }

	if (fence) {
		validate(vkResetFences(logical_device, 1, &fence), "vkResetFences");
  }

  const auto lock = selected_queue.lock();

	validate(vkQueueSubmit(selected_queue, 1, &submit_info, fence), "vkQueueSubmit");
}

auto command_buffer::copy_buffer(const VkBuffer& source, const VkBuffer& destination, const VkBufferCopy& region) -> void {
  vkCmdCopyBuffer(_handle, source, destination, 1, &region);
}

auto command_buffer::buffer_barrier(const buffer_barrier_data& data) -> void {
  auto buffer_barrier_info = std::vector<VkBufferMemoryBarrier>{};
  buffer_barrier_info.reserve(data.buffers.size());

  for (const auto& buffer : data.buffers) {
    auto buffer_barrier = VkBufferMemoryBarrier{};
    buffer_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    buffer_barrier.srcAccessMask = data.src_access_mask;
    buffer_barrier.dstAccessMask = data.dst_access_mask;
    buffer_barrier.srcQueueFamilyIndex = data.src_queue_family;
    buffer_barrier.dstQueueFamilyIndex = data.dst_queue_family;
    buffer_barrier.buffer = buffer;
    buffer_barrier.offset = 0u;
    buffer_barrier.size = VK_WHOLE_SIZE;

    buffer_barrier_info.push_back(buffer_barrier);
  }

  vkCmdPipelineBarrier(_handle, data.src_stage_mask, data.dst_stage_mask, 0, 0, nullptr, static_cast<std::uint32_t>(buffer_barrier_info.size()), buffer_barrier_info.data(), 0, nullptr);
}

auto command_buffer::acquire_image_ownership(const std::vector<image_acquire_data>& acquires) -> void {
  if (acquires.empty()) {
    return;
  }

  auto barriers = std::vector<VkImageMemoryBarrier2>{};
  barriers.reserve(acquires.size());

  for (const auto& data : acquires) {
    auto image_barrier = VkImageMemoryBarrier2{};
    image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    image_barrier.srcStageMask = VK_PIPELINE_STAGE_2_NONE_KHR;
    image_barrier.srcAccessMask = 0;
    image_barrier.dstStageMask = data.dst_stage_mask;
    image_barrier.oldLayout = to_vk_enum<VkImageLayout>(data.old_layout);
    image_barrier.newLayout = to_vk_enum<VkImageLayout>(data.new_layout);
    image_barrier.srcQueueFamilyIndex = data.src_queue_family;
    image_barrier.dstQueueFamilyIndex = data.dst_queue_family;
    image_barrier.image = data.image;
    image_barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    image_barrier.subresourceRange.baseMipLevel = 0u;
    image_barrier.subresourceRange.levelCount = data.mip_levels;
    image_barrier.subresourceRange.baseArrayLayer = data.base_array_layer;
    image_barrier.subresourceRange.layerCount = data.layer_count;

    barriers.push_back(image_barrier);
  }

  auto dependency_info = VkDependencyInfo{};
  dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dependency_info.imageMemoryBarrierCount = static_cast<std::uint32_t>(barriers.size());
  dependency_info.pImageMemoryBarriers = barriers.data();

  vkCmdPipelineBarrier2(_handle, &dependency_info);
}

auto command_buffer::release_image_ownership(const std::vector<image_release_data>& releases) -> void {
  if (releases.empty()) {
    return;
  }

  auto barriers = std::vector<VkImageMemoryBarrier2>{};
  barriers.reserve(releases.size());

  for (const auto& data : releases) {
    auto image_barrier = VkImageMemoryBarrier2{};
    image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    image_barrier.srcStageMask = data.src_stage_mask;
    image_barrier.srcAccessMask = data.src_access_mask;
    image_barrier.dstStageMask = VK_PIPELINE_STAGE_2_NONE_KHR;
    image_barrier.dstAccessMask = 0;
    image_barrier.oldLayout = to_vk_enum<VkImageLayout>(data.old_layout);
    image_barrier.newLayout = to_vk_enum<VkImageLayout>(data.new_layout);
    image_barrier.srcQueueFamilyIndex = data.src_queue_family;
    image_barrier.dstQueueFamilyIndex = data.dst_queue_family;
    image_barrier.image = data.image;
    image_barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    image_barrier.subresourceRange.baseMipLevel = 0u;
    image_barrier.subresourceRange.levelCount = data.mip_levels;
    image_barrier.subresourceRange.baseArrayLayer = data.base_array_layer;
    image_barrier.subresourceRange.layerCount = data.layer_count;

    barriers.push_back(image_barrier);
  }

  auto dependency_info = VkDependencyInfo{};
  dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dependency_info.imageMemoryBarrierCount = static_cast<std::uint32_t>(barriers.size());
  dependency_info.pImageMemoryBarriers = barriers.data();

  vkCmdPipelineBarrier2(_handle, &dependency_info);
}

auto command_buffer::memory_dependency(const VkMemoryBarrier2& memory_barrier) -> void {
  auto dependency_info = VkDependencyInfo{};
  dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dependency_info.memoryBarrierCount = 1u;
  dependency_info.pMemoryBarriers = &memory_barrier;

  vkCmdPipelineBarrier2(_handle, &dependency_info);
}

auto command_buffer::release_buffer_ownership(const std::vector<buffer_release_data>& releases) -> void {
  if (releases.empty()) {
    return;
  }

  auto barriers = std::vector<VkBufferMemoryBarrier2>{};
  barriers.reserve(releases.size());

  for (const auto& data : releases) {
    auto buffer_barrier = VkBufferMemoryBarrier2{ };
    buffer_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    buffer_barrier.srcStageMask = data.src_stage_mask;
    buffer_barrier.srcAccessMask = data.src_access_mask;
    buffer_barrier.srcQueueFamilyIndex = data.src_queue_family;
    buffer_barrier.dstQueueFamilyIndex = data.dst_queue_family;
    buffer_barrier.buffer = data.buffer;
    buffer_barrier.offset = data.offset;
    buffer_barrier.size = data.size;

    barriers.push_back(buffer_barrier);
  }

  auto dependency_info = VkDependencyInfo{};
  dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dependency_info.bufferMemoryBarrierCount = static_cast<std::uint32_t>(barriers.size());
  dependency_info.pBufferMemoryBarriers = barriers.data();

  vkCmdPipelineBarrier2(_handle, &dependency_info);
}

auto command_buffer::acquire_buffer_ownership(const std::vector<buffer_acquire_data>& acquires) -> void {
  if (acquires.empty()) {
    return;
  }

  auto barriers = std::vector<VkBufferMemoryBarrier2>{};
  barriers.reserve(acquires.size());

  for (const auto& data : acquires) {
    auto buffer_barrier = VkBufferMemoryBarrier2{};
    buffer_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    buffer_barrier.dstStageMask = data.dst_stage_mask;
    buffer_barrier.dstAccessMask = data.dst_access_mask;
    buffer_barrier.srcQueueFamilyIndex = data.src_queue_family;
    buffer_barrier.dstQueueFamilyIndex = data.dst_queue_family;
    buffer_barrier.buffer = data.buffer;
    buffer_barrier.offset = data.offset;
    buffer_barrier.size = data.size;

    barriers.push_back(buffer_barrier);
  }

  auto dependency_info = VkDependencyInfo{};
  dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dependency_info.bufferMemoryBarrierCount = static_cast<std::uint32_t>(barriers.size());
  dependency_info.pBufferMemoryBarriers = barriers.data();

  vkCmdPipelineBarrier2(_handle, &dependency_info);
}

auto command_buffer::transition_image_layout(const image_transition_data& data) -> void {
  pipeline_barrier(std::span{&data, 1u}, {});
}

auto command_buffer::pipeline_barrier(std::span<const image_transition_data> images, std::span<const VkMemoryBarrier2> memory_barriers) -> void {
  if (images.empty() && memory_barriers.empty()) {
    return;
  }

  auto image_barriers = std::vector<VkImageMemoryBarrier2>{};
  image_barriers.reserve(images.size());

  for (const auto& data : images) {
    auto image_barrier = VkImageMemoryBarrier2{};
    image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    image_barrier.srcStageMask = data.src_stage_mask;
    image_barrier.srcAccessMask = data.src_access_mask;
    image_barrier.dstStageMask = data.dst_stage_mask;
    image_barrier.dstAccessMask = data.dst_access_mask;
    image_barrier.oldLayout = to_vk_enum<VkImageLayout>(data.old_layout);
    image_barrier.newLayout = to_vk_enum<VkImageLayout>(data.new_layout);
    image_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    image_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    image_barrier.image = data.image;
    image_barrier.subresourceRange.aspectMask = data.aspect_mask;
    image_barrier.subresourceRange.baseMipLevel = data.base_mip_level;
    image_barrier.subresourceRange.levelCount = data.mip_levels;
    image_barrier.subresourceRange.baseArrayLayer = data.base_array_layer;
    image_barrier.subresourceRange.layerCount = data.layer_count;

    image_barriers.push_back(image_barrier);
  }

  auto dependency_info = VkDependencyInfo{};
  dependency_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dependency_info.memoryBarrierCount = static_cast<std::uint32_t>(memory_barriers.size());
  dependency_info.pMemoryBarriers = memory_barriers.data();
  dependency_info.imageMemoryBarrierCount = static_cast<std::uint32_t>(image_barriers.size());
  dependency_info.pImageMemoryBarriers = image_barriers.data();

  vkCmdPipelineBarrier2(_handle, &dependency_info);
}

auto command_buffer::set_viewport(const VkViewport& viewport) -> void {
  vkCmdSetViewport(_handle, 0, 1, &viewport);
}

auto command_buffer::set_scissor(const VkRect2D& scissor) -> void {
  vkCmdSetScissor(_handle, 0, 1, &scissor); 
}

// auto command_buffer::bind_pipeline(const pipeline& pipeline, VkPipelineBindPoint bind_point) -> void {
//   vkCmdBindPipeline(_handle, bind_point, pipeline);
// }

auto command_buffer::bind_vertex_buffer(std::uint32_t first_binding, const VkBuffer& buffer) -> void {
  auto buffers = std::array<VkBuffer, 1>{buffer};
  auto offsets = std::array<VkDeviceSize, 1>{0};

  vkCmdBindVertexBuffers(_handle, first_binding, 1, buffers.data(), offsets.data());
}

auto command_buffer::bind_index_buffer(const VkBuffer& buffer, VkDeviceSize offset, VkIndexType index_type) -> void {
  vkCmdBindIndexBuffer(_handle, buffer, offset, index_type);
}

auto command_buffer::bind_pipeline(const graphics::graphics_pipeline& pipeline) -> void {
  vkCmdBindPipeline(_handle, to_vk_enum<VkPipelineBindPoint>(pipeline.bind_point()), pipeline.handle());
}

auto command_buffer::bind_pipeline(const graphics::compute_pipeline& pipeline) -> void {
  vkCmdBindPipeline(_handle, to_vk_enum<VkPipelineBindPoint>(pipeline.bind_point()), pipeline.handle());
}

auto command_buffer::dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y, std::uint32_t group_count_z) -> void {
  vkCmdDispatch(_handle, group_count_x, group_count_y, group_count_z);
}

auto command_buffer::dispatch_indirect(VkBuffer buffer, VkDeviceSize offset) -> void {
  vkCmdDispatchIndirect(_handle, buffer, offset);
}

auto command_buffer::draw(std::uint32_t vertex_count, std::uint32_t instance_count, std::uint32_t first_vertex, std::uint32_t first_instance) -> void {
  vkCmdDraw(_handle, vertex_count, instance_count, first_vertex, first_instance);
}

auto command_buffer::draw_indexed(std::uint32_t index_count, std::uint32_t instance_count, std::uint32_t first_index, std::int32_t vertex_offset, std::uint32_t first_instance) -> void {
  vkCmdDrawIndexed(_handle, index_count, instance_count, first_index, vertex_offset, first_instance);
}

auto command_buffer::draw_indirect(VkBuffer buffer, std::uint32_t offset, std::uint32_t count) -> void {
  vkCmdDrawIndirect(_handle, buffer, offset * sizeof(VkDrawIndirectCommand), count, sizeof(VkDrawIndirectCommand));
}

auto command_buffer::draw_indexed_indirect(VkBuffer buffer, std::uint32_t offset, std::uint32_t count) -> void {
  vkCmdDrawIndexedIndirect(_handle, buffer, offset * sizeof(VkDrawIndexedIndirectCommand), count, sizeof(VkDrawIndexedIndirectCommand));
}

auto command_buffer::draw_indexed_indirect_count(VkBuffer buffer, std::uint32_t offset, VkBuffer count_buffer, std::uint32_t count_buffer_offset, std::uint32_t max_draw_count) -> void {
  vkCmdDrawIndexedIndirectCount(_handle, buffer, offset * sizeof(VkDrawIndexedIndirectCommand), count_buffer, count_buffer_offset * sizeof(std::uint32_t), max_draw_count, sizeof(VkDrawIndexedIndirectCommand));
}

auto command_buffer::begin_render_pass(const VkRenderPassBeginInfo& renderpass_begin_info, VkSubpassContents subpass_contents) -> void {
  vkCmdBeginRenderPass(_handle, &renderpass_begin_info, subpass_contents);
}

auto command_buffer::end_render_pass() -> void {
  vkCmdEndRenderPass(_handle);
}

auto command_buffer::fill_buffer(const VkBuffer& buffer, VkDeviceSize offset, VkDeviceSize size, std::uint32_t data) -> void {
  vkCmdFillBuffer(_handle, buffer, offset, size, data);
}

auto command_buffer::push_constants(std::span<const std::byte> values) -> void {
  auto& table = core::engine::get_module<graphics_module>().bindless_table();

  utility::assert_that(values.size() <= bindless_table::push_constant_size, "Push constants must not exceed the bindless range");

  auto block = std::array<std::byte, bindless_table::push_constant_size>{};
  std::ranges::copy(values, block.begin());

  vkCmdPushConstants(_handle, table.pipeline_layout(), bindless_table::push_constant_stages, 0u, bindless_table::push_constant_size, block.data());
}

auto command_buffer::begin_rendering(const VkRenderingInfo& rendering_info) -> void {
  vkCmdBeginRendering(_handle, &rendering_info);
}

auto command_buffer::end_rendering() -> void {
  vkCmdEndRendering(_handle);
}

auto command_buffer::reset(VkCommandBufferResetFlags flags) -> void {
  validate(vkResetCommandBuffer(_handle, flags), "vkResetCommandBuffer");

  _is_recording = false;
}

auto command_buffer::execute_commands(const std::vector<command_buffer>& commands) -> void {
  auto handles = std::vector<VkCommandBuffer>{};
  handles.reserve(commands.size());

  for (const auto& command : commands) {
    handles.push_back(command);
  }

  vkCmdExecuteCommands(_handle, static_cast<std::uint32_t>(handles.size()), handles.data());
}

auto command_buffer::reset_query_pool(VkQueryPool pool, std::uint32_t first_query, std::uint32_t query_count) -> void {
  vkCmdResetQueryPool(_handle, pool, first_query, query_count);
}

auto command_buffer::write_timestamp(VkQueryPool pool, std::uint32_t query, VkPipelineStageFlagBits2 stage) -> void {
  vkCmdWriteTimestamp2(_handle, stage, pool, query);
}

auto command_buffer::begin_query(VkQueryPool pool, std::uint32_t query) -> void {
  vkCmdBeginQuery(_handle, pool, query, 0);
}

auto command_buffer::end_query(VkQueryPool pool, std::uint32_t query) -> void {
  vkCmdEndQuery(_handle, pool, query);
}

} // namespace sbx::graphics
