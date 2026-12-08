// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/input/input_map.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <utility>

#include <fmt/format.h>

#include <libsbx/utility/overload.hpp>
#include <libsbx/utility/title_case.hpp>

#include <libsbx/platform/input.hpp>

namespace sbx::input {

struct modifier_name {
  platform::input_mod modifier;
  std::string_view name;
  std::string_view label;
}; // struct modifier_name

inline constexpr auto modifier_names = std::array<modifier_name, 4u>{
  modifier_name{platform::input_mod::control, "control", "Ctrl"},
  modifier_name{platform::input_mod::shift, "shift", "Shift"},
  modifier_name{platform::input_mod::alt, "alt", "Alt"},
  modifier_name{platform::input_mod::super, "super", "Super"}
};

auto has_modifier(platform::input_mod modifiers, platform::input_mod modifier) -> bool {
  return (std::to_underlying(modifiers) & std::to_underlying(modifier)) != 0;
}

auto modifiers_prefix(platform::input_mod modifiers) -> std::string {
  auto result = std::string{};

  for (const auto& entry : modifier_names) {
    if (has_modifier(modifiers, entry.modifier)) {
      result += entry.label;
      result += '+';
    }
  }

  return result;
}

auto device_suffix(std::int32_t device) -> std::string {
  return device == any_device ? std::string{} : fmt::format(" (Device {})", device);
}

auto to_display_string(const input_event& event) -> std::string {
  return std::visit(utility::overload(
    [](const key_event& key) {
      return modifiers_prefix(key.modifiers) + platform::input::key_label(key.key);
    },
    [](const mouse_button_event& button) {
      switch (button.button) {
        case platform::mouse_button::left: return modifiers_prefix(button.modifiers) + "Left Mouse Button";
        case platform::mouse_button::right: return modifiers_prefix(button.modifiers) + "Right Mouse Button";
        case platform::mouse_button::middle: return modifiers_prefix(button.modifiers) + "Middle Mouse Button";
        default: return fmt::format("{}Mouse Button {}", modifiers_prefix(button.modifiers), std::to_underlying(button.button) + 1);
      }
    },
    [](const mouse_wheel_event& wheel) {
      return modifiers_prefix(wheel.modifiers) + "Mouse Wheel " + utility::title_case(reflection::to_string(wheel.direction));
    },
    [](const gamepad_button_event& button) {
      return "Gamepad " + utility::title_case(reflection::to_string(button.button)) + device_suffix(button.device);
    },
    [](const gamepad_axis_event& axis) {
      switch (axis.axis) {
        case platform::gamepad_axis::trigger_left: return "Gamepad Left Trigger" + device_suffix(axis.device);
        case platform::gamepad_axis::trigger_right: return "Gamepad Right Trigger" + device_suffix(axis.device);
        default: break;
      }

      const auto name = reflection::to_string(axis.axis);
      const auto stick = name.starts_with("left") ? std::string_view{"Left Stick"} : std::string_view{"Right Stick"};
      const auto component = name.ends_with("_x") ? 'X' : 'Y';

      return fmt::format("Gamepad {} {}{}{}", stick, component, axis.direction < 0.0f ? '-' : '+', device_suffix(axis.device));
    }
  ), event);
}

auto read_modifiers(const YAML::Node& node) -> platform::input_mod {
  auto result = std::int32_t{0};

  if (!node) {
    return platform::input_mod{};
  }

  for (const auto& entry : node) {
    const auto name = entry.as<std::string>();

    for (const auto& modifier : modifier_names) {
      if (modifier.name == name) {
        result |= std::to_underlying(modifier.modifier);
      }
    }
  }

  return static_cast<platform::input_mod>(result);
}

auto write_modifiers(YAML::Emitter& emitter, platform::input_mod modifiers) -> void {
  if (std::to_underlying(modifiers) == 0) {
    return;
  }

  emitter << YAML::Key << "modifiers" << YAML::Value << YAML::Flow << YAML::BeginSeq;

  for (const auto& modifier : modifier_names) {
    if (has_modifier(modifiers, modifier.modifier)) {
      emitter << std::string{modifier.name};
    }
  }

  emitter << YAML::EndSeq;
}

template<reflection::named_enum Enum>
auto read_enum(const YAML::Node& node) -> std::optional<Enum> {
  return reflection::from_string<Enum>(node.as<std::string>());
}

auto read_event(const YAML::Node& node) -> std::optional<input_event> {
  const auto device = node["device"].as<std::int32_t>(any_device);

  if (const auto key = node["key"]) {
    if (const auto value = read_enum<platform::key>(key)) {
      return key_event{*value, read_modifiers(node["modifiers"])};
    }
  } else if (const auto button = node["mouse_button"]) {
    if (const auto value = read_enum<platform::mouse_button>(button)) {
      return mouse_button_event{*value, read_modifiers(node["modifiers"])};
    }
  } else if (const auto wheel = node["mouse_wheel"]) {
    if (const auto value = read_enum<mouse_wheel>(wheel)) {
      return mouse_wheel_event{*value, read_modifiers(node["modifiers"])};
    }
  } else if (const auto gamepad_button = node["gamepad_button"]) {
    if (const auto value = read_enum<platform::gamepad_button>(gamepad_button)) {
      return input::gamepad_button_event{device, *value};
    }
  } else if (const auto gamepad_axis = node["gamepad_axis"]) {
    if (const auto value = read_enum<platform::gamepad_axis>(gamepad_axis)) {
      return input::gamepad_axis_event{device, *value, node["direction"].as<std::float_t>(1.0f) < 0.0f ? -1.0f : 1.0f};
    }
  }

  return std::nullopt;
}

auto write_device(YAML::Emitter& emitter, std::int32_t device) -> void {
  if (device != any_device) {
    emitter << YAML::Key << "device" << YAML::Value << device;
  }
}

auto write_event(YAML::Emitter& emitter, const input_event& event) -> void {
  emitter << YAML::BeginMap;

  std::visit(utility::overload(
    [&](const key_event& key) {
      emitter << YAML::Key << "key" << YAML::Value << std::string{reflection::to_string(key.key)};
      write_modifiers(emitter, key.modifiers);
    },
    [&](const mouse_button_event& button) {
      emitter << YAML::Key << "mouse_button" << YAML::Value << std::string{reflection::to_string(button.button)};
      write_modifiers(emitter, button.modifiers);
    },
    [&](const mouse_wheel_event& wheel) {
      emitter << YAML::Key << "mouse_wheel" << YAML::Value << std::string{reflection::to_string(wheel.direction)};
      write_modifiers(emitter, wheel.modifiers);
    },
    [&](const gamepad_button_event& button) {
      emitter << YAML::Key << "gamepad_button" << YAML::Value << std::string{reflection::to_string(button.button)};
      write_device(emitter, button.device);
    },
    [&](const gamepad_axis_event& axis) {
      emitter << YAML::Key << "gamepad_axis" << YAML::Value << std::string{reflection::to_string(axis.axis)};
      emitter << YAML::Key << "direction" << YAML::Value << (axis.direction < 0.0f ? -1 : 1);
      write_device(emitter, axis.device);
    }
  ), event);

  emitter << YAML::EndMap;
}

auto input_map::defaults() -> input_map {
  using platform::key;
  using platform::gamepad_button;
  using platform::gamepad_axis;

  constexpr auto ui_deadzone = std::float_t{0.5f};

  auto result = input_map{};

  const auto add = [&](std::string name, std::initializer_list<input_event> events) {
    result.add_action(name, ui_deadzone);

    for (const auto& event : events) {
      result.add_event(name, event);
    }
  };

  add("ui_accept", {key_event{key::enter}, key_event{key::kp_enter}, key_event{key::space}, input::gamepad_button_event{any_device, gamepad_button::a}});
  add("ui_select", {key_event{key::space}, input::gamepad_button_event{any_device, gamepad_button::y}});
  add("ui_cancel", {key_event{key::escape}, input::gamepad_button_event{any_device, gamepad_button::b}});
  add("ui_focus_next", {key_event{key::tab}});
  add("ui_focus_prev", {key_event{key::tab, platform::input_mod::shift}});
  add("ui_left", {key_event{key::left}, input::gamepad_button_event{any_device, gamepad_button::dpad_left}, input::gamepad_axis_event{any_device, gamepad_axis::left_x, -1.0f}});
  add("ui_right", {key_event{key::right}, input::gamepad_button_event{any_device, gamepad_button::dpad_right}, input::gamepad_axis_event{any_device, gamepad_axis::left_x, 1.0f}});
  add("ui_up", {key_event{key::up}, input::gamepad_button_event{any_device, gamepad_button::dpad_up}, input::gamepad_axis_event{any_device, gamepad_axis::left_y, -1.0f}});
  add("ui_down", {key_event{key::down}, input::gamepad_button_event{any_device, gamepad_button::dpad_down}, input::gamepad_axis_event{any_device, gamepad_axis::left_y, 1.0f}});
  add("ui_page_up", {key_event{key::page_up}});
  add("ui_page_down", {key_event{key::page_down}});
  add("ui_home", {key_event{key::home}});
  add("ui_end", {key_event{key::end}});

  return result;
}

auto input_map::read(const YAML::Node& node) -> input_map {
  auto result = input_map{};

  for (const auto& action_node : node["actions"]) {
    const auto name = action_node["name"].as<std::string>();

    if (!result.add_action(name, action_node["deadzone"].as<std::float_t>(default_deadzone))) {
      continue;
    }

    for (const auto& event_node : action_node["events"]) {
      if (const auto event = read_event(event_node)) {
        result.add_event(name, *event);
      }
    }
  }

  return result;
}

auto input_map::write(YAML::Emitter& emitter) const -> void {
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "actions" << YAML::Value << YAML::BeginSeq;

  for (const auto& action : _actions) {
    emitter << YAML::BeginMap;
    emitter << YAML::Key << "name" << YAML::Value << action.name;
    emitter << YAML::Key << "deadzone" << YAML::Value << action.deadzone;
    emitter << YAML::Key << "events" << YAML::Value << YAML::BeginSeq;

    for (const auto& event : action.events) {
      write_event(emitter, event);
    }

    emitter << YAML::EndSeq;
    emitter << YAML::EndMap;
  }

  emitter << YAML::EndSeq;
  emitter << YAML::EndMap;
}

auto input_map::add_action(std::string name, std::float_t deadzone) -> bool {
  if (has_action(name)) {
    return false;
  }

  const auto hash = action_hash(name);

  _actions.push_back(input_action{std::move(name), hash, std::clamp(deadzone, 0.0f, 1.0f), {}});

  return true;
}

auto input_map::erase_action(action_id action) -> bool {
  return std::erase_if(_actions, [&](const input_action& entry) { return entry.hash == action.hash; }) > 0u;
}

auto input_map::rename_action(action_id action, std::string name) -> bool {
  auto entry = find(action);

  if (!entry || has_action(name)) {
    return false;
  }

  entry->hash = action_hash(name);
  entry->name = std::move(name);

  return true;
}

auto input_map::has_action(action_id action) const -> bool {
  return find(action) != nullptr;
}

auto input_map::find(action_id action) -> memory::observer_ptr<input_action> {
  const auto entry = std::ranges::find(_actions, action.hash, &input_action::hash);

  return entry != _actions.end() ? memory::make_observer(*entry) : memory::observer_ptr<input_action>{};
}

auto input_map::find(action_id action) const -> memory::observer_ptr<const input_action> {
  const auto entry = std::ranges::find(_actions, action.hash, &input_action::hash);

  return entry != _actions.end() ? memory::make_observer(*entry) : memory::observer_ptr<const input_action>{};
}

auto input_map::actions() const noexcept -> const std::vector<input_action>& {
  return _actions;
}

auto input_map::add_event(action_id action, const input_event& event) -> bool {
  auto entry = find(action);

  if (!entry || std::ranges::contains(entry->events, event)) {
    return false;
  }

  entry->events.push_back(event);

  return true;
}

auto input_map::erase_event(action_id action, const input_event& event) -> bool {
  auto entry = find(action);

  return entry && std::erase(entry->events, event) > 0u;
}

auto input_map::erase_events(action_id action) -> bool {
  auto entry = find(action);

  if (!entry) {
    return false;
  }

  entry->events.clear();

  return true;
}

auto input_map::set_deadzone(action_id action, std::float_t deadzone) -> bool {
  auto entry = find(action);

  if (!entry) {
    return false;
  }

  entry->deadzone = std::clamp(deadzone, 0.0f, 1.0f);

  return true;
}

auto input_map::merge(const input_map& other) -> void {
  for (const auto& action : other._actions) {
    if (auto entry = find(action_id::from_hash(action.hash))) {
      entry->deadzone = action.deadzone;
      entry->events = action.events;
    } else {
      _actions.push_back(action);
    }
  }
}

} // namespace sbx::input
