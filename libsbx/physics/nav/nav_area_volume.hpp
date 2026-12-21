// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_AREA_VOLUME_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_AREA_VOLUME_HPP_

#include <cstdint>

#include <libsbx/math/vector3.hpp>

#include <libsbx/reflection/annotations.hpp>

namespace sbx::physics {

/** @brief The shapes of a nav_area_volume. */
enum class [[=reflection::named]] nav_volume_shape : std::uint8_t {
  box,
  cylinder
}; // enum class nav_volume_shape

/**
 * @brief Sets the navigation area of the walkable surface inside a box or cylinder, whatever collider it is made of.
 *
 * The volume is placed by the transform of its node, so it can be moved, rotated around the up axis and scaled like any other node.
 * It applies after the areas of colliders and never makes an unwalkable place walkable, so a blocked volume cuts a hole and any other area repaints the ground under it.
 * Where volumes overlap the higher priority wins, and volumes of equal priority apply in an unspecified order.
 * Volumes take effect at the next navmesh bake.
 */
struct nav_area_volume {
  nav_volume_shape shape{nav_volume_shape::box};

  /** @brief Box: full size along each local axis. Cylinder: x is the diameter and y the height, z is unused. In meters before the node's scale. */
  math::vector3 size{2.0f, 2.0f, 2.0f};

  /** @brief The area id, 0 (blocked) to 63. The game decides what an id other than 0 and 63 means. */
  std::int32_t area{1};

  /** @brief Higher values apply later and so win where volumes overlap. */
  std::int32_t priority{0};
}; // struct nav_area_volume

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_AREA_VOLUME_HPP_
