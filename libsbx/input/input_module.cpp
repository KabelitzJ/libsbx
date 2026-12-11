// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/input/input_module.hpp>

#include <algorithm>
#include <fstream>
#include <utility>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/overload.hpp>
#include <libsbx/utility/profiler.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/executable_directory.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/filesystem/packed_files.hpp>

#include <libsbx/platform/input.hpp>

namespace sbx::input {

inline constexpr auto modifier_mask = std::to_underlying(platform::input_mod::shift) | std::to_underlying(platform::input_mod::control) | std::to_underlying(platform::input_mod::alt) | std::to_underlying(platform::input_mod::super);

auto held_modifiers() -> std::int32_t {
  using platform::input;
  using platform::key;

  auto result = std::int32_t{0};

  if (input::is_key_down(key::left_shift) || input::is_key_down(key::right_shift)) {
    result |= std::to_underlying(platform::input_mod::shift);
  }

  if (input::is_key_down(key::left_control) || input::is_key_down(key::right_control)) {
    result |= std::to_underlying(platform::input_mod::control);
  }

  if (input::is_key_down(key::left_alt) || input::is_key_down(key::right_alt)) {
    result |= std::to_underlying(platform::input_mod::alt);
  }

  if (input::is_key_down(key::left_super) || input::is_key_down(key::right_super)) {
    result |= std::to_underlying(platform::input_mod::super);
  }

  return result;
}

// The modifier a modifier key holds itself, so a binding to Shift alone still matches exactly while Shift is down.
auto own_modifier(platform::key key) -> std::int32_t {
  switch (key) {
    case platform::key::left_shift:
    case platform::key::right_shift: return std::to_underlying(platform::input_mod::shift);
    case platform::key::left_control:
    case platform::key::right_control: return std::to_underlying(platform::input_mod::control);
    case platform::key::left_alt:
    case platform::key::right_alt: return std::to_underlying(platform::input_mod::alt);
    case platform::key::left_super:
    case platform::key::right_super: return std::to_underlying(platform::input_mod::super);
    default: return 0;
  }
}

auto modifiers_match(platform::input_mod bound, std::int32_t own, bool is_exact) -> bool {
  const auto held = held_modifiers() & ~own;
  const auto required = std::to_underlying(bound) & modifier_mask;

  return is_exact ? held == required : (held & required) == required;
}

auto digital(bool is_down, bool is_tapped) -> event_sample {
  return event_sample{is_down ? 1.0f : 0.0f, is_tapped};
}

auto sample_gamepads(std::int32_t device, const auto& read) -> event_sample {
  if (device != any_device) {
    return read(device);
  }

  auto result = event_sample{};

  for (auto index = std::int32_t{0}; index < platform::input::gamepad_count; ++index) {
    const auto sample = read(index);

    result.strength = std::max(result.strength, sample.strength);
    result.is_tapped = result.is_tapped || sample.is_tapped;
  }

  return result;
}

auto sample_event(const input_event& event, bool is_exact) -> event_sample {
  using platform::input;

  return std::visit(utility::overload(
    [&](const key_event& key) {
      if (!modifiers_match(key.modifiers, own_modifier(key.key), is_exact)) {
        return event_sample{};
      }

      return digital(input::is_key_down(key.key), input::is_key_pressed(key.key));
    },
    [&](const mouse_button_event& button) {
      if (!modifiers_match(button.modifiers, 0, is_exact)) {
        return event_sample{};
      }

      return digital(input::is_mouse_button_down(button.button), input::is_mouse_button_pressed(button.button));
    },
    [&](const mouse_wheel_event& wheel) {
      if (!modifiers_match(wheel.modifiers, 0, is_exact)) {
        return event_sample{};
      }

      const auto scroll = input::scroll_delta();

      switch (wheel.direction) {
        case mouse_wheel::up: return digital(scroll.y() > 0.0f, scroll.y() > 0.0f);
        case mouse_wheel::down: return digital(scroll.y() < 0.0f, scroll.y() < 0.0f);
        case mouse_wheel::left: return digital(scroll.x() < 0.0f, scroll.x() < 0.0f);
        case mouse_wheel::right: return digital(scroll.x() > 0.0f, scroll.x() > 0.0f);
      }

      return event_sample{};
    },
    [&](const gamepad_button_event& button) {
      return sample_gamepads(button.device, [&](std::int32_t device) {
        return digital(input::is_gamepad_button_down(device, button.button), input::is_gamepad_button_pressed(device, button.button));
      });
    },
    [&](const gamepad_axis_event& axis) {
      return sample_gamepads(axis.device, [&](std::int32_t device) {
        return event_sample{std::max(input::gamepad_axis(device, axis.axis) * axis.direction, 0.0f), false};
      });
    }
  ), event);
}

input_module::input_module() {
  load_from_project_settings();
  _load_gamepad_mappings();
}

auto input_module::pre_update() -> void {
  SBX_PROFILE_SCOPE("input_module::pre_update");

  if (core::engine::has_project() && core::engine::project().input_map_revision() != _project_revision) {
    load_from_project_settings();
  }

  _find_pressed_event();

  _tracker.update(_map, [this](const input_event& event, bool is_exact) {
    const auto is_mouse_event = std::holds_alternative<mouse_button_event>(event) || std::holds_alternative<mouse_wheel_event>(event);
    const auto is_blocked = !_is_game_input_enabled || (_is_keyboard_captured && std::holds_alternative<key_event>(event)) || (_is_mouse_captured && is_mouse_event);

    return is_blocked ? event_sample{} : sample_event(event, is_exact);
  });
}

auto input_module::fixed_update() -> void {
  _tracker.begin_fixed_step();
}

auto input_module::late_update() -> void {
  _tracker.end_fixed_steps();
}

auto input_module::actions() const noexcept -> const action_tracker& {
  return _tracker;
}

auto input_module::pressed_event() const -> const std::optional<input_event>& {
  return _pressed_event;
}

auto input_module::map() -> input_map& {
  return _map;
}

auto input_module::load_from_project_settings() -> void {
  if (!core::engine::has_project()) {
    _map = input_map::defaults();

    return;
  }

  const auto& project = core::engine::project();

  _map = project.input_map();
  _project_revision = project.input_map_revision();
}

auto input_module::save_overrides() const -> bool {
  const auto path = _overrides_path();

  try {
    std::filesystem::create_directories(path.parent_path());

    auto emitter = YAML::Emitter{};

    _map.write(emitter);

    auto stream = std::ofstream{path};

    stream << emitter.c_str() << '\n';

    return static_cast<bool>(stream);
  } catch (const std::exception& exception) {
    utility::logger<"input">::error("Could not save input overrides to '{}': {}", path.string(), exception.what());

    return false;
  }
}

auto input_module::load_overrides() -> bool {
  const auto path = _overrides_path();

  if (!std::filesystem::exists(path)) {
    return false;
  }

  try {
    _map.merge(input_map::read(YAML::LoadFile(path.string())));

    return true;
  } catch (const std::exception& exception) {
    utility::logger<"input">::error("Could not load input overrides from '{}': {}", path.string(), exception.what());

    return false;
  }
}

auto input_module::set_game_input_enabled(bool is_enabled) noexcept -> void {
  _is_game_input_enabled = is_enabled;
}

auto input_module::is_game_input_enabled() const noexcept -> bool {
  return _is_game_input_enabled;
}

auto input_module::set_keyboard_captured(bool is_captured) noexcept -> void {
  _is_keyboard_captured = is_captured;
}

auto input_module::is_keyboard_captured() const noexcept -> bool {
  return _is_keyboard_captured;
}

auto input_module::set_mouse_captured(bool is_captured) noexcept -> void {
  _is_mouse_captured = is_captured;
}

auto input_module::is_mouse_captured() const noexcept -> bool {
  return _is_mouse_captured;
}

auto input_module::_find_pressed_event() -> void {
  using platform::input;

  _pressed_event.reset();

  const auto found = [this](const input_event& event) {
    if (!_pressed_event) {
      _pressed_event = event;
    }
  };

  const auto held = held_modifiers();

  for (const auto value : reflection::enum_values<platform::key>()) {
    if (value == platform::key::unknown || !input::is_key_pressed(value)) {
      continue;
    }

    // A modifier only binds on its own if it's released before any other input, so Ctrl can be held for Ctrl+G.
    if (own_modifier(value) != 0) {
      _lone_modifier = value;
    } else {
      found(key_event{value, static_cast<platform::input_mod>(held)});
    }
  }

  for (const auto value : reflection::enum_values<platform::mouse_button>()) {
    if (input::is_mouse_button_pressed(value)) {
      found(mouse_button_event{value, static_cast<platform::input_mod>(held)});
    }
  }

  const auto scroll = input::scroll_delta();

  if (scroll.y() != 0.0f) {
    found(mouse_wheel_event{scroll.y() > 0.0f ? mouse_wheel::up : mouse_wheel::down, static_cast<platform::input_mod>(held)});
  } else if (scroll.x() != 0.0f) {
    found(mouse_wheel_event{scroll.x() > 0.0f ? mouse_wheel::right : mouse_wheel::left, static_cast<platform::input_mod>(held)});
  }

  for (auto device = std::int32_t{0}; device < input::gamepad_count; ++device) {
    for (const auto button : reflection::enum_values<platform::gamepad_button>()) {
      if (input::is_gamepad_button_pressed(device, button)) {
        found(gamepad_button_event{device, button});
      }
    }

    auto& previous = _previous_axes[static_cast<std::size_t>(device)];

    for (const auto axis : reflection::enum_values<platform::gamepad_axis>()) {
      const auto value = input::gamepad_axis(device, axis);
      const auto index = static_cast<std::size_t>(axis);

      if (std::abs(value) > 0.5f && std::abs(previous[index]) <= 0.5f) {
        found(gamepad_axis_event{device, axis, value < 0.0f ? -1.0f : 1.0f});
      }

      previous[index] = value;
    }
  }

  if (_pressed_event) {
    _lone_modifier.reset();
  } else if (_lone_modifier && input::is_key_released(*_lone_modifier)) {
    found(key_event{*_lone_modifier, static_cast<platform::input_mod>(held & ~own_modifier(*_lone_modifier))});
    _lone_modifier.reset();
  }
}

auto input_module::_overrides_path() -> std::filesystem::path {
  return core::engine::persistent_data_directory() / overrides_file_name;
}

auto input_module::_load_gamepad_mappings() -> void {
  if (!core::engine::has_project()) {
    return;
  }

  const auto& packaged = core::packaged_data_directory();
  const auto streaming_assets = packaged ? *packaged / "content" / "StreamingAssets" : core::engine::project().assets_directory() / "StreamingAssets";
  const auto mappings = filesystem::read_file(streaming_assets / gamepad_mappings_file_name);

  if (!mappings) {
    return;
  }

  if (!platform::input::add_gamepad_mappings(*mappings)) {
    utility::logger<"input">::warn("Some lines of {} could not be parsed", gamepad_mappings_file_name);
  }
}

} // namespace sbx::input
