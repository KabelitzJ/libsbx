// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/path_follow.hpp>

#include <algorithm>
#include <cmath>

namespace sbx::physics {

[[nodiscard]] auto smoothed_corner_target(const math::vector3& position, const math::vector3& corner, const math::vector3& after_corner, std::float_t smoothing_radius) noexcept -> math::vector3 {
  if (smoothing_radius <= 0.0f) {
    return corner;
  }

  const auto dx = corner.x() - position.x();
  const auto dz = corner.z() - position.z();
  const auto distance = std::sqrt(dx * dx + dz * dz);

  if (distance >= smoothing_radius) {
    return corner;
  }

  const auto blend = 0.5f * (1.0f - distance / smoothing_radius);

  return corner + (after_corner - corner) * blend;
}

[[nodiscard]] auto effective_turn_rate(std::float_t max_turn_rate, std::float_t min_turn_radius, std::float_t speed) noexcept -> std::float_t {
  if (min_turn_radius <= 0.0f) {
    return std::max(max_turn_rate, 0.0f);
  }

  const auto radius_rate = std::max(speed, min_turn_radius_speed) / min_turn_radius;

  return max_turn_rate > 0.0f ? std::min(max_turn_rate, radius_rate) : radius_rate;
}

[[nodiscard]] auto limit_turn_rate(const math::vector3& current, const math::vector3& wanted, std::float_t max_turn_rate, std::float_t dt) noexcept -> math::vector3 {
  constexpr auto rest_speed = 0.05f;

  if (max_turn_rate <= 0.0f) {
    return wanted;
  }

  const auto current_speed = std::sqrt(current.x() * current.x() + current.z() * current.z());
  const auto wanted_speed = std::sqrt(wanted.x() * wanted.x() + wanted.z() * wanted.z());

  if (current_speed < rest_speed || wanted_speed < 0.0001f) {
    return wanted;
  }

  const auto current_angle = std::atan2(current.z(), current.x());
  const auto wanted_angle = std::atan2(wanted.z(), wanted.x());

  constexpr auto pi = 3.14159265358979323846f;

  auto difference = wanted_angle - current_angle;

  while (difference > pi) {
    difference -= 2.0f * pi;
  }

  while (difference < -pi) {
    difference += 2.0f * pi;
  }

  const auto largest = max_turn_rate * dt;

  if (std::abs(difference) <= largest) {
    return wanted;
  }

  const auto angle = current_angle + std::clamp(difference, -largest, largest);

  return math::vector3{std::cos(angle) * wanted_speed, wanted.y(), std::sin(angle) * wanted_speed};
}

} // namespace sbx::physics
