// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TERRAIN_TERRAIN_CHUNKING_HPP_
#define LIBSBX_TERRAIN_TERRAIN_CHUNKING_HPP_

#include <algorithm>
#include <array>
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

/** @brief Cells along each side of a terrain chunk. The last chunk of a row or column holds the remainder. */
inline constexpr auto terrain_chunk_cells = std::uint32_t{64u};

/** @brief Cells one quad of each coarser level spans; the renderer draws at most four levels beyond the full one. */
inline constexpr auto terrain_lod_strides = std::array<std::uint32_t, 4u>{2u, 4u, 8u, 16u};

/** @brief CPU-side mesh of one terrain chunk. */
struct terrain_mesh_data {
  std::vector<assets::vertex> vertices{};
  std::vector<std::uint32_t> indices{};
  std::vector<assets::mesh::submesh> submeshes{};
  math::volume bounds{};
}; // struct terrain_mesh_data

/**
 * @brief Chunks needed to cover a number of samples along one axis.
 *
 * @param samples Height samples along the axis.
 *
 * @return The chunk count, 0 for fewer than two samples.
 */
[[nodiscard]] inline auto terrain_chunk_count(std::uint32_t samples) -> std::uint32_t {
  return samples < 2u ? 0u : (samples - 2u) / terrain_chunk_cells + 1u;
}

/**
 * @brief The grid lines a detail level keeps along one side of a chunk.
 *
 * @param cells Cells along the side.
 * @param stride Cells between two kept lines.
 *
 * @return Every stride-th line plus the last one, so every level reaches the chunk's edge.
 */
[[nodiscard]] inline auto terrain_lod_lines(std::uint32_t cells, std::uint32_t stride) -> std::vector<std::uint32_t> {
  auto lines = std::vector<std::uint32_t>{};

  for (auto line = std::uint32_t{0u}; line < cells; line += stride) {
    lines.push_back(line);
  }

  lines.push_back(cells);

  return lines;
}

/**
 * @brief Builds the mesh of one terrain chunk with its coarser detail levels.
 *
 * Every level indexes the same vertices.
 * Each level also has a skirt, a strip hanging down from the chunk's edge, which closes the gap to a neighbor drawn at another level.
 *
 * @param map The heights.
 * @param chunk_x Chunk along X, below terrain_chunk_count(map.width()).
 * @param chunk_z Chunk along Z, below terrain_chunk_count(map.depth()).
 * @param material Material of the chunk's only submesh.
 *
 * @return The mesh, in world space.
 */
[[nodiscard]] inline auto build_terrain_chunk(const physics::heightmap& map, std::uint32_t chunk_x, std::uint32_t chunk_z, const assets::material_handle& material) -> terrain_mesh_data {
  const auto first_x = chunk_x * terrain_chunk_cells;
  const auto first_z = chunk_z * terrain_chunk_cells;
  const auto cells_x = std::min(terrain_chunk_cells, map.width() - 1u - first_x);
  const auto cells_z = std::min(terrain_chunk_cells, map.depth() - 1u - first_z);

  const auto extent = map.half_extent();
  const auto cell_size = map.cell_size();

  const auto height = [&](std::uint32_t x, std::uint32_t z) {
    return map.height_at(first_x + x, first_z + z);
  };

  const auto grid_index = [&](std::uint32_t x, std::uint32_t z) {
    return z * (cells_x + 1u) + x;
  };

  auto data = terrain_mesh_data{};
  data.vertices.reserve(static_cast<std::size_t>(cells_x + 1u) * (cells_z + 1u) + 2u * (cells_x + cells_z));

  for (auto z = std::uint32_t{0u}; z <= cells_z; ++z) {
    for (auto x = std::uint32_t{0u}; x <= cells_x; ++x) {
      const auto map_x = first_x + x;
      const auto map_z = first_z + z;

      // From the whole map, not the chunk, so shading matches across chunk borders.
      const auto left = map.height_at(map_x == 0u ? 0u : map_x - 1u, map_z);
      const auto right = map.height_at(std::min(map_x + 1u, map.width() - 1u), map_z);
      const auto back = map.height_at(map_x, map_z == 0u ? 0u : map_z - 1u);
      const auto front = map.height_at(map_x, std::min(map_z + 1u, map.depth() - 1u));

      const auto position = math::vector3{static_cast<std::float_t>(map_x) * cell_size - extent.x(), height(x, z), static_cast<std::float_t>(map_z) * cell_size - extent.y()};
      const auto normal = math::vector3::normalized(math::vector3{left - right, 2.0f * cell_size, back - front});
      const auto uv = math::vector2{static_cast<std::float_t>(map_x) / static_cast<std::float_t>(map.width() - 1u), static_cast<std::float_t>(map_z) / static_cast<std::float_t>(map.depth() - 1u)};

      data.vertices.push_back(assets::vertex{position, normal, uv, math::vector4{1.0f, 0.0f, 0.0f, 1.0f}});
      data.bounds.include(position);
    }
  }

  // The largest height difference between a level's triangles and the samples they skip.
  const auto measure_error = [&](const std::vector<std::uint32_t>& lines_x, const std::vector<std::uint32_t>& lines_z) {
    auto error = 0.0f;

    for (auto row = std::size_t{0u}; row + 1u < lines_z.size(); ++row) {
      for (auto column = std::size_t{0u}; column + 1u < lines_x.size(); ++column) {
        const auto x0 = lines_x[column];
        const auto x1 = lines_x[column + 1u];
        const auto z0 = lines_z[row];
        const auto z1 = lines_z[row + 1u];

        const auto h00 = height(x0, z0);
        const auto h10 = height(x1, z0);
        const auto h01 = height(x0, z1);
        const auto h11 = height(x1, z1);

        for (auto z = z0; z <= z1; ++z) {
          for (auto x = x0; x <= x1; ++x) {
            const auto u = static_cast<std::float_t>(x - x0) / static_cast<std::float_t>(x1 - x0);
            const auto v = static_cast<std::float_t>(z - z0) / static_cast<std::float_t>(z1 - z0);
            const auto surface = u + v <= 1.0f ? h00 + (h10 - h00) * u + (h01 - h00) * v : h11 + (h01 - h11) * (1.0f - u) + (h10 - h11) * (1.0f - v);

            error = std::max(error, std::abs(height(x, z) - surface));
          }
        }
      }
    }

    return error;
  };

  struct level {
    std::vector<std::uint32_t> lines_x;
    std::vector<std::uint32_t> lines_z;
    std::float_t error;
  }; // struct level

  auto levels = std::vector<level>{};
  levels.push_back(level{terrain_lod_lines(cells_x, 1u), terrain_lod_lines(cells_z, 1u), 0.0f});

  for (const auto stride : terrain_lod_strides) {
    // A level the chunk is too small for would repeat the one before it.
    if (stride > std::max(cells_x, cells_z)) {
      break;
    }

    auto lines_x = terrain_lod_lines(cells_x, stride);
    auto lines_z = terrain_lod_lines(cells_z, stride);
    const auto error = std::max(levels.back().error, measure_error(lines_x, lines_z));

    levels.push_back(level{std::move(lines_x), std::move(lines_z), error});
  }

  // Two chunks share the samples of their common edge, so along it neither is off by more than its own largest error: twice that covers the gap.
  const auto skirt_depth = 2.0f * levels.back().error + 0.1f * cell_size;
  const auto skirt_start = static_cast<std::uint32_t>(data.vertices.size());
  const auto perimeter = 2u * (cells_x + cells_z);

  // The chunk's edge in one loop: along +X, +Z, -X, then -Z.
  const auto edge_point = [&](std::uint32_t index) -> std::pair<std::uint32_t, std::uint32_t> {
    if (index < cells_x) {
      return {index, 0u};
    }

    if (index < cells_x + cells_z) {
      return {cells_x, index - cells_x};
    }

    if (index < 2u * cells_x + cells_z) {
      return {2u * cells_x + cells_z - index, cells_z};
    }

    return {0u, perimeter - index};
  };

  for (auto index = std::uint32_t{0u}; index < perimeter; ++index) {
    const auto [x, z] = edge_point(index);

    auto vertex = data.vertices[grid_index(x, z)];
    vertex.position.y() -= skirt_depth;

    data.bounds.include(vertex.position);
    data.vertices.push_back(vertex);
  }

  const auto append_level = [&](const level& current) {
    for (auto row = std::size_t{0u}; row + 1u < current.lines_z.size(); ++row) {
      for (auto column = std::size_t{0u}; column + 1u < current.lines_x.size(); ++column) {
        const auto i00 = grid_index(current.lines_x[column], current.lines_z[row]);
        const auto i10 = grid_index(current.lines_x[column + 1u], current.lines_z[row]);
        const auto i01 = grid_index(current.lines_x[column], current.lines_z[row + 1u]);
        const auto i11 = grid_index(current.lines_x[column + 1u], current.lines_z[row + 1u]);

        data.indices.insert(data.indices.end(), {i00, i01, i10, i10, i01, i11});
      }
    }

    auto loop = std::vector<std::uint32_t>{};

    for (auto index = std::uint32_t{0u}; index < perimeter; ++index) {
      const auto [x, z] = edge_point(index);

      if (std::ranges::binary_search(current.lines_x, x) && std::ranges::binary_search(current.lines_z, z)) {
        loop.push_back(index);
      }
    }

    for (auto index = std::size_t{0u}; index < loop.size(); ++index) {
      const auto next = loop[(index + 1u) % loop.size()];
      const auto [x, z] = edge_point(loop[index]);
      const auto [next_x, next_z] = edge_point(next);

      const auto top = grid_index(x, z);
      const auto next_top = grid_index(next_x, next_z);
      const auto bottom = skirt_start + loop[index];
      const auto next_bottom = skirt_start + next;

      data.indices.insert(data.indices.end(), {top, next_top, bottom, next_top, next_bottom, bottom});
    }
  };

  append_level(levels.front());

  auto submesh = assets::mesh::submesh{0u, static_cast<std::uint32_t>(data.indices.size()), data.bounds, material};

  // The renderer reads a level's error as a fraction of the bounds' diagonal.
  const auto diagonal = data.bounds.diagonal_length();

  for (auto index = std::size_t{1u}; index < levels.size(); ++index) {
    const auto offset = static_cast<std::uint32_t>(data.indices.size());

    append_level(levels[index]);

    submesh.lods.push_back(assets::mesh::lod_level{offset, static_cast<std::uint32_t>(data.indices.size()) - offset, levels[index].error / diagonal});
  }

  data.submeshes.push_back(std::move(submesh));

  return data;
}

} // namespace sbx::terrain

#endif // LIBSBX_TERRAIN_TERRAIN_CHUNKING_HPP_
