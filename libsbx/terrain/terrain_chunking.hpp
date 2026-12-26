// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TERRAIN_TERRAIN_CHUNKING_HPP_
#define LIBSBX_TERRAIN_TERRAIN_CHUNKING_HPP_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/volume.hpp>

#include <libsbx/assets/mesh.hpp>
#include <libsbx/assets/material.hpp>

#include <libsbx/physics/terrain/heightmap.hpp>

namespace sbx::terrain {

/** @brief Quads along each side of a terrain tile. The last tile of a row or column holds the remainder. */
inline constexpr auto terrain_tile_cells = std::uint32_t{64u};

/**
 * @brief One square of the terrain at one detail level.
 *
 * A quad of level n spans 2^n heightmap cells, so a tile covers the area of up to four tiles of the level below.
 */
struct terrain_tile_id {
  std::uint32_t level{0u};
  std::uint32_t x{0u};
  std::uint32_t z{0u};

  /**
   * @brief Compares two tiles.
   *
   * @param lhs The first tile.
   * @param rhs The second tile.
   *
   * @return True if both are the same square at the same level.
   */
  [[nodiscard]] friend auto operator==(const terrain_tile_id& lhs, const terrain_tile_id& rhs) noexcept -> bool = default;
}; // struct terrain_tile_id

/** @brief CPU-side mesh of one terrain tile. */
struct terrain_mesh_data {
  std::vector<assets::vertex> vertices{};
  std::vector<std::uint32_t> indices{};
  std::vector<assets::mesh::submesh> submeshes{};
  math::volume bounds{};
}; // struct terrain_mesh_data

/**
 * @brief Tiles needed to cover a number of samples along one axis.
 *
 * @param samples Height samples along the axis.
 * @param level Detail level of the tiles.
 *
 * @return The tile count, 0 for fewer than two samples.
 */
[[nodiscard]] inline auto terrain_tile_count(std::uint32_t samples, std::uint32_t level = 0u) -> std::uint32_t {
  return samples < 2u ? 0u : (samples - 2u) / (terrain_tile_cells << level) + 1u;
}

/**
 * @brief The heightmap lines a tile has vertices on along one axis.
 *
 * @param tile Tile along the axis, below terrain_tile_count(samples, level).
 * @param level Detail level of the tile.
 * @param samples Height samples along the axis.
 *
 * @return Every 2^level-th line of the tile plus its last one, so every level reaches the terrain's edge.
 */
[[nodiscard]] inline auto terrain_tile_lines(std::uint32_t tile, std::uint32_t level, std::uint32_t samples) -> std::vector<std::uint32_t> {
  const auto stride = std::uint32_t{1u} << level;
  const auto first = tile * (terrain_tile_cells << level);
  const auto last = std::min(first + (terrain_tile_cells << level), samples - 1u);

  auto lines = std::vector<std::uint32_t>{};
  lines.reserve(terrain_tile_cells + 1u);

  for (auto line = first; line < last; line += stride) {
    lines.push_back(line);
  }

  lines.push_back(last);

  return lines;
}

/**
 * @brief Builds the mesh of one terrain tile.
 *
 * The tile's edge has a skirt, a strip hanging down from it, which closes the gap to a neighbor at another level.
 *
 * @param map The heights.
 * @param id The tile.
 * @param skirt_depth How far the skirt hangs down, in world units.
 * @param material Material of the tile's only submesh.
 *
 * @return The mesh, in world space.
 */
[[nodiscard]] inline auto build_terrain_tile(const physics::heightmap& map, const terrain_tile_id& id, std::float_t skirt_depth, const assets::material_handle& material) -> terrain_mesh_data {
  const auto lines_x = terrain_tile_lines(id.x, id.level, map.width());
  const auto lines_z = terrain_tile_lines(id.z, id.level, map.depth());
  const auto cells_x = static_cast<std::uint32_t>(lines_x.size()) - 1u;
  const auto cells_z = static_cast<std::uint32_t>(lines_z.size()) - 1u;
  const auto perimeter = 2u * (cells_x + cells_z);

  const auto extent = map.half_extent();
  const auto cell_size = map.cell_size();

  const auto grid_index = [&](std::uint32_t x, std::uint32_t z) {
    return z * (cells_x + 1u) + x;
  };

  auto data = terrain_mesh_data{};
  data.vertices.reserve(static_cast<std::size_t>(cells_x + 1u) * (cells_z + 1u) + perimeter);
  data.indices.reserve(6u * (static_cast<std::size_t>(cells_x) * cells_z + perimeter));

  for (const auto map_z : lines_z) {
    for (const auto map_x : lines_x) {
      // One heightmap cell to each side at every level, so shading matches across tile borders.
      const auto left = map.height_at(map_x == 0u ? 0u : map_x - 1u, map_z);
      const auto right = map.height_at(std::min(map_x + 1u, map.width() - 1u), map_z);
      const auto back = map.height_at(map_x, map_z == 0u ? 0u : map_z - 1u);
      const auto front = map.height_at(map_x, std::min(map_z + 1u, map.depth() - 1u));

      const auto position = math::vector3{static_cast<std::float_t>(map_x) * cell_size - extent.x(), map.height_at(map_x, map_z), static_cast<std::float_t>(map_z) * cell_size - extent.y()};
      const auto normal = math::vector3::normalized(math::vector3{left - right, 2.0f * cell_size, back - front});
      const auto uv = math::vector2{static_cast<std::float_t>(map_x) / static_cast<std::float_t>(map.width() - 1u), static_cast<std::float_t>(map_z) / static_cast<std::float_t>(map.depth() - 1u)};

      data.vertices.push_back(assets::vertex{position, normal, uv, math::vector4{1.0f, 0.0f, 0.0f, 1.0f}});
      data.bounds.include(position);
    }
  }

  // The tile's edge in one loop: along +X, +Z, -X, then -Z.
  const auto edge_index = [&](std::uint32_t index) -> std::uint32_t {
    if (index < cells_x) {
      return grid_index(index, 0u);
    }

    if (index < cells_x + cells_z) {
      return grid_index(cells_x, index - cells_x);
    }

    if (index < 2u * cells_x + cells_z) {
      return grid_index(2u * cells_x + cells_z - index, cells_z);
    }

    return grid_index(0u, perimeter - index);
  };

  const auto skirt_start = static_cast<std::uint32_t>(data.vertices.size());

  for (auto index = std::uint32_t{0u}; index < perimeter; ++index) {
    auto vertex = data.vertices[edge_index(index)];
    vertex.position.y() -= skirt_depth;

    data.bounds.include(vertex.position);
    data.vertices.push_back(vertex);
  }

  for (auto z = std::uint32_t{0u}; z < cells_z; ++z) {
    for (auto x = std::uint32_t{0u}; x < cells_x; ++x) {
      const auto i00 = grid_index(x, z);
      const auto i10 = grid_index(x + 1u, z);
      const auto i01 = grid_index(x, z + 1u);
      const auto i11 = grid_index(x + 1u, z + 1u);

      data.indices.insert(data.indices.end(), {i00, i01, i10, i10, i01, i11});
    }
  }

  for (auto index = std::uint32_t{0u}; index < perimeter; ++index) {
    const auto next = (index + 1u) % perimeter;

    const auto top = edge_index(index);
    const auto next_top = edge_index(next);
    const auto bottom = skirt_start + index;
    const auto next_bottom = skirt_start + next;

    data.indices.insert(data.indices.end(), {top, next_top, bottom, next_top, next_bottom, bottom});
  }

  data.submeshes.push_back(assets::mesh::submesh{0u, static_cast<std::uint32_t>(data.indices.size()), data.bounds, material});

  return data;
}

} // namespace sbx::terrain

#endif // LIBSBX_TERRAIN_TERRAIN_CHUNKING_HPP_
