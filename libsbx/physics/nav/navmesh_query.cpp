// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/navmesh_query.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <libsbx/physics/nav/nav_node_pool.hpp>

namespace sbx::physics {

[[nodiscard]] auto distance_xz(const math::vector3& a, const math::vector3& b) -> std::float_t {
  const auto dx = a.x() - b.x();
  const auto dz = a.z() - b.z();

  return std::sqrt(dx * dx + dz * dz);
}

struct open_entry {
  std::float_t f_score;
  std::uint32_t node;
}; // struct open_entry

[[nodiscard]] auto open_entry_is_lower_priority(const open_entry& a, const open_entry& b) -> bool {
  return a.f_score > b.f_score || (a.f_score == b.f_score && a.node > b.node);
}

// Whether an agent using the filter can cross an edge into another polygon.
[[nodiscard]] auto edge_is_passable(const navmesh& mesh, const poly_view& poly, std::size_t edge, const math::vector3& point, const nav_filter& filter) -> bool {
  const auto neighbor = neighbor_across_edge(mesh, poly, edge, point);

  return neighbor != null_poly_reference && filter.allows(poly_of(mesh, neighbor));
}

auto find_path(const navmesh& mesh, poly_reference start, poly_reference end, const math::vector3& start_pos, const math::vector3& end_pos, path_result& result, const nav_filter& filter) -> void {
  result.polys.clear();
  result.success = false;

  if (!is_valid_reference(mesh, start) || !is_valid_reference(mesh, end) || !filter.allows(poly_of(mesh, end))) {
    return;
  }

  if (start == end) {
    result.polys.push_back(start);
    result.success = true;

    return;
  }

  thread_local auto pool = nav_node_pool{};
  thread_local auto open = std::vector<open_entry>{};

  pool.clear();
  open.clear();

  const auto minimum_cost = filter.minimum_cost();

  const auto heuristic = [&](const math::vector3& position) {
    return distance_xz(position, end_pos) * minimum_cost;
  };

  auto created = false;

  const auto start_node = pool.acquire(start, created);
  pool[start_node].position = start_pos;

  open.push_back(open_entry{heuristic(start_pos), start_node});

  while (!open.empty()) {
    std::pop_heap(open.begin(), open.end(), open_entry_is_lower_priority);

    const auto current_node = open.back().node;
    open.pop_back();

    const auto current_reference = pool[current_node].reference;

    if (current_reference == end) {
      for (auto node = current_node; node != no_nav_node; node = pool[node].parent) {
        result.polys.push_back(pool[node].reference);
      }

      std::reverse(result.polys.begin(), result.polys.end());

      result.success = true;

      return;
    }

    if (pool[current_node].closed) {
      continue;
    }

    pool[current_node].closed = true;

    const auto current_position = pool[current_node].position;
    const auto current_cost = pool[current_node].cost;

    const auto poly = poly_of(mesh, current_reference);
    const auto poly_cost = filter.cost_of(poly);

    for_each_neighbor(mesh, poly, [&](std::size_t edge_index, poly_reference neighbor) {
      if (!filter.allows(poly_of(mesh, neighbor))) {
        return;
      }

      const auto portal_point = poly_edge_midpoint(poly, static_cast<std::uint32_t>(edge_index));
      const auto tentative_cost = current_cost + distance_xz(current_position, portal_point) * poly_cost;

      const auto neighbor_node = pool.acquire(neighbor, created);

      if (!created && pool[neighbor_node].closed) {
        return;
      }

      if (created || tentative_cost < pool[neighbor_node].cost) {
        pool[neighbor_node].cost = tentative_cost;
        pool[neighbor_node].parent = current_node;
        pool[neighbor_node].position = portal_point;

        open.push_back(open_entry{tentative_cost + heuristic(portal_point), neighbor_node});
        std::push_heap(open.begin(), open.end(), open_entry_is_lower_priority);
      }
    });
  }
}

[[nodiscard]] auto find_path(const navmesh& mesh, poly_reference start, poly_reference end, const math::vector3& start_pos, const math::vector3& end_pos, const nav_filter& filter) -> path_result {
  auto result = path_result{};

  find_path(mesh, start, end, start_pos, end_pos, result, filter);

  return result;
}

[[nodiscard]] auto triangle_area_2d(const math::vector3& a, const math::vector3& b, const math::vector3& c) -> std::float_t {
  const auto abx = b.x() - a.x();
  const auto abz = b.z() - a.z();
  const auto acx = c.x() - a.x();
  const auto acz = c.z() - a.z();

  return acx * abz - abx * acz;
}

[[nodiscard]] auto vertices_close(const math::vector3& a, const math::vector3& b) -> bool {
  constexpr auto threshold = 1.0f / (16384.0f * 16384.0f);

  return math::vector3::distance_squared(a, b) < threshold;
}

[[nodiscard]] auto append_straight_vertex(std::vector<straight_path_point>& result, const math::vector3& position, poly_reference reference, std::size_t max_points) -> bool {
  if (!result.empty() && vertices_close(result.back().position, position)) {
    result.back().reference = reference;

    return true;
  }

  result.push_back(straight_path_point{position, reference});

  return result.size() < max_points;
}

auto find_straight_path(const navmesh& mesh, const math::vector3& start_pos, const math::vector3& end_pos, std::span<const poly_reference> poly_path, std::size_t max_points, std::vector<straight_path_point>& result) -> void {
  result.clear();

  if (poly_path.empty() || max_points == 0 || !is_valid_reference(mesh, poly_path.front()) || !is_valid_reference(mesh, poly_path.back())) {
    return;
  }

  const auto closest_start = closest_point_on_poly(mesh, poly_path[0], start_pos);
  const auto closest_end = closest_point_on_poly(mesh, poly_path.back(), end_pos);

  if (!append_straight_vertex(result, closest_start, poly_path[0], max_points)) {
    return;
  }

  if (poly_path.size() == 1) {
    append_straight_vertex(result, closest_end, null_poly_reference, max_points);

    return;
  }

  auto portal_apex = closest_start;
  auto portal_left = portal_apex;
  auto portal_right = portal_apex;

  auto apex_index = std::size_t{0};
  auto left_index = std::size_t{0};
  auto right_index = std::size_t{0};

  auto left_poly_ref = poly_path[0];
  auto right_poly_ref = poly_path[0];

  const auto path_size = poly_path.size();

  for (auto i = std::size_t{0}; i < path_size; ++i) {
    auto left = math::vector3{};
    auto right = math::vector3{};

    if (i + 1 < path_size) {
      if (!poly_portal_points(mesh, poly_path[i], poly_path[i + 1], left, right)) {
        break;
      }
    } else {
      left = closest_end;
      right = closest_end;
    }

    if (triangle_area_2d(portal_apex, portal_right, right) <= 0.0f) {
      if (vertices_close(portal_apex, portal_right) || triangle_area_2d(portal_apex, portal_left, right) > 0.0f) {
        portal_right = right;
        right_poly_ref = (i + 1 < path_size) ? poly_path[i + 1] : null_poly_reference;
        right_index = i;
      } else {
        portal_apex = portal_left;
        apex_index = left_index;

        if (!append_straight_vertex(result, portal_apex, left_poly_ref, max_points)) {
          return;
        }

        portal_left = portal_apex;
        portal_right = portal_apex;
        left_index = apex_index;
        right_index = apex_index;

        i = apex_index;

        continue;
      }
    }

    if (triangle_area_2d(portal_apex, portal_left, left) >= 0.0f) {
      if (vertices_close(portal_apex, portal_left) || triangle_area_2d(portal_apex, portal_right, left) < 0.0f) {
        portal_left = left;
        left_poly_ref = (i + 1 < path_size) ? poly_path[i + 1] : null_poly_reference;
        left_index = i;
      } else {
        portal_apex = portal_right;
        apex_index = right_index;

        if (!append_straight_vertex(result, portal_apex, right_poly_ref, max_points)) {
          return;
        }

        portal_left = portal_apex;
        portal_right = portal_apex;
        left_index = apex_index;
        right_index = apex_index;

        i = apex_index;

        continue;
      }
    }
  }

  append_straight_vertex(result, closest_end, null_poly_reference, max_points);
}

[[nodiscard]] auto point_in_poly_xz(const poly_view& poly, const math::vector3& point) -> bool {
  const auto count = poly.count();

  auto inside = false;

  for (auto i = std::size_t{0}, j = count - 1; i < count; j = i++) {
    const auto& vi = poly.vertex(i);
    const auto& vj = poly.vertex(j);

    if ((vi.z() > point.z()) != (vj.z() > point.z()) && point.x() < (vj.x() - vi.x()) * (point.z() - vi.z()) / (vj.z() - vi.z()) + vi.x()) {
      inside = !inside;
    }
  }

  return inside;
}

[[nodiscard]] auto distance_point_segment_sqr_xz(const math::vector3& point, const math::vector3& a, const math::vector3& b, std::float_t& t) -> std::float_t {
  const auto abx = b.x() - a.x();
  const auto abz = b.z() - a.z();
  const auto apx = point.x() - a.x();
  const auto apz = point.z() - a.z();

  const auto ab_length_squared = abx * abx + abz * abz;

  t = ab_length_squared > 0.0f ? (apx * abx + apz * abz) / ab_length_squared : 0.0f;
  t = std::clamp(t, 0.0f, 1.0f);

  const auto closest_x = a.x() + abx * t;
  const auto closest_z = a.z() + abz * t;

  const auto dx = point.x() - closest_x;
  const auto dz = point.z() - closest_z;

  return dx * dx + dz * dz;
}

struct surface_search_node {
  poly_reference reference{};
  std::size_t parent{};
}; // struct surface_search_node

auto move_along_surface(const navmesh& mesh, poly_reference start_ref, const math::vector3& start_pos, const math::vector3& end_pos, surface_move_result& result, const nav_filter& filter) -> void {
  result.visited.clear();

  if (!is_valid_reference(mesh, start_ref)) {
    result.position = start_pos;

    return;
  }

  thread_local auto queue = std::vector<surface_search_node>{};
  thread_local auto seen = nav_node_pool{};

  queue.clear();
  seen.clear();

  auto created = false;

  seen.acquire(start_ref, created);
  queue.push_back(surface_search_node{start_ref, 0u});

  const auto search_center = (start_pos + end_pos) * 0.5f;
  const auto half_distance = distance_xz(start_pos, end_pos) * 0.5f + 0.001f;
  const auto search_radius_sqr = half_distance * half_distance;

  auto best_ref = poly_reference{null_poly_reference};
  auto best_index = std::size_t{0};
  auto best_pos = start_pos;
  auto best_distance = std::numeric_limits<std::float_t>::max();

  for (auto head = std::size_t{0}; head < queue.size(); ++head) {
    const auto current = queue[head].reference;
    const auto poly = poly_of(mesh, current);

    if (point_in_poly_xz(poly, end_pos)) {
      best_ref = current;
      best_index = head;
      best_pos = end_pos;

      break;
    }

    const auto count = poly.count();

    for (auto i = std::size_t{0}; i < count; ++i) {
      const auto& a = poly.vertex(i);
      const auto& b = poly.vertex((i + 1u) % count);

      if (edge_is_passable(mesh, poly, i, (a + b) * 0.5f, filter)) {
        continue;
      }

      auto t = 0.0f;
      const auto distance = distance_point_segment_sqr_xz(end_pos, a, b, t);

      if (distance < best_distance) {
        best_distance = distance;
        best_ref = current;
        best_index = head;
        best_pos = math::vector3{a.x() + (b.x() - a.x()) * t, a.y(), a.z() + (b.z() - a.z()) * t};
      }
    }

    for_each_neighbor(mesh, poly, [&](std::size_t edge, poly_reference neighbor) {
      if (seen.find(neighbor) != no_nav_node || !filter.allows(poly_of(mesh, neighbor))) {
        return;
      }

      const auto& a = poly.vertex(edge);
      const auto& b = poly.vertex((edge + 1u) % count);

      auto t = 0.0f;

      if (distance_point_segment_sqr_xz(search_center, a, b, t) <= search_radius_sqr) {
        seen.acquire(neighbor, created);
        queue.push_back(surface_search_node{neighbor, head});
      }
    });
  }

  if (best_ref == null_poly_reference) {
    result.position = start_pos;
    result.visited.push_back(start_ref);

    return;
  }

  result.position = best_pos;

  for (auto index = best_index; ; index = queue[index].parent) {
    result.visited.push_back(queue[index].reference);

    if (index == 0u) {
      break;
    }
  }

  std::reverse(result.visited.begin(), result.visited.end());
}

[[nodiscard]] auto intersect_segment_poly_xz(const math::vector3& p0, const math::vector3& p1, const poly_view& poly, std::float_t& tmin, std::float_t& tmax, std::int32_t& seg_min, std::int32_t& seg_max) -> bool {
  const auto count = poly.count();

  tmin = 0.0f;
  tmax = 1.0f;
  seg_min = -1;
  seg_max = -1;

  const auto dir_x = p1.x() - p0.x();
  const auto dir_z = p1.z() - p0.z();

  for (auto i = std::size_t{0}, j = count - 1; i < count; j = i++) {
    const auto& vi = poly.vertex(i);
    const auto& vj = poly.vertex(j);

    const auto edge_x = vi.x() - vj.x();
    const auto edge_z = vi.z() - vj.z();
    const auto diff_x = p0.x() - vj.x();
    const auto diff_z = p0.z() - vj.z();

    const auto n = edge_x * diff_z - edge_z * diff_x;
    const auto d = dir_x * edge_z - dir_z * edge_x;

    if (std::abs(d) < 1e-6f) {
      if (n < 0.0f) {
        return false;
      }

      continue;
    }

    const auto t = n / d;

    if (d < 0.0f) {
      if (t > tmin) {
        tmin = t;
        seg_min = static_cast<std::int32_t>(j);

        if (tmin > tmax) {
          return false;
        }
      }
    } else {
      if (t < tmax) {
        tmax = t;
        seg_max = static_cast<std::int32_t>(j);

        if (tmax < tmin) {
          return false;
        }
      }
    }
  }

  return true;
}

auto raycast(const navmesh& mesh, poly_reference start_ref, const math::vector3& start_pos, const math::vector3& end_pos, raycast_result& result, const nav_filter& filter) -> void {
  result.t = 0.0f;
  result.path.clear();

  auto current = start_ref;

  while (is_valid_reference(mesh, current)) {
    const auto poly = poly_of(mesh, current);

    auto tmin = 0.0f;
    auto tmax = 1.0f;
    auto seg_min = std::int32_t{-1};
    auto seg_max = std::int32_t{-1};

    if (!intersect_segment_poly_xz(start_pos, end_pos, poly, tmin, tmax, seg_min, seg_max)) {
      return;
    }

    result.t = std::max(result.t, tmax);
    result.path.push_back(current);

    if (seg_max == -1) {
      result.t = std::numeric_limits<std::float_t>::max();

      return;
    }

    const auto hit_point = start_pos + (end_pos - start_pos) * tmax;

    current = neighbor_across_edge(mesh, poly, static_cast<std::size_t>(seg_max), hit_point);

    if (current != null_poly_reference && !filter.allows(poly_of(mesh, current))) {
      return;
    }
  }
}

[[nodiscard]] auto raycast(const navmesh& mesh, poly_reference start_ref, const math::vector3& start_pos, const math::vector3& end_pos, const nav_filter& filter) -> raycast_result {
  auto result = raycast_result{};

  raycast(mesh, start_ref, start_pos, end_pos, result, filter);

  return result;
}

} // namespace sbx::physics
