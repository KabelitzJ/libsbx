// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAVMESH_QUERY_HPP_
#define LIBSBX_PHYSICS_NAV_NAVMESH_QUERY_HPP_

#include <cstddef>
#include <span>
#include <vector>

#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/nav/nav_filter.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

struct path_result {
  std::vector<poly_reference> polys{};
  bool success{false};
}; // struct path_result

/**
 * @brief Finds a path of polygons between two polygons.
 *
 * Uses a per thread search pool that keeps its memory between calls, so a call allocates nothing once the pool and the result have grown to the size of the largest search.
 *
 * @param mesh The navmesh.
 * @param start The polygon holding start_pos.
 * @param end The polygon holding end_pos.
 * @param start_pos Start point, in world space.
 * @param end_pos End point, in world space.
 * @param result Replaced by the polygons from start to end, and success is false when there is no path or a reference is not valid.
 */
auto find_path(const navmesh& mesh, poly_reference start, poly_reference end, const math::vector3& start_pos, const math::vector3& end_pos, path_result& result, const nav_filter& filter = default_nav_filter()) -> void;

[[nodiscard]] auto find_path(const navmesh& mesh, poly_reference start, poly_reference end, const math::vector3& start_pos, const math::vector3& end_pos, const nav_filter& filter = default_nav_filter()) -> path_result;

struct straight_path_point {
  math::vector3 position{};
  poly_reference reference{null_poly_reference};
}; // struct straight_path_point

auto find_straight_path(const navmesh& mesh, const math::vector3& start_pos, const math::vector3& end_pos, std::span<const poly_reference> poly_path, std::size_t max_points, std::vector<straight_path_point>& result) -> void;

struct surface_move_result {
  math::vector3 position{};
  std::vector<poly_reference> visited{};
}; // struct surface_move_result

auto move_along_surface(const navmesh& mesh, poly_reference start_ref, const math::vector3& start_pos, const math::vector3& end_pos, surface_move_result& result, const nav_filter& filter = default_nav_filter()) -> void;

struct raycast_result {
  std::float_t t{0.0f};
  std::vector<poly_reference> path{};
}; // struct raycast_result

/**
 * @brief Walks a straight line over the navmesh until it leaves it.
 *
 * @param mesh The navmesh.
 * @param start_ref The polygon holding start_pos.
 * @param start_pos Start point, in world space.
 * @param end_pos End point, in world space.
 * @param result Replaced by the polygons walked through and the fraction of the line that stays on the navmesh, which is the largest float when the whole line does.
 */
auto raycast(const navmesh& mesh, poly_reference start_ref, const math::vector3& start_pos, const math::vector3& end_pos, raycast_result& result, const nav_filter& filter = default_nav_filter()) -> void;

[[nodiscard]] auto raycast(const navmesh& mesh, poly_reference start_ref, const math::vector3& start_pos, const math::vector3& end_pos, const nav_filter& filter = default_nav_filter()) -> raycast_result;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAVMESH_QUERY_HPP_
