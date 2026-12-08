// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PLATFORM_INPUT_HPP_
#define LIBSBX_PLATFORM_INPUT_HPP_

#include <cinttypes>
#include <cmath>
#include <array>
#include <string>
#include <string_view>

#include <libsbx/math/vector2.hpp>

#include <libsbx/platform/key.hpp>
#include <libsbx/platform/mouse_button.hpp>
#include <libsbx/platform/key_action.hpp>
#include <libsbx/platform/input_mod.hpp>
#include <libsbx/platform/gamepad.hpp>

namespace sbx::platform {

struct key_state {
  // action is glfw's last-reported level (press or release; repeats never reach it, see window.cpp).
  // pressed/released record edges as the events arrive and are cleared once per frame, so a tap that
  // presses and releases within one frame still reports both instead of vanishing.
  key_action action{key_action::release};
  bool pressed{false};
  bool released{false};
}; // struct key_state

/** @brief One gamepad slot's state, sampled once per frame after the event poll. */
struct gamepad_state {
  bool is_connected{false};
  std::array<bool, 15u> is_down{};
  std::array<bool, 15u> was_down{};
  std::array<std::float_t, 6u> axes{};
}; // struct gamepad_state

class input {

  friend class platform_module;
  friend class window;

public:

  input() = delete;

  static auto is_key_pressed(key key) -> bool;
  static auto is_key_down(key key) -> bool;
  static auto is_key_released(key key) -> bool;

  static auto is_mouse_button_pressed(mouse_button button) -> bool;
  static auto is_mouse_button_down(mouse_button button) -> bool;
  static auto is_mouse_button_released(mouse_button button) -> bool;

  static auto mouse_position() -> math::vector2;

  static auto scroll_delta() -> math::vector2;

  /**
   * @brief The cursor's movement this frame, summed over every motion event.
   *
   * In mouse_mode::captured it keeps reporting movement while the cursor itself is locked.
   *
   * @return The movement in window pixels.
   */
  static auto mouse_delta() -> math::vector2;

  /**
   * @brief The key's label in the current keyboard layout, for on-screen prompts.
   *
   * Printable keys use the layout's character, e.g. Z for key::y on a German keyboard; other keys use their name, e.g. Left Shift.
   *
   * @param key The key, by its physical (US layout) position.
   *
   * @return The label.
   */
  static auto key_label(key key) -> std::string;

  /** @brief The number of gamepad slots; device ids are 0 to gamepad_count - 1. */
  inline static constexpr auto gamepad_count = std::int32_t{16};

  /**
   * @brief Whether a gamepad is connected in a slot.
   *
   * @param device The slot.
   *
   * @return True if a joystick with a gamepad mapping is connected there.
   */
  static auto is_gamepad_connected(std::int32_t device) -> bool;

  /**
   * @brief The connected gamepad's name from its mapping.
   *
   * @param device The slot.
   *
   * @return The name, or an empty string if no gamepad is connected there.
   */
  static auto gamepad_name(std::int32_t device) -> std::string;

  /**
   * @brief Whether a gamepad button went down this frame.
   *
   * @param device The slot.
   * @param button The button.
   *
   * @return True on the frame the button went down.
   */
  static auto is_gamepad_button_pressed(std::int32_t device, gamepad_button button) -> bool;

  /**
   * @brief Whether a gamepad button is held.
   *
   * @param device The slot.
   * @param button The button.
   *
   * @return True while the button is held.
   */
  static auto is_gamepad_button_down(std::int32_t device, gamepad_button button) -> bool;

  /**
   * @brief Whether a gamepad button went up this frame.
   *
   * @param device The slot.
   * @param button The button.
   *
   * @return True on the frame the button went up.
   */
  static auto is_gamepad_button_released(std::int32_t device, gamepad_button button) -> bool;

  /**
   * @brief A gamepad axis value, with no deadzone applied.
   *
   * Sticks range from -1 to 1, positive right and down; triggers range from 0 (released) to 1.
   *
   * @param device The slot.
   * @param axis The axis.
   *
   * @return The value, or 0 if no gamepad is connected there.
   */
  static auto gamepad_axis(std::int32_t device, platform::gamepad_axis axis) -> std::float_t;

  /**
   * @brief Adds or replaces gamepad mappings in SDL_GameControllerDB format.
   *
   * Joysticks that gain a mapping show up as connected gamepads from the next frame.
   *
   * @param mappings One mapping per line.
   *
   * @return True if every line parsed.
   */
  static auto add_gamepad_mappings(std::string_view mappings) -> bool;

private:

  static auto _snapshot_key_states() -> void;
  static auto _snapshot_mouse_button_states() -> void;
  static auto _transition_deltas() -> void;
  static auto _poll_gamepad(std::int32_t device) -> bool;
  static auto _gamepad(std::int32_t device) -> const gamepad_state&;

  static auto _apply(key_state& state, key_action action) -> void;

  static auto _update_key_state(key key, key_action action) -> void;
  static auto _update_mouse_button_state(mouse_button button, key_action action) -> void;
  static auto _update_mouse_position(const math::vector2& position, const math::vector2& delta) -> void;
  static auto _update_scroll_delta(const math::vector2& delta) -> void;

  // key's range is [unknown(-1), menu(348)] -- offset by one so unknown lands on slot 0 instead of
  // needing a separate bounds/sentinel check on every lookup.
  inline static constexpr auto key_count = std::size_t{350u};
  inline static constexpr auto mouse_button_count = std::size_t{8u};

  [[nodiscard]] static auto _key_index(key value) noexcept -> std::size_t {
    return static_cast<std::size_t>(static_cast<std::int32_t>(value) + 1);
  }

  [[nodiscard]] static auto _mouse_button_index(mouse_button value) noexcept -> std::size_t {
    return static_cast<std::size_t>(value);
  }

  [[nodiscard]] static constexpr auto _is_down(key_action action) noexcept -> bool {
    return action == key_action::press || action == key_action::repeat;
  }

  static std::array<key_state, key_count> _key_states;
  static std::array<key_state, mouse_button_count> _mouse_button_states;

  static math::vector2 _mouse_position;
  static math::vector2 _scroll_delta;
  static math::vector2 _mouse_delta;

  static std::array<gamepad_state, static_cast<std::size_t>(gamepad_count)> _gamepads;

}; // class input

} // namespace sbx::platform

#endif // LIBSBX_PLATFORM_INPUT_HPP_
