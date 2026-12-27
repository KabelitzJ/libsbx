// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/slice_quads.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace sbx::canvas {

static auto slice_stops(std::float_t start, std::float_t length, std::float_t low, std::float_t high) -> std::array<std::float_t, 4u> {
  low = std::max(low, 0.0f);
  high = std::max(high, 0.0f);

  if (const auto sum = low + high; sum > length && sum > 0.0f) {
    low *= length / sum;
    high *= length / sum;
  }

  return {start, start + low, start + length - high, start + length};
}

static auto uv_stops(std::float_t start, std::float_t end, std::float_t low, std::float_t high) -> std::array<std::float_t, 4u> {
  const auto range = end - start;

  return {start, start + range * low, end - range * high, end};
}

auto slice_quads(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, const math::vector4& border, const math::vector4& border_uv, std::vector<slice_quad>& quads) -> void {
  quads.clear();

  const auto xs = slice_stops(position.x(), size.x(), border.x(), border.z());
  const auto ys = slice_stops(position.y(), size.y(), border.y(), border.w());
  const auto us = uv_stops(uv_rect.x(), uv_rect.z(), border_uv.x(), border_uv.z());
  const auto vs = uv_stops(uv_rect.y(), uv_rect.w(), border_uv.y(), border_uv.w());

  for (auto row = std::size_t{0}; row < 3u; ++row) {
    for (auto column = std::size_t{0}; column < 3u; ++column) {
      const auto part_size = math::vector2{xs[column + 1u] - xs[column], ys[row + 1u] - ys[row]};

      if (part_size.x() > 0.0f && part_size.y() > 0.0f) {
        quads.push_back(slice_quad{math::vector2{xs[column], ys[row]}, part_size, math::vector4{us[column], vs[row], us[column + 1u], vs[row + 1u]}});
      }
    }
  }
}

} // namespace sbx::canvas
