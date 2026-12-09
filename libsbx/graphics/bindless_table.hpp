// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_GRAPHICS_BINDLESS_TABLE_HPP_
#define LIBSBX_GRAPHICS_BINDLESS_TABLE_HPP_

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/graphics/devices/physical_device.hpp>
#include <libsbx/graphics/devices/logical_device.hpp>

#include <libsbx/graphics/resources/sampler.hpp>

namespace sbx::graphics {

/**
 * @brief The single global descriptor set (set 0) and the one pipeline layout every pipeline uses.
 *
 * A resource's array index is its bindless handle, the uint32 a shader indexes with. Writes are
 * batched by register_* and applied by @ref flush_writes.
 */
class bindless_table : public utility::noncopyable {

public:

  inline static constexpr auto set_index = std::uint32_t{0u};

  inline static constexpr auto sampled_image_binding = std::uint32_t{0u};
  inline static constexpr auto sampler_binding = std::uint32_t{1u};
  inline static constexpr auto storage_image_binding = std::uint32_t{2u};
  inline static constexpr auto sampled_cube_binding = std::uint32_t{3u};
  inline static constexpr auto storage_cube_binding = std::uint32_t{4u};
  inline static constexpr auto sampled_array_binding = std::uint32_t{5u};
  inline static constexpr auto sampled_volume_binding = std::uint32_t{6u};
  inline static constexpr auto storage_volume_binding = std::uint32_t{7u};
  
  inline static constexpr auto push_constant_size = std::uint32_t{128u};
  inline static constexpr auto push_constant_stages = VkShaderStageFlags{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT};

  bindless_table(const physical_device& physical_device, const logical_device& logical_device);

  ~bindless_table();

  [[nodiscard]] auto descriptor_set_layout() const noexcept -> VkDescriptorSetLayout {
    return _descriptor_set_layout;
  }

  [[nodiscard]] auto descriptor_set() const noexcept -> VkDescriptorSet {
    return _descriptor_set;
  }

  [[nodiscard]] auto pipeline_layout() const noexcept -> VkPipelineLayout {
    return _pipeline_layout;
  }

  auto register_sampled_image(VkImageView view) -> std::uint32_t;

  auto reserve_sampled_image() -> std::uint32_t;

  auto write_sampled_image(std::uint32_t index, VkImageView view, VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) -> void;

  auto register_storage_image(VkImageView view) -> std::uint32_t;

  auto unregister_sampled_image(std::uint32_t index) -> void;

  auto unregister_storage_image(std::uint32_t index) -> void;

  auto register_sampled_cube(VkImageView view) -> std::uint32_t;

  auto reserve_sampled_cube() -> std::uint32_t;

  auto write_sampled_cube(std::uint32_t index, VkImageView view) -> void;

  auto unregister_sampled_cube(std::uint32_t index) -> void;

  auto register_storage_cube(VkImageView view) -> std::uint32_t;

  auto unregister_storage_cube(std::uint32_t index) -> void;

  /** @brief A slot in the sampled 2D-array binding (Texture2DArray texture_arrays[]), written later via write_sampled_array. */
  auto reserve_sampled_array() -> std::uint32_t;

  auto write_sampled_array(std::uint32_t index, VkImageView view) -> void;

  auto unregister_sampled_array(std::uint32_t index) -> void;

  /**
   * @brief Adds a 3D image view to the sampled volume binding (Texture3D volumes[]).
   *
   * @param view The view, in shader_read_only_optimal whenever a shader samples it.
   *
   * @return The bindless index.
   */
  auto register_sampled_volume(VkImageView view) -> std::uint32_t;

  auto unregister_sampled_volume(std::uint32_t index) -> void;

  /**
   * @brief Adds a 3D image view to the storage volume binding (RWTexture3D<float4> storage_volumes[]).
   *
   * @param view The view, in general whenever a shader writes it.
   *
   * @return The bindless index.
   */
  auto register_storage_volume(VkImageView view) -> std::uint32_t;

  auto unregister_storage_volume(std::uint32_t index) -> void;

  /**
   * @brief Returns the bindless index of a sampler matching @p create_info, creating and caching it on first request.
   */
  auto sampler_index(const sampler::create_info& create_info) -> std::uint32_t;

  /**
   * @brief Applies every pending descriptor write. Called from frame_context::begin_frame.
   */
  auto flush_writes() -> void;

  /**
   * @brief Returns unregistered indices to their free lists once the frame timeline has reached
   * the value they were retired at. unregister_* only parks an index: a frame still in flight may
   * sample it, and handing it out again would rewrite a descriptor that frame is using. Called from
   * frame_context::begin_frame, alongside resource_registry::collect_all.
   */
  auto collect(std::uint64_t completed_value) -> void;

  [[nodiscard]] auto sampled_image_count() const noexcept -> std::uint32_t {
    return _sampled_images.next - static_cast<std::uint32_t>(_sampled_images.released.size());
  }

  [[nodiscard]] auto sampler_count() const noexcept -> std::uint32_t {
    return _samplers.next - static_cast<std::uint32_t>(_samplers.released.size());
  }

  [[nodiscard]] auto storage_image_count() const noexcept -> std::uint32_t {
    return _storage_images.next - static_cast<std::uint32_t>(_storage_images.released.size());
  }

  [[nodiscard]] auto sampled_cube_count() const noexcept -> std::uint32_t {
    return _sampled_cubes.next - static_cast<std::uint32_t>(_sampled_cubes.released.size());
  }

  [[nodiscard]] auto storage_cube_count() const noexcept -> std::uint32_t {
    return _storage_cubes.next - static_cast<std::uint32_t>(_storage_cubes.released.size());
  }

  [[nodiscard]] auto sampled_array_count() const noexcept -> std::uint32_t {
    return _sampled_arrays.next - static_cast<std::uint32_t>(_sampled_arrays.released.size());
  }

  [[nodiscard]] auto cached_sampler_count() const noexcept -> std::uint32_t {
    return static_cast<std::uint32_t>(_sampler_cache.size());
  }

private:

  struct index_allocator {

    struct retired_index {
      std::uint32_t index;
      std::uint64_t timeline_value;
    }; // struct retired_index

    std::uint32_t next{0u};
    std::uint32_t capacity{0u};
    std::vector<std::uint32_t> released{};
    std::vector<retired_index> retired{};

    auto allocate() -> std::uint32_t;

    auto release(std::uint32_t index, std::uint64_t timeline_value) -> void;

    auto collect(std::uint64_t completed_value) -> void;

  }; // struct index_allocator

  /** @brief The timeline value the frame currently being recorded will signal; see collect(). */
  [[nodiscard]] auto _retire_value() const -> std::uint64_t;

  struct pending_write {
    std::uint32_t binding;
    std::uint32_t array_element;
    VkDescriptorType type;
    VkDescriptorImageInfo image_info;
  }; // struct pending_write

  struct sampler_entry {
    graphics::sampler::create_info create_info;
    graphics::sampler sampler;
    std::uint32_t index;
  }; // struct sampler_entry

  VkDescriptorSetLayout _descriptor_set_layout{};
  VkDescriptorPool _descriptor_pool{};
  VkDescriptorSet _descriptor_set{};
  VkPipelineLayout _pipeline_layout{};

  std::mutex _mutex{};

  index_allocator _sampled_images{};
  index_allocator _samplers{};
  index_allocator _storage_images{};
  index_allocator _sampled_cubes{};
  index_allocator _storage_cubes{};
  index_allocator _sampled_arrays{};
  index_allocator _sampled_volumes{};
  index_allocator _storage_volumes{};

  std::vector<pending_write> _pending_writes{};
  std::vector<sampler_entry> _sampler_cache{};

}; // class bindless_table

} // namespace sbx::graphics

#endif // LIBSBX_GRAPHICS_BINDLESS_TABLE_HPP_
