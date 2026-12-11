// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_AGENT_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_AGENT_HPP_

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

  [[=reflection::skip]] nav_agent_state state{nav_agent_state::idle};
  [[=reflection::skip]] math::vector3 target{};
  [[=reflection::skip]] math::vector3 velocity{};
  [[=reflection::skip]] std::float_t target_replan_timer{0.0f};
  [[=reflection::skip]] std::float_t arrival_settle_timer{0.0f};

  [[=reflection::skip]] path_corridor corridor{};
  [[=reflection::skip]] local_boundary boundary{};
}; // struct nav_agent

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_AGENT_HPP_
