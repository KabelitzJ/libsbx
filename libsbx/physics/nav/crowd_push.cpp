// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/crowd_push.hpp>

#include <algorithm>

namespace sbx::physics {

[[nodiscard]] auto push_weight(const push_agent& self, const push_agent& other) noexcept -> std::float_t {
  if (self.group != 0 && self.group == other.group) {
    return 0.0f;
  }

  if (self.priority > other.priority) {
    return 0.0f;
  }

  return self.priority < other.priority ? 2.0f : 1.0f;
}

[[nodiscard]] auto push_displacement(const push_agent& self, const push_agent& other, const math::vector3& coincident_direction, std::float_t dead_zone) noexcept -> math::vector3 {
  const auto weight = push_weight(self, other);

  if (weight <= 0.0f) {
    return math::vector3::zero;
  }

  auto diff = math::vector3{self.position.x() - other.position.x(), 0.0f, self.position.z() - other.position.z()};

  const auto combined_radius = self.radius + other.radius;
  const auto distance_squared = diff.length_squared();

  if (distance_squared > combined_radius * combined_radius) {
    return math::vector3::zero;
  }

  if (distance_squared < 0.00000001f) {
    return coincident_direction * (0.01f * weight);
  }

  const auto distance = std::sqrt(distance_squared);
  const auto overlap = combined_radius - distance;

  if (overlap <= dead_zone) {
    return math::vector3::zero;
  }

  return diff * ((1.0f / distance) * (overlap * 0.5f) * 0.7f * weight);
}

[[nodiscard]] auto cohesion_speed_scale(std::float_t distance, std::float_t radius, std::float_t cohesion, bool ahead) noexcept -> std::float_t {
  if (!ahead || cohesion <= 0.0f || radius <= 0.0f || distance <= radius) {
    return 1.0f;
  }

  const auto excess = std::min((distance - radius) / radius, 1.0f);

  return std::max(1.0f - cohesion * excess, min_cohesion_speed_scale);
}

[[nodiscard]] auto suppress_undone_push(const math::vector3& remembered, std::int32_t ticks_left, const math::vector3& displacement) noexcept -> math::vector3 {
  if (ticks_left > 0 && remembered.x() * displacement.x() + remembered.z() * displacement.z() < 0.0f) {
    return math::vector3::zero;
  }

  return displacement;
}

} // namespace sbx::physics
