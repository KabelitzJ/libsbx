// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_GRAPHICS_DEVICES_SURFACE_HPP_
#define LIBSBX_GRAPHICS_DEVICES_SURFACE_HPP_

#include <vector>

#include <vulkan/vulkan.h>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/graphics/devices/instance.hpp>
#include <libsbx/graphics/devices/physical_device.hpp>

namespace sbx::graphics {

class surface : public utility::noncopyable {

public:

  using handle_type = VkSurfaceKHR;

  surface(const instance& instance, const physical_device& physical_device);

  ~surface();

  /**
   * @brief The instance extensions a surface for the platform window needs: VK_KHR_surface and the one for its windowing system.
   *
   * @return The extension names.
   */
  [[nodiscard]] static auto required_instance_extensions() -> std::vector<const char*>;

  auto handle() const noexcept -> handle_type;

  operator handle_type() const noexcept;

  auto capabilities() const noexcept -> VkSurfaceCapabilitiesKHR;

  auto format() const noexcept -> const VkSurfaceFormatKHR&;

  auto current_extent() const noexcept -> VkExtent2D;

private:

  static auto _choose_swap_surface_format(const std::vector<VkSurfaceFormatKHR>& available_formats) -> VkSurfaceFormatKHR;

  handle_type _handle{};
	VkSurfaceCapabilitiesKHR _capabilities{};
	VkSurfaceFormatKHR _format{};

}; // class surface

} // namespace sbx::graphics

#endif // LIBSBX_GRAPHICS_DEVICES_SURFACE_HPP_
