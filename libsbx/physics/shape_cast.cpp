// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/shape_cast.hpp>

#include <libsbx/physics/epa.hpp>

namespace sbx::physics {

// A sweep stops this far from the target, so a shape moved to the hit distance isn't already touching.
inline constexpr auto cast_target_separation = 1e-3f;

auto cast_convex(const convex_shape& shape, const transform& pose, const math::vector3& direction, std::float_t max_distance, const convex_shape& target, const transform& target_pose) -> std::optional<shape_cast_hit> {
  constexpr auto max_iterations = std::uint32_t{32};

  // A capsule or sphere sweeps its core and stops radius short, so every distance comes from GJK between flat-sided shapes.
  const auto core = rounded_core(shape, pose);
  const auto& swept = core ? core->shape : shape;
  const auto margin = core ? core->radius : 0.0f;

  auto travelled = 0.0f;
  auto moved = pose;
  auto last_point = pose.position;
  auto last_normal = -direction;

  for (auto iteration = std::uint32_t{0}; iteration < max_iterations; ++iteration) {
    moved.position = pose.position + direction * travelled;

    const auto separation = gjk_distance(swept, moved, target, target_pose);
    const auto gap = separation.distance - margin;

    // Sunk deeper than the touching tolerance: report the overlap so callers can push out.
    if (separation.intersecting || gap < -cast_target_separation) {
      if (travelled > 0.0f) {
        return shape_cast_hit{travelled, last_point, last_normal, false}; // the last step landed within float noise of touching
      }

      // Only the margin overlaps: the closest points already give the push-out normal.
      if (!separation.intersecting) {
        return shape_cast_hit{0.0f, separation.point_on_b, separation.normal, true};
      }

      // Already overlapping at the start: report the penetration normal so callers can push out.
      const auto overlap = gjk_intersect(shape, pose, target, target_pose);
      const auto penetration = overlap.intersecting ? epa_penetration(shape, pose, target, target_pose, overlap.simplex) : epa_result{};

      if (!penetration.valid) {
        return shape_cast_hit{0.0f, pose.position, -direction, true};
      }

      return shape_cast_hit{0.0f, penetration.point_on_b, -penetration.normal, true};
    }

    // separation.normal points from the target toward the shape, so approaching means moving against it.
    const auto closing_speed = -math::vector3::dot(direction, separation.normal);

    // Touching: only moving into the surface hits it; for a convex target, sliding along it or leaving never closes the gap.
    if (gap <= cast_target_separation) {
      return closing_speed > math::epsilonf ? std::optional{shape_cast_hit{travelled, separation.point_on_b, separation.normal, false}} : std::nullopt;
    }

    last_point = separation.point_on_b;
    last_normal = separation.normal;

    if (closing_speed <= math::epsilonf) {
      return std::nullopt;
    }

    // For pure translation, the gap can't close faster than this, so the step never overshoots.
    travelled += (gap - cast_target_separation * 0.5f) / closing_speed;

    if (travelled > max_distance) {
      return std::nullopt;
    }
  }

  return std::nullopt;
}

[[nodiscard]] auto nearer_hit(const std::optional<shape_cast_hit>& current, const std::optional<shape_cast_hit>& candidate) -> std::optional<shape_cast_hit> {
  if (!candidate) {
    return current;
  }

  return (!current || candidate->distance < current->distance) ? candidate : current;
}

auto cast_against_triangle_mesh(const convex_shape& shape, const transform& pose, const math::vector3& direction, std::float_t max_distance, const mesh_collision_data& mesh, const transform& mesh_pose) -> std::optional<shape_cast_hit> {
  auto best = std::optional<shape_cast_hit>{};

  for_each_mesh_triangle(mesh, mesh_pose, swept_aabb(shape, pose, direction * max_distance), [&](const triangle& candidate, const transform& triangle_pose) {
    best = nearer_hit(best, cast_convex(shape, pose, direction, max_distance, convex_shape{candidate}, triangle_pose));
  });

  return best;
}

auto cast_against_heightfield(const convex_shape& shape, const transform& pose, const math::vector3& direction, std::float_t max_distance, const physics::heightmap& map) -> std::optional<shape_cast_hit> {
  auto best = std::optional<shape_cast_hit>{};

  for_each_heightfield_triangle(map, swept_aabb(shape, pose, direction * max_distance), [&](const triangle& candidate) {
    best = nearer_hit(best, cast_convex(shape, pose, direction, max_distance, convex_shape{candidate}, transform{}));
  });

  return best;
}

} // namespace sbx::physics
