// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_INPUT_INPUT_MAP_HPP_
#define LIBSBX_INPUT_INPUT_MAP_HPP_

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/hash.hpp>

#include <libsbx/reflection/enum.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/platform/key.hpp>
#include <libsbx/platform/mouse_button.hpp>
#include <libsbx/platform/input_mod.hpp>
#include <libsbx/platform/gamepad.hpp>

namespace sbx::input {

/** @brief The gamepad device id that matches every connected gamepad. */
inline constexpr auto any_device = std::int32_t{-1};

/** @brief A new action's deadzone. */
inline constexpr auto default_deadzone = std::float_t{0.2f};

/** @brief A mouse wheel direction, bindable like a button. */
enum class [[=reflection::named]] mouse_wheel : std::uint8_t {
  up,
  down,
  left,
  right
}; // enum class mouse_wheel

/** @brief A key, by physical (US layout) position, with the modifiers that must be held. */
struct key_event {
  platform::key key{platform::key::unknown};
  platform::input_mod modifiers{};

  auto operator==(const key_event& other) const -> bool = default;
}; // struct key_event

/** @brief A mouse button with the modifiers that must be held. */
struct mouse_button_event {
  platform::mouse_button button{platform::mouse_button::left};
  platform::input_mod modifiers{};

  auto operator==(const mouse_button_event& other) const -> bool = default;
}; // struct mouse_button_event

/** @brief A mouse wheel direction with the modifiers that must be held; down for the frames the wheel turns that way. */
struct mouse_wheel_event {
  mouse_wheel direction{mouse_wheel::up};
  platform::input_mod modifiers{};

  auto operator==(const mouse_wheel_event& other) const -> bool = default;
}; // struct mouse_wheel_event

/** @brief A gamepad button on one gamepad, or on any with any_device. */
struct gamepad_button_event {
  std::int32_t device{any_device};
  platform::gamepad_button button{platform::gamepad_button::a};

  auto operator==(const gamepad_button_event& other) const -> bool = default;
}; // struct gamepad_button_event

/** @brief One direction of a gamepad axis on one gamepad, or on any with any_device; direction is 1 or -1. */
struct gamepad_axis_event {
  std::int32_t device{any_device};
  platform::gamepad_axis axis{platform::gamepad_axis::left_x};
  std::float_t direction{1.0f};

  auto operator==(const gamepad_axis_event& other) const -> bool = default;
}; // struct gamepad_axis_event

/** @brief Anything an action can be bound to. */
using input_event = std::variant<key_event, mouse_button_event, mouse_wheel_event, gamepad_button_event, gamepad_axis_event>;

/**
 * @brief The id an action is stored and queried by: the 64-bit fnv1a hash of its name.
 *
 * Sbx.Core's InputAction computes the same hash, so managed queries cross the boundary as one integer.
 *
 * @param name The action's name.
 *
 * @return The hash.
 */
[[nodiscard]] constexpr auto action_hash(std::string_view name) noexcept -> std::uint64_t {
  return utility::fnv1a_hash<char, std::uint64_t>{}(name);
}

/** @brief An action name or its hash, so queries take either. */
struct action_id {

  std::uint64_t hash{};

  constexpr action_id(const char* name) noexcept
  : hash{action_hash(name)} { }

  constexpr action_id(std::string_view name) noexcept
  : hash{action_hash(name)} { }

  constexpr action_id(const std::string& name) noexcept
  : hash{action_hash(name)} { }

  /**
   * @brief Wraps a hash computed earlier.
   *
   * @param hash The action_hash of the name.
   *
   * @return The id.
   */
  [[nodiscard]] static constexpr auto from_hash(std::uint64_t hash) noexcept -> action_id {
    auto result = action_id{std::string_view{}};

    result.hash = hash;

    return result;
  }

}; // struct action_id

/**
 * @brief A short label for an event, for the Input Map editor and rebinding menus, e.g. "Ctrl+Shift+A", "Mouse Wheel Up", "Gamepad A", "Left Stick X-".
 *
 * Keys use their label in the current keyboard layout.
 *
 * @param event The event.
 *
 * @return The label.
 */
[[nodiscard]] auto to_display_string(const input_event& event) -> std::string;

/** @brief A named action: its deadzone and every event that triggers it. */
struct input_action {
  std::string name;
  std::uint64_t hash{};
  std::float_t deadzone{default_deadzone};
  std::vector<input_event> events;

  auto operator==(const input_action& other) const -> bool = default;
}; // struct input_action

/** @brief The project's actions in a stable order; serialized under the project file's `input:` section. */
class input_map {

public:

  /**
   * @brief The built-in ui_* actions, which new and upgraded projects start with and canvas navigation uses.
   *
   * @return The map.
   */
  [[nodiscard]] static auto defaults() -> input_map;

  /**
   * @brief Reads a map written by write.
   *
   * Events with unknown names are skipped.
   *
   * @param node The `input` node: a map with an `actions` sequence.
   *
   * @return The map.
   *
   * @throws YAML::Exception If a value has the wrong type.
   */
  [[nodiscard]] static auto read(const YAML::Node& node) -> input_map;

  /**
   * @brief Writes the map as a YAML map with an `actions` sequence.
   *
   * @param emitter The emitter, positioned where a value goes.
   */
  auto write(YAML::Emitter& emitter) const -> void;

  /**
   * @brief Adds an action with no events.
   *
   * @param name The action's name.
   * @param deadzone Its deadzone.
   *
   * @return False if an action with that name exists.
   */
  auto add_action(std::string name, std::float_t deadzone = default_deadzone) -> bool;

  /**
   * @brief Removes an action.
   *
   * @param action The action.
   *
   * @return False if there was no such action.
   */
  auto erase_action(action_id action) -> bool;

  /**
   * @brief Renames an action, keeping its place, deadzone and events.
   *
   * @param action The action.
   * @param name The new name.
   *
   * @return False if there is no such action or another one already has the name.
   */
  auto rename_action(action_id action, std::string name) -> bool;

  /**
   * @brief Whether an action exists.
   *
   * @param action The action.
   *
   * @return True if it exists.
   */
  [[nodiscard]] auto has_action(action_id action) const -> bool;

  /**
   * @brief Looks up an action.
   *
   * @param action The action.
   *
   * @return The action, or a null observer.
   */
  [[nodiscard]] auto find(action_id action) -> memory::observer_ptr<input_action>;

  /**
   * @brief Looks up an action.
   *
   * @param action The action.
   *
   * @return The action, or a null observer.
   */
  [[nodiscard]] auto find(action_id action) const -> memory::observer_ptr<const input_action>;

  /**
   * @brief Every action, in the order they were added.
   *
   * @return The actions.
   */
  [[nodiscard]] auto actions() const noexcept -> const std::vector<input_action>&;

  /**
   * @brief Binds an event to an action.
   *
   * @param action The action.
   * @param event The event.
   *
   * @return False if there is no such action or the event is already bound to it.
   */
  auto add_event(action_id action, const input_event& event) -> bool;

  /**
   * @brief Unbinds an event from an action.
   *
   * @param action The action.
   * @param event The event.
   *
   * @return False if the event wasn't bound to it.
   */
  auto erase_event(action_id action, const input_event& event) -> bool;

  /**
   * @brief Unbinds every event from an action.
   *
   * @param action The action.
   *
   * @return False if there is no such action.
   */
  auto erase_events(action_id action) -> bool;

  /**
   * @brief Sets an action's deadzone.
   *
   * @param action The action.
   * @param deadzone The deadzone, clamped to 0 to 1.
   *
   * @return False if there is no such action.
   */
  auto set_deadzone(action_id action, std::float_t deadzone) -> bool;

  /**
   * @brief Replaces the events and deadzone of every action @p other has, and adds the ones it has that this map lacks.
   *
   * Actions only this map has keep their bindings, so a game update can add actions that an old overrides file doesn't know.
   *
   * @param other The overriding map.
   */
  auto merge(const input_map& other) -> void;

  auto operator==(const input_map& other) const -> bool = default;

private:

  std::vector<input_action> _actions;

}; // class input_map

} // namespace sbx::input

#endif // LIBSBX_INPUT_INPUT_MAP_HPP_
