// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_AGENT_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_AGENT_HPP_

#include <algorithm>
#include <cstdint>

#include <libsbx/math/vector3.hpp>

#include <libsbx/reflection/annotations.hpp>

#include <libsbx/physics/nav/local_boundary.hpp>
#include <libsbx/physics/nav/path_corridor.hpp>

namespace sbx::physics {

enum class nav_agent_state : std::uint8_t {
  idle,
  moving,
  target_unreachable
}; // enum class nav_agent_state

struct nav_agent {
  std::float_t radius{0.3f};
  std::float_t height{1.8f};
  std::float_t base_offset{height * 0.5f};
  std::float_t max_acceleration{8.0f};
  std::float_t max_speed{3.5f};
  std::float_t collision_query_range{6.0f};
  std::float_t path_optimization_range{15.0f};
  std::float_t separation_weight{2.0f};
  bool obstacle_avoidance_enabled{true};
  bool separation_enabled{true};
  bool update_rotation{true};

  /** @brief Which agent profile, and so which navmesh, the agent plans on. 0 is the first profile. An id without a baked profile leaves the agent idle and logs a warning. */
  std::int32_t profile{0};

  /** @brief Largest heading change in degrees per second, 0 for no limit. Vehicles set this so they cannot turn on the spot at speed. */
  std::float_t max_turn_rate{0.0f};

  /** @brief Tightest turn in meters the agent can drive at speed, 0 for no limit. The heading can change by at most speed divided by this per second, on top of max_turn_rate, so a wheeled vehicle swings wide when it is fast and tighter when it is slow. */
  std::float_t min_turn_radius{0.0f};

  /** @brief Distance in meters before a path corner at which the agent starts rounding it, 0 to steer straight at corners. */
  std::float_t corner_smoothing{0.0f};

  /** @brief Agents with the same nonzero group never push each other apart, which lets a squad stand close together. 0 means no group. */
  std::int32_t group{0};

  /**
   * @brief How strongly the agent stays with the rest of its group, 0 to 1, 0 for none.
   *
   * It only has an effect for a nonzero group.
   * An agent that is farther than cohesion_radius ahead of the center of its moving group slows down by up to this fraction of its speed, so the group does not stretch out.
   * It does not choose the route: send a group along one route with crowd::request_group_move().
   */
  std::float_t cohesion{0.0f};

  /** @brief Distance in meters from the center of the group up to which cohesion has no effect. */
  std::float_t cohesion_radius{6.0f};

  /** @brief An agent is only pushed aside by agents of equal or higher priority, and pushes lower ones out of its way. */
  std::int32_t priority{0};

  /** @brief Upper bound on the speed in meters per second, 0 or less for none. A caller may change it every frame, for example to keep a group together at its slowest member's pace. */
  std::float_t speed_cap{0.0f};

  /** @brief Whether the agent follows follow_goal, which the caller sets every frame, instead of a one time target. */
  bool following{false};

  /** @brief World position the agent follows while following is set. It is clamped to the navmesh. A new path is searched only when the goal can not be reached by sliding the end of the current one. */
  [[=reflection::skip]] math::vector3 follow_goal{};

  /** @brief Which crowd filter the agent plans with, 0 to crowd::filter_count - 1. A larger value is treated as 0. */
  std::int32_t filter_index{0};

  [[=reflection::skip]] std::int32_t corridor_profile{-1};
  [[=reflection::skip]] poly_reference follow_poly{null_poly_reference};
  [[=reflection::skip]] math::vector3 last_push{};
  [[=reflection::skip]] std::int32_t push_ticks{0};
  [[=reflection::skip]] std::int32_t frame_index{-1};
  [[=reflection::skip]] nav_agent_state state{nav_agent_state::idle};
  [[=reflection::skip]] math::vector3 target{};
  [[=reflection::skip]] math::vector3 velocity{};
  [[=reflection::skip]] std::float_t target_replan_timer{0.0f};
  [[=reflection::skip]] std::float_t arrival_settle_timer{0.0f};

  [[=reflection::skip]] path_corridor corridor{};
  [[=reflection::skip]] local_boundary boundary{};
}; // struct nav_agent

/** @brief The speed limit of an agent this frame: its max_speed, lowered by speed_cap when that is set. */
[[nodiscard]] inline auto effective_max_speed(const nav_agent& agent) noexcept -> std::float_t {
  return agent.speed_cap > 0.0f ? std::min(agent.max_speed, agent.speed_cap) : agent.max_speed;
}

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_AGENT_HPP_
