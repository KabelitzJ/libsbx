// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_GEOMETRY_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_GEOMETRY_HPP_

#include <cstdint>
#include <memory_resource>
#include <vector>

#include <libsbx/math/vector3.hpp>

namespace sbx::physics {

/** @brief The walkable triangles a navmesh was baked from, kept so that tiles can be baked again. */
struct nav_geometry {
  std::pmr::vector<math::vector3> vertices{};
  std::pmr::vector<std::uint32_t> indices{};

  /** @brief Per triangle area, see no_area_override. */
  std::pmr::vector<std::uint8_t> areas{};

  [[nodiscard]] auto empty() const noexcept -> bool {
    return indices.size() < 3u;
  }
}; // struct nav_geometry

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_GEOMETRY_HPP_
