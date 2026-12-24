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

[[nodiscard]] auto turn_limited_speed(const math::vector3& velocity, const math::vector3& to_target, std::float_t max_turn_rate, std::float_t min_turn_radius, std::float_t max_speed) noexcept -> std::float_t {
  constexpr auto rest_speed = 0.05f;

  if (max_turn_rate <= 0.0f && min_turn_radius <= 0.0f) {
    return max_speed;
  }

  const auto speed = std::sqrt(velocity.x() * velocity.x() + velocity.z() * velocity.z());
  const auto distance = std::sqrt(to_target.x() * to_target.x() + to_target.z() * to_target.z());

  if (speed < rest_speed || distance < 0.0001f) {
    return max_speed;
  }

  const auto ahead = (velocity.x() * to_target.x() + velocity.z() * to_target.z()) / (speed * distance);
  const auto side = std::abs(velocity.x() * to_target.z() - velocity.z() * to_target.x()) / (speed * distance);

  // The radius of the arc along the heading through the point, d / (2 sin a), and half the distance for a point behind.
  if (ahead >= 0.0f && side < 0.0001f) {
    return max_speed;
  }

  const auto needed_radius = ahead < 0.0f ? distance * 0.5f : distance / (2.0f * side);

  auto speed_limit = max_speed;

  if (min_turn_radius > 0.0f && needed_radius < min_turn_radius) {
    speed_limit = std::min(speed_limit, min_turn_radius_speed * needed_radius / min_turn_radius);
  }

  if (max_turn_rate > 0.0f) {
    speed_limit = std::min(speed_limit, max_turn_rate * needed_radius);
  }

  return speed_limit;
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
