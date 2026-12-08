// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/graphics/devices/surface.hpp>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/iterator.hpp>
#include <libsbx/utility/overload.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/platform/platform_module.hpp>
#include <libsbx/platform/window.hpp>
#include <libsbx/platform/native_window.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/validate.hpp>

#if defined(SBX_PLATFORM_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vulkan/vulkan_win32.h>
#elif defined(SBX_PLATFORM_LINUX)
#include <X11/Xlib.h>
#include <vulkan/vulkan_xlib.h>
#endif

namespace sbx::graphics {

auto create_surface(VkInstance instance, const platform::native_window& window) -> VkSurfaceKHR {
  auto handle = VkSurfaceKHR{};

#if defined(SBX_PLATFORM_WIN32)
  const auto& win32 = std::get<platform::win32_window>(window);

  auto create_info = VkWin32SurfaceCreateInfoKHR{};
  create_info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
  create_info.hinstance = reinterpret_cast<HINSTANCE>(win32.instance);
  create_info.hwnd = reinterpret_cast<HWND>(win32.window);

  validate(vkCreateWin32SurfaceKHR(instance, &create_info, nullptr, &handle), "vkCreateWin32SurfaceKHR");
#else
  const auto& x11 = std::get<platform::x11_window>(window);

  auto create_info = VkXlibSurfaceCreateInfoKHR{};
  create_info.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
  create_info.dpy = reinterpret_cast<Display*>(x11.display);
  create_info.window = static_cast<Window>(x11.window);

  validate(vkCreateXlibSurfaceKHR(instance, &create_info, nullptr, &handle), "vkCreateXlibSurfaceKHR");
#endif

  return handle;
}

auto surface::required_instance_extensions() -> std::vector<const char*> {
#if defined(SBX_PLATFORM_WIN32)
  return {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
#else
  return {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
#endif
}

surface::surface(const instance& instance, const physical_device& physical_device) {
  auto& platform_module = core::engine::get_module<platform::platform_module>();

  auto& window = platform_module.window();

  _handle = create_surface(instance, window.native_window());

  validate(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device, _handle, &_capabilities), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

  auto surface_format_count = std::uint32_t{0};
	vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device, _handle, &surface_format_count, nullptr);
  
	auto surface_formats = utility::make_vector<VkSurfaceFormatKHR>(surface_format_count);
	vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device, _handle, &surface_format_count, surface_formats.data());

  if (surface_formats.empty()) {
    throw std::runtime_error("No surface formats available");
  }

  _format = _choose_swap_surface_format(surface_formats);
}

surface::~surface() {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& instance = graphics_module.instance();

  vkDestroySurfaceKHR(instance, _handle, nullptr);
}

auto surface::handle() const noexcept -> handle_type {
  return _handle;
}

surface::operator handle_type() const noexcept {
  return _handle;
}

auto surface::capabilities() const noexcept -> VkSurfaceCapabilitiesKHR {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto& physical_device = graphics_module.physical_device();

  auto capabilities = VkSurfaceCapabilitiesKHR{};

  validate(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device, _handle, &capabilities), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

  return capabilities;
}

auto surface::format() const noexcept -> const VkSurfaceFormatKHR& {
  return _format;
}

auto surface::current_extent() const noexcept -> VkExtent2D {
  return capabilities().currentExtent;
}

auto surface::_choose_swap_surface_format(const std::vector<VkSurfaceFormatKHR>& available_formats) -> VkSurfaceFormatKHR {
  for (const auto& available_format : available_formats) {
    if (available_format.format == VK_FORMAT_B8G8R8A8_SRGB && available_format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      return available_format;
    }
  }

  utility::logger<"graphics">::warn("Could not find desired surface format");

  return available_formats[0];
}

} // namespace sbx::graphics
