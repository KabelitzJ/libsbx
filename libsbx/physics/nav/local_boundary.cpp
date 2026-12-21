// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/local_boundary.hpp>

#include <algorithm>
#include <vector>

#include <libsbx/physics/nav/nav_node_pool.hpp>

namespace sbx::physics {

[[nodiscard]] auto distance_point_segment_sqr_xz(const math::vector3& point, const math::vector3& a, const math::vector3& b) -> std::float_t {
  const auto abx = b.x() - a.x();
  const auto abz = b.z() - a.z();
  const auto apx = point.x() - a.x();
  const auto apz = point.z() - a.z();

  const auto ab_length_squared = abx * abx + abz * abz;

  auto t = ab_length_squared > 0.0f ? (apx * abx + apz * abz) / ab_length_squared : 0.0f;
  t = std::clamp(t, 0.0f, 1.0f);

  const auto cx = a.x() + abx * t;
  const auto cz = a.z() + abz * t;

  const auto dx = point.x() - cx;
  const auto dz = point.z() - cz;

  return dx * dx + dz * dz;
}

auto insert_boundary_segment(local_boundary& boundary, std::vector<std::float_t>& distances, std::size_t max_segments, std::float_t distance_squared, const boundary_segment& segment) -> void {
  if (boundary.segments.size() >= max_segments && distance_squared >= distances.back()) {
    return;
  }

  auto insert_at = boundary.segments.size();

  while (insert_at > 0 && distances[insert_at - 1] > distance_squared) {
    --insert_at;
  }

  distances.insert(distances.begin() + static_cast<std::ptrdiff_t>(insert_at), distance_squared);
  boundary.segments.insert(boundary.segments.begin() + static_cast<std::ptrdiff_t>(insert_at), segment);

  if (boundary.segments.size() > max_segments) {
    distances.pop_back();
    boundary.segments.pop_back();
  }
}

auto local_boundary_update(local_boundary& boundary, const navmesh& mesh, poly_reference center_poly, const math::vector3& center, std::float_t range) -> void {
  boundary.center = center;
  boundary.segments.clear();

  if (!is_valid_reference(mesh, center_poly)) {
    return;
  }

  constexpr auto max_segments = std::size_t{8};

  thread_local auto distances = std::vector<std::float_t>{};
  thread_local auto queue = std::vector<poly_reference>{};
  thread_local auto visited = nav_node_pool{};

  distances.clear();
  queue.clear();
  visited.clear();

  auto created = false;

  visited.acquire(center_poly, created);
  queue.push_back(center_poly);

  for (auto head = std::size_t{0}; head < queue.size(); ++head) {
    const auto poly = poly_of(mesh, queue[head]);
    const auto count = poly.count();

    for (auto i = std::size_t{0}; i < count; ++i) {
      if (edge_has_neighbor(mesh, poly, i)) {
        continue;
      }

      const auto segment = boundary_segment{poly.vertex(i), poly.vertex((i + 1u) % count)};
      const auto distance_squared = distance_point_segment_sqr_xz(center, segment.start, segment.end);

      insert_boundary_segment(boundary, distances, max_segments, distance_squared, segment);
    }

    for_each_neighbor(mesh, poly, [&](std::size_t edge, poly_reference neighbor) {
      static_cast<void>(edge);

      if (visited.find(neighbor) != no_nav_node) {
        return;
      }

      const auto neighbor_center = poly_center(mesh, neighbor);
      const auto dx = neighbor_center.x() - center.x();
      const auto dz = neighbor_center.z() - center.z();

      if ((dx * dx + dz * dz) <= range * range) {
        visited.acquire(neighbor, created);
        queue.push_back(neighbor);
      }
    });
  }
}

} // namespace sbx::physics
