// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_RADIAL_FILL_HPP_
#define LIBSBX_CANVAS_RADIAL_FILL_HPP_

#include <cmath>
#include <vector>

#include <libsbx/math/vector2.hpp>

namespace sbx::canvas {

/**
 * @brief The outline of the part of a square that a radial fill covers, as points on the square's edge.
 *
 * The fill starts at the top middle and sweeps around the center.
 * The covered part is the fan of triangles between the center (0.5, 0.5) and each pair of consecutive points.
 *
 * @param fraction How much of the full turn is covered, 0 to 1. Values outside are clamped.
 * @param clockwise Whether the sweep runs clockwise as seen on screen, with y pointing down. Counter clockwise mirrors the points left to right.
 * @param points Receives the points in sweep order, in unit square coordinates with y pointing down. It is cleared first, and stays empty for a fraction of 0 or less.
 */
auto radial_fill_points(std::float_t fraction, bool clockwise, std::vector<math::vector2>& points) -> void;

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_RADIAL_FILL_HPP_
