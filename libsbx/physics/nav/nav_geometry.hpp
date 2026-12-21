// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_GEOMETRY_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_GEOMETRY_HPP_

#include <cmath>
#include <cstdint>
#include <memory_resource>
#include <vector>

#include <libsbx/math/vector3.hpp>

namespace sbx::physics {

/**
 * @brief A world space box or cylinder that sets the area of the walkable surface inside it, kept as plain 32 bit fields so it can be stored in a file as it is.
 *
 * Regions are kept sorted by priority, lowest first, so that a higher priority region overwrites a lower one where they overlap.
 */
struct nav_area_region {
  /** @brief World position of the middle of the region in meters. */
  std::float_t center_x{0.0f};
  std::float_t center_y{0.0f};
  std::float_t center_z{0.0f};

  /** @brief Box: half size along each local axis. Cylinder: x is the radius and y the half height, z is unused. All in meters. */
  std::float_t half_x{0.5f};
  std::float_t half_y{0.5f};
  std::float_t half_z{0.5f};

  /** @brief Rotation of a box around the up axis in radians, positive turning x toward -z. Unused by cylinders. */
  std::float_t yaw{0.0f};

  /** @brief 0 for a box, 1 for a cylinder. */
  std::uint32_t shape{0u};

  /** @brief The area id, 0 (blocked) to 63. */
  std::uint32_t area{0u};

  /** @brief Higher values are applied later and so win where regions overlap. */
  std::int32_t priority{0};
}; // struct nav_area_region

/** @brief The walkable triangles a navmesh was baked from, kept so that tiles can be baked again. */
struct nav_geometry {
  std::pmr::vector<math::vector3> vertices{};
  std::pmr::vector<std::uint32_t> indices{};

  /** @brief Per triangle area, see no_area_override. */
  std::pmr::vector<std::uint8_t> areas{};

  /** @brief The area regions that were in the scene, sorted by priority, lowest first. */
  std::pmr::vector<nav_area_region> regions{};

  [[nodiscard]] auto empty() const noexcept -> bool {
    return indices.size() < 3u;
  }
}; // struct nav_geometry

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_GEOMETRY_HPP_
