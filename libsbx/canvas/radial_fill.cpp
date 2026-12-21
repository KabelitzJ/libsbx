// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/radial_fill.hpp>

#include <algorithm>
#include <array>
#include <utility>

namespace sbx::canvas {

auto radial_fill_points(std::float_t fraction, bool clockwise, std::vector<math::vector2>& points) -> void {
  points.clear();

  if (!(fraction > 0.0f)) {
    return;
  }

  constexpr auto pi = 3.14159265358979323846f;
  const auto corners = std::array<std::pair<std::float_t, math::vector2>, 4u>{{
    {pi * 0.25f, math::vector2{1.0f, 0.0f}},
    {pi * 0.75f, math::vector2{1.0f, 1.0f}},
    {pi * 1.25f, math::vector2{0.0f, 1.0f}},
    {pi * 1.75f, math::vector2{0.0f, 0.0f}}
  }};

  const auto clamped = std::min(fraction, 1.0f);
  const auto angle = clamped * 2.0f * pi;

  points.push_back(math::vector2{0.5f, 0.0f});

  for (const auto& [corner_angle, corner] : corners) {
    if (angle > corner_angle + 0.00001f) {
      points.push_back(corner);
    }
  }

  if (clamped >= 1.0f) {
    points.push_back(math::vector2{0.5f, 0.0f});
  } else {
    const auto dx = std::sin(angle);
    const auto dy = -std::cos(angle);
    const auto reach = 0.5f / std::max(std::abs(dx), std::abs(dy));

    points.push_back(math::vector2{0.5f + dx * reach, 0.5f + dy * reach});
  }

  if (!clockwise) {
    for (auto& point : points) {
      point.x() = 1.0f - point.x();
    }
  }
}

} // namespace sbx::canvas
