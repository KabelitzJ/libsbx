// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/platform/input.hpp>

#include <cctype>

#include <GLFW/glfw3.h>

#include <libsbx/utility/title_case.hpp>

namespace sbx::platform {

static_assert(static_cast<std::int32_t>(gamepad_button::a) == GLFW_GAMEPAD_BUTTON_A);
static_assert(static_cast<std::int32_t>(gamepad_button::left_shoulder) == GLFW_GAMEPAD_BUTTON_LEFT_BUMPER);
static_assert(static_cast<std::int32_t>(gamepad_button::guide) == GLFW_GAMEPAD_BUTTON_GUIDE);
static_assert(static_cast<std::int32_t>(gamepad_button::dpad_left) == GLFW_GAMEPAD_BUTTON_DPAD_LEFT);
static_assert(static_cast<std::int32_t>(gamepad_axis::left_x) == GLFW_GAMEPAD_AXIS_LEFT_X);
static_assert(static_cast<std::int32_t>(gamepad_axis::trigger_right) == GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER);
static_assert(input::gamepad_count == GLFW_JOYSTICK_LAST + 1);

std::array<key_state, input::key_count> input::_key_states{};
std::array<key_state, input::mouse_button_count> input::_mouse_button_states{};
math::vector2 input::_mouse_position;
math::vector2 input::_scroll_delta;
math::vector2 input::_mouse_delta;
std::array<gamepad_state, static_cast<std::size_t>(input::gamepad_count)> input::_gamepads{};

auto input::is_key_pressed(key key) -> bool {
  return _key_states[_key_index(key)].pressed;
}

auto input::is_key_down(key key) -> bool {
  return _is_down(_key_states[_key_index(key)].action);
}

auto input::is_key_released(key key) -> bool {
  return _key_states[_key_index(key)].released;
}

auto input::is_mouse_button_pressed(mouse_button button) -> bool {
  return _mouse_button_states[_mouse_button_index(button)].pressed;
}

auto input::is_mouse_button_down(mouse_button button) -> bool {
  return _is_down(_mouse_button_states[_mouse_button_index(button)].action);
}

auto input::is_mouse_button_released(mouse_button button) -> bool {
  return _mouse_button_states[_mouse_button_index(button)].released;
}

auto input::mouse_position() -> math::vector2 {
  return _mouse_position;
}

auto input::scroll_delta() -> math::vector2 {
  return _scroll_delta;
}

auto input::mouse_delta() -> math::vector2 {
  return _mouse_delta;
}

auto input::key_label(key key) -> std::string {
  if (const auto* name = glfwGetKeyName(static_cast<std::int32_t>(key), 0)) {
    auto label = std::string{name};

    if (label.size() == 1u) {
      label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
    }

    return label;
  }

  return utility::title_case(reflection::to_string(key));
}

auto input::is_gamepad_connected(std::int32_t device) -> bool {
  return _gamepad(device).is_connected;
}

auto input::gamepad_name(std::int32_t device) -> std::string {
  if (!is_gamepad_connected(device)) {
    return std::string{};
  }

  const auto* name = glfwGetGamepadName(device);

  return name ? std::string{name} : std::string{};
}

auto input::is_gamepad_button_pressed(std::int32_t device, gamepad_button button) -> bool {
  const auto& state = _gamepad(device);
  const auto index = static_cast<std::size_t>(button);

  return state.is_down[index] && !state.was_down[index];
}

auto input::is_gamepad_button_down(std::int32_t device, gamepad_button button) -> bool {
  return _gamepad(device).is_down[static_cast<std::size_t>(button)];
}

auto input::is_gamepad_button_released(std::int32_t device, gamepad_button button) -> bool {
  const auto& state = _gamepad(device);
  const auto index = static_cast<std::size_t>(button);

  return !state.is_down[index] && state.was_down[index];
}

auto input::gamepad_axis(std::int32_t device, platform::gamepad_axis axis) -> std::float_t {
  return _gamepad(device).axes[static_cast<std::size_t>(axis)];
}

auto input::add_gamepad_mappings(std::string_view mappings) -> bool {
  const auto terminated = std::string{mappings};

  return glfwUpdateGamepadMappings(terminated.c_str()) == GLFW_TRUE;
}

auto input::_gamepad(std::int32_t device) -> const gamepad_state& {
  static const auto disconnected = gamepad_state{};

  if (device < 0 || device >= gamepad_count) {
    return disconnected;
  }

  return _gamepads[static_cast<std::size_t>(device)];
}

auto input::_poll_gamepad(std::int32_t device) -> bool {
  auto& state = _gamepads[static_cast<std::size_t>(device)];

  state.was_down = state.is_down;

  auto glfw_state = GLFWgamepadstate{};

  state.is_connected = glfwJoystickIsGamepad(device) == GLFW_TRUE && glfwGetGamepadState(device, &glfw_state) == GLFW_TRUE;

  if (!state.is_connected) {
    state = gamepad_state{};

    return false;
  }

  for (auto index = std::size_t{0u}; index < state.is_down.size(); ++index) {
    state.is_down[index] = glfw_state.buttons[index] == GLFW_PRESS;
  }

  for (auto index = std::size_t{0u}; index < state.axes.size(); ++index) {
    state.axes[index] = glfw_state.axes[index];
  }

  state.axes[static_cast<std::size_t>(platform::gamepad_axis::trigger_left)] = (state.axes[static_cast<std::size_t>(platform::gamepad_axis::trigger_left)] + 1.0f) * 0.5f;
  state.axes[static_cast<std::size_t>(platform::gamepad_axis::trigger_right)] = (state.axes[static_cast<std::size_t>(platform::gamepad_axis::trigger_right)] + 1.0f) * 0.5f;

  return true;
}

auto input::_snapshot_key_states() -> void {
  for (auto& state : _key_states) {
    state.pressed = false;
    state.released = false;
  }
}

auto input::_snapshot_mouse_button_states() -> void {
  for (auto& state : _mouse_button_states) {
    state.pressed = false;
    state.released = false;
  }
}

auto input::_apply(key_state& state, key_action action) -> void {
  if (_is_down(action) && !_is_down(state.action)) {
    state.pressed = true;
  } else if (!_is_down(action) && _is_down(state.action)) {
    state.released = true;
  }

  state.action = action;
}

auto input::_transition_deltas() -> void {
  _scroll_delta = math::vector2{};
  _mouse_delta = math::vector2{};
}

auto input::_update_key_state(key key, key_action action) -> void {
  _apply(_key_states[_key_index(key)], action);
}

auto input::_update_mouse_button_state(mouse_button button, key_action action) -> void {
  _apply(_mouse_button_states[_mouse_button_index(button)], action);
}

auto input::_update_mouse_position(const math::vector2& position, const math::vector2& delta) -> void {
  _mouse_position = position;
  _mouse_delta += delta;
}

auto input::_update_scroll_delta(const math::vector2& delta) -> void {
  _scroll_delta = delta;
}

} // namespace sbx::platform
