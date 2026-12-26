// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_RECT_RESOLVE_HPP_
#define LIBSBX_CANVAS_RECT_RESOLVE_HPP_

#include <cmath>

#include <libsbx/math/vector2.hpp>

#include <libsbx/canvas/components.hpp>

namespace sbx::canvas {

struct resolved_rect {
  math::vector2 position{};
  math::vector2 size{};

  auto operator==(const resolved_rect&) const -> bool = default;

  [[nodiscard]] auto contains(const math::vector2& point) const -> bool {
    return point.x() >= position.x() && point.x() <= position.x() + size.x() && point.y() >= position.y() && point.y() <= position.y() + size.y();
  }
}; // struct resolved_rect

[[nodiscard]] inline auto resolve_rect(const rect_transform& rect, const resolved_rect& parent) -> resolved_rect {
  const auto offset_min = rect.anchored_position - math::vector2{rect.pivot.x() * rect.size_delta.x(), rect.pivot.y() * rect.size_delta.y()};
  const auto offset_max = rect.anchored_position + math::vector2{(1.0f - rect.pivot.x()) * rect.size_delta.x(), (1.0f - rect.pivot.y()) * rect.size_delta.y()};

  const auto min_x = parent.position.x() + rect.anchor_min.x() * parent.size.x() + offset_min.x();
  const auto min_y = parent.position.y() + rect.anchor_min.y() * parent.size.y() + offset_min.y();
  const auto max_x = parent.position.x() + rect.anchor_max.x() * parent.size.x() + offset_max.x();
  const auto max_y = parent.position.y() + rect.anchor_max.y() * parent.size.y() + offset_max.y();

  return resolved_rect{math::vector2{min_x, min_y}, math::vector2{max_x - min_x, max_y - min_y}};
}

/**
 * @brief How many screen pixels one canvas pixel covers.
 *
 * @param scaler The canvas' scaler.
 * @param screen_size Size of the screen the canvas is drawn on, in pixels.
 *
 * @return The factor, 1 for modes that don't scale and while there is no screen.
 */
[[nodiscard]] inline auto resolve_scale_factor(const canvas_scaler& scaler, const math::vector2& screen_size) -> std::float_t {
  const auto& reference = scaler.reference_resolution;

  if (scaler.mode != canvas_scale_mode::scale_with_screen_size || reference.x() <= 0.0f || reference.y() <= 0.0f || screen_size.x() <= 0.0f || screen_size.y() <= 0.0f) {
    return 1.0f;
  }

  const auto log_width = std::log2(screen_size.x() / reference.x());
  const auto log_height = std::log2(screen_size.y() / reference.y());

  return std::pow(2.0f, log_width + (log_height - log_width) * scaler.match_width_or_height);
}

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_RECT_RESOLVE_HPP_
