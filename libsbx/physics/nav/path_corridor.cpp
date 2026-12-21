// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/path_corridor.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace sbx::physics {

auto corridor_reset(path_corridor& corridor, poly_reference reference, const math::vector3& position) -> void {
  corridor.position = position;
  corridor.target = position;
  corridor.path.assign(1, reference);
}

auto corridor_set_corridor(path_corridor& corridor, const math::vector3& target, std::span<const poly_reference> path) -> void {
  corridor.target = target;
  corridor.path.assign(path.begin(), path.end());
}

[[nodiscard]] auto merge_corridor_start_moved(std::vector<poly_reference>& path, const std::vector<poly_reference>& visited) -> bool {
  auto furthest_path = std::optional<std::size_t>{};
  auto furthest_visited = std::optional<std::size_t>{};

  for (auto pi = path.size(); pi > 0 && !furthest_path; --pi) {
    const auto i = pi - 1;

    for (auto vi = visited.size(); vi > 0; --vi) {
      const auto j = vi - 1;

      if (path[i] == visited[j]) {
        furthest_path = i;
        furthest_visited = j;

        break;
      }
    }
  }

  if (!furthest_path || !furthest_visited) {
    return false;
  }

  thread_local auto merged = std::vector<poly_reference>{};

  merged.clear();
  merged.reserve((visited.size() - *furthest_visited) + (path.size() - (*furthest_path + 1)));

  for (auto vi = visited.size(); vi > *furthest_visited; --vi) {
    merged.push_back(visited[vi - 1]);
  }

  for (auto i = *furthest_path + 1; i < path.size(); ++i) {
    merged.push_back(path[i]);
  }

  path.assign(merged.begin(), merged.end());

  return true;
}

[[nodiscard]] auto corridor_move_position(path_corridor& corridor, const navmesh& mesh, const math::vector3& new_position, const nav_filter& filter) -> math::vector3 {
  if (corridor.path.empty()) {
    corridor.position = new_position;

    return corridor.position;
  }

  thread_local auto walk = surface_move_result{};

  move_along_surface(mesh, corridor.path.front(), corridor.position, new_position, walk, filter);

  if (merge_corridor_start_moved(corridor.path, walk.visited)) {
    const auto height = sample_height_on_poly(mesh, corridor.path.front(), walk.position);
    corridor.position = math::vector3{walk.position.x(), height, walk.position.z()};

    return corridor.position;
  }

  const auto nearest = find_nearest_poly(mesh, new_position);

  if (nearest == null_poly_reference) {
    corridor.position = new_position;

    return corridor.position;
  }

  const auto end_ref = find_nearest_poly(mesh, corridor.target);

  thread_local auto result = path_result{};

  if (end_ref != null_poly_reference) {
    find_path(mesh, nearest, end_ref, new_position, corridor.target, result, filter);
  } else {
    result.polys.clear();
    result.success = false;
  }

  if (result.success) {
    corridor.path.assign(result.polys.begin(), result.polys.end());
  } else {
    corridor.path.assign(1u, nearest);
  }

  corridor.position = closest_point_on_poly(mesh, corridor.path.front(), new_position);

  return corridor.position;
}

auto corridor_find_corners(const path_corridor& corridor, const navmesh& mesh, std::size_t max_corners, std::vector<straight_path_point>& corners) -> void {
  corners.clear();

  if (corridor.path.empty()) {
    return;
  }

  find_straight_path(mesh, corridor.position, corridor.target, std::span<const poly_reference>{corridor.path}, max_corners, corners);

  auto skipped = std::size_t{0};

  while (skipped < corners.size() && math::vector3::distance_squared(corners[skipped].position, corridor.position) < 0.0001f) {
    ++skipped;
  }

  corners.erase(corners.begin(), corners.begin() + static_cast<std::ptrdiff_t>(skipped));
}

auto merge_corridor_start_shortcut(std::vector<poly_reference>& path, const std::vector<poly_reference>& visited) -> void {
  auto furthest_path = std::optional<std::size_t>{};
  auto furthest_visited = std::optional<std::size_t>{};

  for (auto pi = path.size(); pi > 0 && !furthest_path; --pi) {
    const auto i = pi - 1;

    for (auto vi = visited.size(); vi > 0; --vi) {
      const auto j = vi - 1;

      if (path[i] == visited[j]) {
        furthest_path = i;
        furthest_visited = j;

        break;
      }
    }
  }

  if (!furthest_path || !furthest_visited || *furthest_visited == 0) {
    return;
  }

  thread_local auto merged = std::vector<poly_reference>{};

  merged.clear();

  for (auto i = std::size_t{0}; i < *furthest_visited; ++i) {
    merged.push_back(visited[i]);
  }

  for (auto i = *furthest_path; i < path.size(); ++i) {
    merged.push_back(path[i]);
  }

  path.assign(merged.begin(), merged.end());
}

[[nodiscard]] auto corridor_move_target(path_corridor& corridor, const navmesh& mesh, const math::vector3& goal, const nav_filter& filter) -> bool {
  if (corridor.path.empty() || !is_valid_reference(mesh, corridor.path.back())) {
    return false;
  }

  thread_local auto walk = surface_move_result{};

  move_along_surface(mesh, corridor.path.back(), corridor.target, goal, walk, filter);

  const auto dx = walk.position.x() - goal.x();
  const auto dz = walk.position.z() - goal.z();

  if (dx * dx + dz * dz > 0.05f * 0.05f || walk.visited.empty()) {
    return false;
  }

  for (auto i = std::size_t{1u}; i < walk.visited.size(); ++i) {
    const auto reference = walk.visited[i];
    const auto existing = std::find(corridor.path.begin(), corridor.path.end(), reference);

    if (existing != corridor.path.end()) {
      corridor.path.erase(existing + 1, corridor.path.end());
    } else {
      corridor.path.push_back(reference);
    }
  }

  corridor.target = math::vector3{goal.x(), sample_height_on_poly(mesh, corridor.path.back(), goal), goal.z()};

  return true;
}

auto optimize_path_visibility(path_corridor& corridor, const navmesh& mesh, const math::vector3& next, std::float_t path_optimization_range, const nav_filter& filter) -> void {
  if (corridor.path.empty()) {
    return;
  }

  const auto dx = next.x() - corridor.position.x();
  const auto dz = next.z() - corridor.position.z();

  auto distance = std::sqrt(dx * dx + dz * dz);

  if (distance < 0.01f) {
    return;
  }

  distance = std::min(distance + 0.01f, path_optimization_range);

  const auto scale = path_optimization_range / distance;
  const auto goal = math::vector3{corridor.position.x() + dx * scale, next.y(), corridor.position.z() + dz * scale};

  thread_local auto result = raycast_result{};

  raycast(mesh, corridor.path.front(), corridor.position, goal, result, filter);

  if (result.path.size() > 1 && result.t > 0.99f) {
    merge_corridor_start_shortcut(corridor.path, result.path);
  }
}

} // namespace sbx::physics
