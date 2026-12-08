// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/input/action_tracker.hpp>

#include <algorithm>

namespace sbx::input {

auto action_tracker::update(const input_map& map, const sampler& sample) -> void {
  ++_frame;

  for (const auto& action : map.actions()) {
    auto& state = _states[action.hash];

    state.deadzone = action.deadzone;
    state.seen_frame = _frame;

    for (auto exactness = std::size_t{0u}; exactness < state.levels.size(); ++exactness) {
      auto& level = state.levels[exactness];

      auto raw_strength = std::float_t{0.0f};
      auto is_tapped = false;

      for (const auto& event : action.events) {
        const auto result = sample(event, exactness == 1u);

        raw_strength = std::max(raw_strength, result.strength);
        is_tapped = is_tapped || result.is_tapped;
      }

      raw_strength = std::min(raw_strength, 1.0f);

      const auto was_pressed = level.is_pressed;
      const auto is_pressed = raw_strength > 0.0f && raw_strength >= action.deadzone;

      const auto mark_pressed = [&] {
        level.pressed_frame = _frame;
        level.pressed_step = _next_step;
      };

      const auto mark_released = [&] {
        level.released_frame = _frame;
        level.released_step = _next_step;
      };

      if (is_pressed && !was_pressed) {
        mark_pressed();
      } else if (!is_pressed && was_pressed) {
        mark_released();
      } else if (!is_pressed && is_tapped) {
        mark_pressed();
        mark_released();
      }

      level.is_pressed = is_pressed;
      level.raw_strength = raw_strength;

      if (!is_pressed) {
        level.strength = 0.0f;
      } else if (action.deadzone >= 1.0f) {
        level.strength = 1.0f;
      } else {
        level.strength = std::clamp((raw_strength - action.deadzone) / (1.0f - action.deadzone), 0.0f, 1.0f);
      }
    }
  }

  std::erase_if(_states, [this](const auto& entry) { return entry.second.seen_frame != _frame; });
}

auto action_tracker::begin_fixed_step() -> void {
  _current_step = _next_step++;
  _is_in_fixed_step = true;
}

auto action_tracker::end_fixed_steps() -> void {
  _is_in_fixed_step = false;
}

auto action_tracker::is_action_pressed(action_id action, bool is_exact) const -> bool {
  return _level(action, is_exact).is_pressed;
}

auto action_tracker::is_action_just_pressed(action_id action, bool is_exact) const -> bool {
  const auto& level = _level(action, is_exact);

  return _is_in_fixed_step ? level.pressed_step == _current_step : level.pressed_frame == _frame;
}

auto action_tracker::is_action_just_released(action_id action, bool is_exact) const -> bool {
  const auto& level = _level(action, is_exact);

  return _is_in_fixed_step ? level.released_step == _current_step : level.released_frame == _frame;
}

auto action_tracker::get_action_strength(action_id action, bool is_exact) const -> std::float_t {
  return _level(action, is_exact).strength;
}

auto action_tracker::get_action_raw_strength(action_id action, bool is_exact) const -> std::float_t {
  return _level(action, is_exact).raw_strength;
}

auto action_tracker::get_axis(action_id negative, action_id positive) const -> std::float_t {
  return get_action_strength(positive) - get_action_strength(negative);
}

auto action_tracker::get_vector(action_id negative_x, action_id positive_x, action_id negative_y, action_id positive_y, std::float_t deadzone) const -> math::vector2 {
  const auto vector = math::vector2{
    get_action_raw_strength(positive_x) - get_action_raw_strength(negative_x),
    get_action_raw_strength(positive_y) - get_action_raw_strength(negative_y)
  };

  if (deadzone < 0.0f) {
    deadzone = 0.25f * (_deadzone(negative_x) + _deadzone(positive_x) + _deadzone(negative_y) + _deadzone(positive_y));
  }

  const auto length = std::sqrt(vector.x() * vector.x() + vector.y() * vector.y());

  if (length <= deadzone) {
    return math::vector2{};
  }

  if (length > 1.0f) {
    return vector / length;
  }

  return vector * (((length - deadzone) / (1.0f - deadzone)) / length);
}

auto action_tracker::_level(action_id action, bool is_exact) const -> const level& {
  static const auto unknown = level{};

  const auto entry = _states.find(action.hash);

  return entry != _states.end() ? entry->second.levels[is_exact ? 1u : 0u] : unknown;
}

auto action_tracker::_deadzone(action_id action) const -> std::float_t {
  const auto entry = _states.find(action.hash);

  return entry != _states.end() ? entry->second.deadzone : default_deadzone;
}

} // namespace sbx::input
