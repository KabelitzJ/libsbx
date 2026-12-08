// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/platform/platform_module.hpp>

#include <stdexcept>

#include <GLFW/glfw3.h>

#include <libsbx/utility/profiler.hpp>

#include <libsbx/core/engine.hpp>

namespace sbx::platform {

platform_module::context::context() {
  if (!glfwInit()) {
    throw std::runtime_error{"Could not initialize glfw"};
  }

  if (!glfwVulkanSupported()) {
    throw std::runtime_error{"Glfw does not support vulkan"};
  }
}

platform_module::context::~context() {
  glfwTerminate();
}

platform_module::platform_module()
: _context{},
  _window{window::windowed_create_info{"libsbx", core::engine::config().window_size.value_or(math::vector2u{1920u, 1080u})}} { }

platform_module::~platform_module() {

}

auto platform_module::pre_update() -> void {
  SBX_PROFILE_SCOPE("platform_module::update");

  input::_snapshot_key_states();
  input::_snapshot_mouse_button_states();
  input::_transition_deltas();

  glfwPollEvents();

  for (auto device = std::int32_t{0}; device < input::gamepad_count; ++device) {
    const auto was_connected = input::is_gamepad_connected(device);
    const auto is_connected = input::_poll_gamepad(device);

    if (is_connected != was_connected) {
      _on_gamepad_connection_changed(gamepad_connection_event{device, is_connected});
    }
  }
}

auto platform_module::window() -> platform::window& {
  return _window;
}

auto platform_module::on_gamepad_connection_changed() -> signals::signal<const gamepad_connection_event&>& {
  return _on_gamepad_connection_changed;
}

auto platform_module::required_instance_extensions() const -> std::vector<const char*> {
  auto extension_count = std::uint32_t{0};
  auto** extensions = glfwGetRequiredInstanceExtensions(&extension_count);

  return std::vector<const char*>{extensions, extensions + extension_count};
}

} // namespace sbx::platform
