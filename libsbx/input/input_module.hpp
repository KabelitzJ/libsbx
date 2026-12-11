// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_INPUT_INPUT_MODULE_HPP_
#define LIBSBX_INPUT_INPUT_MODULE_HPP_

#include <cmath>
#include <cstdint>
#include <array>
#include <filesystem>
#include <optional>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/input/input_map.hpp>
#include <libsbx/input/action_tracker.hpp>

namespace sbx::input {

/**
 * @brief Action queries and the running input map, loaded from the project.
 *
 * Listed after platform_module, whose pre_update polls the devices this module's pre_update evaluates, and before physics_module, whose fixed_update runs OnFixedUpdate inside the fixed step this module's fixed_update opens.
 */
class input_module : public utility::noncopyable {

public:

  /** @brief The per-user overrides file, in core::engine::persistent_data_directory. */
  inline static constexpr auto overrides_file_name = std::string_view{"input.yaml"};

  /** @brief Extra gamepad mappings a project can ship, in SDL_GameControllerDB format, under StreamingAssets. */
  inline static constexpr auto gamepad_mappings_file_name = std::string_view{"gamecontrollerdb.txt"};

  input_module();

  /** @brief Evaluates every action from the devices platform_module polled this frame. */
  auto pre_update() -> void;

  /** @brief Opens a fixed step, so just_pressed and just_released answer for it. */
  auto fixed_update() -> void;

  /** @brief Closes the frame's fixed steps. */
  auto late_update() -> void;

  /**
   * @brief The frame's action states: is_action_pressed, get_vector and the other queries.
   *
   * @return The tracker.
   */
  [[nodiscard]] auto actions() const noexcept -> const action_tracker&;

  /**
   * @brief The first key, mouse button, wheel turn, gamepad button or gamepad axis past half its range that went down this frame, for "press a key to rebind" screens.
   *
   * Keys and mouse buttons carry the modifiers held with them.
   * A modifier key on its own counts only when it's released before any other input goes down, so holding Ctrl and pressing G gives Ctrl+G.
   * It ignores the game input switch.
   *
   * @return The event, or std::nullopt if nothing went down.
   */
  [[nodiscard]] auto pressed_event() const -> const std::optional<input_event>&;

  /**
   * @brief The running game's input map, which runtime rebinding edits; the project's map is untouched.
   *
   * @return The map.
   */
  [[nodiscard]] auto map() -> input_map&;

  /** @brief Replaces the running map with the project's, dropping runtime changes. */
  auto load_from_project_settings() -> void;

  /**
   * @brief Writes the running map to the per-user overrides file.
   *
   * @return False if the file couldn't be written.
   */
  auto save_overrides() const -> bool;

  /**
   * @brief Merges the per-user overrides file into the running map; see input_map::merge.
   *
   * @return False if there is no overrides file or it couldn't be read.
   */
  auto load_overrides() -> bool;

  /**
   * @brief Turns game input on or off; while off, actions read as released and the managed raw Input reads nothing.
   *
   * The editor turns it off outside Play mode and while the viewport doesn't have focus.
   *
   * @param is_enabled Whether the game receives input.
   */
  auto set_game_input_enabled(bool is_enabled) noexcept -> void;

  /**
   * @brief Whether the game receives input.
   *
   * @return True unless set_game_input_enabled turned it off.
   */
  [[nodiscard]] auto is_game_input_enabled() const noexcept -> bool;

  /**
   * @brief Hands the keyboard to a text field: while set, keys trigger no actions and the managed raw Input reads no keys.
   *
   * Gamepad and mouse input still reach actions, so a gamepad can end the edit.
   *
   * @param is_captured Whether a text field is being edited.
   */
  auto set_keyboard_captured(bool is_captured) noexcept -> void;

  /**
   * @brief Whether a text field has the keyboard.
   *
   * @return True while set_keyboard_captured holds it.
   */
  [[nodiscard]] auto is_keyboard_captured() const noexcept -> bool;

  /**
   * @brief Keeps mouse clicks and wheel scrolls from the game: while set, they trigger no actions and the managed raw Input reads no mouse buttons.
   *
   * The editor sets it while the visible cursor is outside the viewport, so clicks on its own panels never reach the game.
   *
   * @param is_captured Whether something outside the game has the mouse.
   */
  auto set_mouse_captured(bool is_captured) noexcept -> void;

  /**
   * @brief Whether something outside the game has the mouse.
   *
   * @return True while set_mouse_captured holds it.
   */
  [[nodiscard]] auto is_mouse_captured() const noexcept -> bool;

private:

  [[nodiscard]] static auto _overrides_path() -> std::filesystem::path;

  auto _load_gamepad_mappings() -> void;

  auto _find_pressed_event() -> void;

  input_map _map;
  action_tracker _tracker;
  std::uint64_t _project_revision{};
  bool _is_game_input_enabled{true};
  bool _is_keyboard_captured{false};
  bool _is_mouse_captured{false};

  std::optional<input_event> _pressed_event;
  std::optional<platform::key> _lone_modifier;
  std::array<std::array<std::float_t, 6u>, 16u> _previous_axes{};

}; // class input_module

} // namespace sbx::input

#endif // LIBSBX_INPUT_INPUT_MODULE_HPP_
