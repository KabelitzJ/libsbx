// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_PATH_CORRIDOR_HPP_
#define LIBSBX_PHYSICS_NAV_PATH_CORRIDOR_HPP_

#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/nav/navmesh_query.hpp>

namespace sbx::physics {

struct path_corridor {
  math::vector3 position{};
  math::vector3 target{};
  std::vector<poly_reference> path{};
}; // struct path_corridor

auto corridor_reset(path_corridor& corridor, poly_reference reference, const math::vector3& pos) -> void;

auto corridor_set_corridor(path_corridor& corridor, const math::vector3& target, std::span<const poly_reference> path) -> void;

[[nodiscard]] auto corridor_move_position(path_corridor& corridor, const navmesh& mesh, const math::vector3& new_pos, const nav_filter& filter = default_nav_filter()) -> math::vector3;

/**
 * @brief Slides the end of a corridor to a new goal without searching.
 *
 * The goal is walked to from the old end across the navmesh surface and the polygons crossed are added to the corridor.
 * If the walk crosses a polygon the corridor already has, the corridor is cut back to it, so a goal that turns around does not grow the path.
 *
 * @param corridor The corridor, which must not be empty.
 * @param mesh The navmesh.
 * @param goal A point on the navmesh. Clamp it first.
 * @param filter Which polygons the walk may enter.
 *
 * @return True if the corridor now ends at the goal. False if the goal could not be reached by walking, so the caller should search for a new path. The corridor is unchanged then.
 */
[[nodiscard]] auto corridor_move_target(path_corridor& corridor, const navmesh& mesh, const math::vector3& goal, const nav_filter& filter = default_nav_filter()) -> bool;

auto corridor_find_corners(const path_corridor& corridor, const navmesh& mesh, std::size_t max_corners, std::vector<straight_path_point>& corners) -> void;

auto optimize_path_visibility(path_corridor& corridor, const navmesh& mesh, const math::vector3& next, std::float_t path_optimization_range, const nav_filter& filter = default_nav_filter()) -> void;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_PATH_CORRIDOR_HPP_
