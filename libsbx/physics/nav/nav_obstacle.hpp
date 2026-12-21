// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_OBSTACLE_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_OBSTACLE_HPP_

#include <cmath>
#include <cstdint>

#include <libsbx/math/vector3.hpp>

namespace sbx::physics {

/** @brief The shapes a runtime navmesh obstacle can have. */
enum class nav_obstacle_shape : std::uint8_t {
  cylinder,
  box
}; // enum class nav_obstacle_shape

/**
 * @brief A solid object that blocks every agent profile after it is added to the navmesh at runtime.
 *
 * The obstacle carves the walkable surface under it before agents are kept away from walls, so each profile keeps its own clearance around it.
 */
struct nav_obstacle {
  nav_obstacle_shape shape{nav_obstacle_shape::cylinder};

  /** @brief World position of the middle of the obstacle in meters. */
  math::vector3 center{};

  /** @brief Cylinder: x is the radius and y the half height, z is unused. Box: half size along each local axis. All in meters. */
  math::vector3 half_extents{0.5f, 0.5f, 0.5f};

  /** @brief Rotation of a box around the up axis in radians, positive turning x toward -z. Unused by cylinders. */
  std::float_t yaw{0.0f};
}; // struct nav_obstacle

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_OBSTACLE_HPP_
