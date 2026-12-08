// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_INPUT_ACTION_TRACKER_HPP_
#define LIBSBX_INPUT_ACTION_TRACKER_HPP_

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>

#include <libsbx/math/vector2.hpp>

#include <libsbx/input/input_map.hpp>

namespace sbx::input {

/** @brief What one bound event reads this frame. */
struct event_sample {
  std::float_t strength{};
  bool is_tapped{};
}; // struct event_sample

/**
 * @brief Evaluates every action of an input_map once per frame and answers action queries.
 *
 * Edges are kept per frame and per fixed step: is_action_just_pressed is true on the frame of the press and, asked from inside a fixed step, on the first fixed step after it.
 * A press is never seen twice or missed, however frames and fixed steps interleave.
 */
class action_tracker {

public:

  /** @brief Reads one event; the bool is exact_match, which requires exactly the bound modifiers. */
  using sampler = std::function<event_sample(const input_event&, bool)>;

  /**
   * @brief Evaluates every action of @p map for a new frame.
   *
   * An action's raw strength is the strongest of its events, capped at 1.
   * It is pressed while the raw strength is above 0 and at least its deadzone.
   * A tap that went down and up within the frame reports both edges.
   *
   * @param map The actions.
   * @param sample Reads one event.
   */
  auto update(const input_map& map, const sampler& sample) -> void;

  /** @brief Marks the start of a fixed step; queries answer for it until end_fixed_steps. */
  auto begin_fixed_step() -> void;

  /** @brief Marks the end of the frame's fixed steps; queries answer for the frame again. */
  auto end_fixed_steps() -> void;

  /**
   * @brief Whether the action is held.
   *
   * @param action The action.
   * @param is_exact Whether a bound key or mouse button only matches with exactly its modifiers held.
   *
   * @return True while held; false for an unknown action.
   */
  [[nodiscard]] auto is_action_pressed(action_id action, bool is_exact = false) const -> bool;

  /**
   * @brief Whether the action went down this frame, or before this fixed step when asked from one.
   *
   * @param action The action.
   * @param is_exact Whether a bound key or mouse button only matches with exactly its modifiers held.
   *
   * @return True once per press.
   */
  [[nodiscard]] auto is_action_just_pressed(action_id action, bool is_exact = false) const -> bool;

  /**
   * @brief Whether the action went up this frame, or before this fixed step when asked from one.
   *
   * @param action The action.
   * @param is_exact Whether a bound key or mouse button only matches with exactly its modifiers held.
   *
   * @return True once per release.
   */
  [[nodiscard]] auto is_action_just_released(action_id action, bool is_exact = false) const -> bool;

  /**
   * @brief The action's strength past its deadzone, rescaled to 0 to 1.
   *
   * @param action The action.
   * @param is_exact Whether a bound key or mouse button only matches with exactly its modifiers held.
   *
   * @return The strength; 0 or 1 for keys and buttons.
   */
  [[nodiscard]] auto get_action_strength(action_id action, bool is_exact = false) const -> std::float_t;

  /**
   * @brief The action's strength with no deadzone.
   *
   * @param action The action.
   * @param is_exact Whether a bound key or mouse button only matches with exactly its modifiers held.
   *
   * @return The strength, 0 to 1.
   */
  [[nodiscard]] auto get_action_raw_strength(action_id action, bool is_exact = false) const -> std::float_t;

  /**
   * @brief The positive action's strength minus the negative one's.
   *
   * @param negative The action for -1.
   * @param positive The action for 1.
   *
   * @return The axis, -1 to 1.
   */
  [[nodiscard]] auto get_axis(action_id negative, action_id positive) const -> std::float_t;

  /**
   * @brief Four actions as a 2D direction with a circular deadzone and a length of at most 1.
   *
   * @param negative_x The action for -x.
   * @param positive_x The action for +x.
   * @param negative_y The action for -y.
   * @param positive_y The action for +y.
   * @param deadzone The deadzone; a negative value uses the average of the four actions' deadzones.
   *
   * @return The direction.
   */
  [[nodiscard]] auto get_vector(action_id negative_x, action_id positive_x, action_id negative_y, action_id positive_y, std::float_t deadzone = -1.0f) const -> math::vector2;

private:

  struct level {
    std::float_t raw_strength{};
    std::float_t strength{};
    bool is_pressed{};
    std::uint64_t pressed_frame{};
    std::uint64_t released_frame{};
    std::uint64_t pressed_step{};
    std::uint64_t released_step{};
  }; // struct level

  struct action_state {
    std::array<level, 2u> levels{};
    std::float_t deadzone{default_deadzone};
    std::uint64_t seen_frame{};
  }; // struct action_state

  [[nodiscard]] auto _level(action_id action, bool is_exact) const -> const level&;

  [[nodiscard]] auto _deadzone(action_id action) const -> std::float_t;

  std::unordered_map<std::uint64_t, action_state> _states;

  std::uint64_t _frame{0u};
  std::uint64_t _next_step{1u};
  std::uint64_t _current_step{0u};
  bool _is_in_fixed_step{false};

}; // class action_tracker

} // namespace sbx::input

#endif // LIBSBX_INPUT_ACTION_TRACKER_HPP_
