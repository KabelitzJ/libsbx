// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_TILE_BAKE_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_TILE_BAKE_HPP_

#include <cstdint>
#include <span>
#include <vector>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/volume.hpp>

#include <libsbx/physics/nav/bake_arena.hpp>
#include <libsbx/physics/nav/heightfield.hpp>
#include <libsbx/physics/nav/nav_geometry.hpp>
#include <libsbx/physics/nav/nav_obstacle.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

/** @brief Where the tiles sit in the world and how large each is, in cells of the whole map. */
struct tile_layout {
  math::vector3 origin{};
  std::float_t height_min{0.0f};
  std::float_t height_max{0.0f};
  std::int32_t width{0};
  std::int32_t depth{0};
  std::int32_t tile_cells{0};
  std::int32_t border{0};
  std::int32_t tiles_x{0};
  std::int32_t tiles_z{0};
}; // struct tile_layout

/** @brief Everything one worker reuses from tile to tile. */
struct tile_scratch {
  bake_arena arena{};
  std::vector<std::uint32_t> indices{};
  std::vector<std::uint8_t> areas{};
}; // struct tile_scratch

struct tile_bake_result {
  nav_tile tile{};
  bool failed{false};
}; // struct tile_bake_result

/**
 * @brief Works out the tile grid that a bake of these triangles uses.
 *
 * The same triangles and config always give the same layout, so a tile can be rebaked later without storing the layout.
 *
 * @param cfg The bake config.
 * @param vertices The walkable triangle vertices.
 * @param bounds Receives the padded bounds of the triangles.
 * @param layout Receives the layout.
 *
 * @return False if the triangles are empty or need more tiles than a reference can address.
 */
[[nodiscard]] auto make_tile_layout(const config& cfg, std::span<const math::vector3> vertices, math::volume& bounds, tile_layout& layout) -> bool;

/**
 * @brief The range of tiles whose bake area, border included, a triangle touches.
 *
 * @param layout The tile layout.
 * @param cell_size Cell size of the config in meters.
 * @param vertices The triangle vertices.
 * @param indices The triangle indices, three per triangle.
 * @param triangle The triangle number.
 * @param x0 Receives the first tile column.
 * @param x1 Receives the last tile column.
 * @param z0 Receives the first tile row.
 * @param z1 Receives the last tile row.
 */
auto triangle_tile_range(const tile_layout& layout, std::float_t cell_size, std::span<const math::vector3> vertices, std::span<const std::uint32_t> indices, std::size_t triangle, std::int32_t& x0, std::int32_t& x1, std::int32_t& z0, std::int32_t& z1) -> void;

/**
 * @brief The range of tiles whose bake area, border included, a world space box touches.
 *
 * @param layout The tile layout.
 * @param cell_size Cell size of the config in meters.
 * @param min The low corner of the box.
 * @param max The high corner of the box.
 * @param x0 Receives the first tile column.
 * @param x1 Receives the last tile column.
 * @param z0 Receives the first tile row.
 * @param z1 Receives the last tile row.
 */
auto box_tile_range(const tile_layout& layout, std::float_t cell_size, const math::vector3& min, const math::vector3& max, std::int32_t& x0, std::int32_t& x1, std::int32_t& z0, std::int32_t& z1) -> void;

/**
 * @brief Collects the triangles that touch the bake area of one tile.
 *
 * @param layout The tile layout.
 * @param cell_size Cell size of the config in meters.
 * @param vertices The triangle vertices.
 * @param indices The triangle indices, three per triangle.
 * @param tile_x The tile column.
 * @param tile_z The tile row.
 * @param triangles Cleared, then filled with triangle numbers.
 */
auto collect_tile_triangles(const tile_layout& layout, std::float_t cell_size, std::span<const math::vector3> vertices, std::span<const std::uint32_t> indices, std::int32_t tile_x, std::int32_t tile_z, std::vector<std::uint32_t>& triangles) -> void;

/**
 * @brief Bakes one tile.
 *
 * @param cfg The bake config.
 * @param layout The tile layout.
 * @param vertices The triangle vertices.
 * @param triangle_indices The triangle indices, three per triangle.
 * @param triangle_areas The area of each triangle, or empty for all walkable.
 * @param triangles The triangle numbers that touch the tile.
 * @param obstacles The obstacles that carve the walkable surface before agents are kept away from walls.
 * @param regions The area regions, sorted by priority with the lowest first, applied before the obstacles.
 * @param tile_x The tile column.
 * @param tile_z The tile row.
 * @param scratch The worker's reusable memory.
 *
 * @return The tile. It has no polygons if nothing walkable is left, and failed is set if a step gave up.
 */
[[nodiscard]] auto bake_tile(const config& cfg, const tile_layout& layout, std::span<const math::vector3> vertices, std::span<const std::uint32_t> triangle_indices, std::span<const std::uint8_t> triangle_areas, std::span<const std::uint32_t> triangles, std::span<const nav_obstacle> obstacles, std::span<const nav_area_region> regions, std::int32_t tile_x, std::int32_t tile_z, tile_scratch& scratch) -> tile_bake_result;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_TILE_BAKE_HPP_
