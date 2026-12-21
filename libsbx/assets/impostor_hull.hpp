// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_IMPOSTOR_HULL_HPP_
#define LIBSBX_ASSETS_IMPOSTOR_HULL_HPP_

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

#include <libsbx/math/vector2.hpp>

namespace sbx::assets {

/** @brief Views per side of an impostor atlas; shaders/material/impostor.slang has the same value. */
inline constexpr auto impostor_cells_per_side = std::uint32_t{8u};

/** @brief The opacity above which an atlas texel counts as the mesh; shaders/material/impostor.slang has the same value. */
inline constexpr auto impostor_coverage_cutoff = 0.42f;

/** @brief Most vertices a fitted hull has. */
inline constexpr auto impostor_hull_max_vertices = std::uint32_t{8u};

/**
 * @brief Fits one convex polygon around everything the views of an impostor atlas show.
 *
 * Every view maps the quad's corner coordinates (cx, cy), each in [-1, 1], to the same place in its cell: texel (x, y) of a cell n texels wide is at (2 * x / n - 1, 2 * y / n - 1), with no flip, so one polygon holds for every view.
 * The polygon is the convex hull of the texels at or above the cutoff in any view, grown by a margin and simplified to at most the given vertex count without ever shrinking it.
 *
 * @param alpha The atlas's alpha channel, one byte per texel, row by row from the top of the image.
 * @param width The atlas width in texels, a multiple of @p cells_per_side.
 * @param height The atlas height in texels, a multiple of @p cells_per_side.
 * @param cells_per_side Views per side of the atlas.
 * @param cutoff The opacity in [0, 1] at or above which a texel counts as the mesh.
 * @param margin_texels How far to grow the hull, in texels of one view.
 * The shader samples distant views from mips that blur the edge outward, so this should cover the blur of the mips a visible fill cost still justifies.
 * @param max_vertices The most vertices the polygon may have, at least 3.
 *
 * @return The polygon's corners in quad coordinates, counter-clockwise in those coordinates, or empty if no texel is opaque, the sizes are inconsistent or @p alpha is too small.
 */
[[nodiscard]] auto fit_impostor_hull(std::span<const std::uint8_t> alpha, std::uint32_t width, std::uint32_t height, std::uint32_t cells_per_side, std::float_t cutoff, std::float_t margin_texels, std::uint32_t max_vertices) -> std::vector<math::vector2>;

/**
 * @brief Fits a hull to an impostor colour atlas image file, with the engine's own cell count, cutoff and vertex count.
 *
 * The margin is 0.6 of a texel of the mip two levels down, so the blurred edge of a distant view is never clipped by more than 0.6 of a screen pixel.
 *
 * @param atlas The path of the colour atlas, with the coverage in alpha.
 *
 * @return The polygon, or empty if the file can not be decoded or shows nothing.
 */
[[nodiscard]] auto fit_impostor_hull(const std::filesystem::path& atlas) -> std::vector<math::vector2>;

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_IMPOSTOR_HULL_HPP_
