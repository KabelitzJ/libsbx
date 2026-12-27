// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_SLICE_QUADS_HPP_
#define LIBSBX_CANVAS_SLICE_QUADS_HPP_

#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector4.hpp>

namespace sbx::canvas {

/** @brief One of the parts a sliced image is drawn in. */
struct slice_quad {
  math::vector2 position{};
  math::vector2 size{};
  math::vector4 uv_rect{};
}; // struct slice_quad

/**
 * @brief Cuts an image into up to nine parts, so its corners keep their size and only the edges and the middle stretch.
 *
 * Borders that together are wider or higher than the rectangle shrink until they fit, both sides by the same factor.
 *
 * @param position Top left corner of the rectangle to fill, with y pointing down.
 * @param size Size of the rectangle.
 * @param uv_rect The two corners (u0, v0, u1, v1) of the sprite part to draw. Swapped corners mirror the image.
 * @param border Width of the left, top, right and bottom border in the units of @p size. Negative values count as 0.
 * @param border_uv The same borders in the image, as shares of @p uv_rect from 0 to 1.
 * @param quads Receives the parts row by row. It is cleared first, and parts without an area are left out.
 */
auto slice_quads(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, const math::vector4& border, const math::vector4& border_uv, std::vector<slice_quad>& quads) -> void;

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_SLICE_QUADS_HPP_
