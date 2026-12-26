// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/terrain/heightmap.hpp>

#include <libsbx/terrain/terrain_chunking.hpp>
#include <libsbx/terrain/terrain_quadtree.hpp>

namespace terrain = sbx::terrain;
namespace physics = sbx::physics;
namespace math = sbx::math;

auto make_hills(std::uint32_t width, std::uint32_t depth) -> physics::heightmap {
  auto heights = std::vector<std::float_t>{};

  for (auto z = std::uint32_t{0u}; z < depth; ++z) {
    for (auto x = std::uint32_t{0u}; x < width; ++x) {
      heights.push_back(5.0f * std::sin(static_cast<std::float_t>(x) * 0.3f) + 3.0f * std::cos(static_cast<std::float_t>(z) * 0.2f));
    }
  }

  return physics::heightmap{width, depth, 2.0f, std::move(heights)};
}

// The area a mesh's triangles cover seen from above, and whether any of them faces down.
auto covered_area(const terrain::terrain_mesh_data& data, bool& has_downward) -> std::float_t {
  auto area = 0.0f;

  for (auto index = std::size_t{0u}; index < data.indices.size(); index += 3u) {
    const auto& a = data.vertices[data.indices[index]].position;
    const auto& b = data.vertices[data.indices[index + 1u]].position;
    const auto& c = data.vertices[data.indices[index + 2u]].position;

    const auto up = (b.z() - a.z()) * (c.x() - a.x()) - (b.x() - a.x()) * (c.z() - a.z());

    has_downward = has_downward || up < -0.001f;
    area += up * 0.5f;
  }

  return area;
}

// The chosen level over each finest tile, checking that every one is covered exactly once.
auto level_grid(const terrain::terrain_quadtree& quadtree, const std::vector<terrain::terrain_tile_id>& tiles) -> std::vector<std::uint32_t> {
  const auto columns = quadtree.count_x(0u);
  const auto rows = quadtree.count_z(0u);

  auto levels = std::vector<std::uint32_t>(columns * rows, 0xFFFFFFFFu);

  for (const auto& tile : tiles) {
    for (auto z = tile.z << tile.level; z < std::min((tile.z + 1u) << tile.level, rows); ++z) {
      for (auto x = tile.x << tile.level; x < std::min((tile.x + 1u) << tile.level, columns); ++x) {
        EXPECT_EQ(levels[z * columns + x], 0xFFFFFFFFu);

        levels[z * columns + x] = tile.level;
      }
    }
  }

  return levels;
}

TEST(terrain_tiles, count_covers_every_cell) {
  EXPECT_EQ(terrain::terrain_tile_count(1u), 0u);
  EXPECT_EQ(terrain::terrain_tile_count(2u), 1u);
  EXPECT_EQ(terrain::terrain_tile_count(65u), 1u);
  EXPECT_EQ(terrain::terrain_tile_count(66u), 2u);
  EXPECT_EQ(terrain::terrain_tile_count(129u, 1u), 1u);
  EXPECT_EQ(terrain::terrain_tile_count(130u, 1u), 2u);
}

TEST(terrain_tiles, every_level_covers_the_terrain_and_faces_up) {
  // 301 x 200 samples: 300 x 199 cells, which the coarser levels don't divide.
  const auto map = make_hills(301u, 200u);
  const auto quadtree = terrain::terrain_quadtree{map};

  EXPECT_EQ(quadtree.level_count(), 4u);

  for (auto level = std::uint32_t{0u}; level < quadtree.level_count(); ++level) {
    auto area = 0.0f;
    auto has_downward = false;

    for (auto z = std::uint32_t{0u}; z < quadtree.count_z(level); ++z) {
      for (auto x = std::uint32_t{0u}; x < quadtree.count_x(level); ++x) {
        area += covered_area(terrain::build_terrain_tile(map, terrain::terrain_tile_id{level, x, z}, 1.0f, {}), has_downward);
      }
    }

    EXPECT_NEAR(area, 300.0f * 199.0f * 4.0f, 5.0f);
    EXPECT_FALSE(has_downward);
  }
}

TEST(terrain_tiles, neighbors_share_positions_and_normals_on_their_border) {
  const auto map = make_hills(257u, 129u);

  const auto fine = terrain::build_terrain_tile(map, terrain::terrain_tile_id{0u, 1u, 0u}, 1.0f, {});
  const auto same = terrain::build_terrain_tile(map, terrain::terrain_tile_id{0u, 2u, 0u}, 1.0f, {});
  const auto coarse = terrain::build_terrain_tile(map, terrain::terrain_tile_id{1u, 1u, 0u}, 1.0f, {});

  for (auto z = std::size_t{0u}; z <= 64u; ++z) {
    const auto& a = fine.vertices[z * 65u + 64u];
    const auto& b = same.vertices[z * 65u];

    EXPECT_NEAR((a.position - b.position).length(), 0.0f, 0.0001f);
    EXPECT_NEAR((a.normal - b.normal).length(), 0.0f, 0.0001f);

    if (z % 2u == 0u) {
      const auto& c = coarse.vertices[z / 2u * 65u];

      EXPECT_NEAR((a.position - c.position).length(), 0.0f, 0.0001f);
      EXPECT_NEAR((a.normal - c.normal).length(), 0.0f, 0.0001f);
    }
  }
}

TEST(terrain_quadtree, errors_grow_with_the_level_and_vanish_on_flat_ground) {
  const auto hills = make_hills(301u, 200u);
  auto quadtree = terrain::terrain_quadtree{hills};

  EXPECT_EQ(quadtree.update(hills).size(), quadtree.tile_count());
  EXPECT_TRUE(quadtree.update(hills).empty());

  EXPECT_FLOAT_EQ(quadtree.error_of(terrain::terrain_tile_id{0u, 1u, 1u}), 0.0f);
  EXPECT_GT(quadtree.error_of(terrain::terrain_tile_id{1u, 0u, 0u}), 0.0f);
  EXPECT_GE(quadtree.error_of(terrain::terrain_tile_id{2u, 0u, 0u}), quadtree.error_of(terrain::terrain_tile_id{1u, 0u, 0u}));

  const auto flat = physics::heightmap{301u, 200u, 1.0f, std::vector<std::float_t>(301u * 200u, 3.0f)};
  auto flat_quadtree = terrain::terrain_quadtree{flat};
  flat_quadtree.update(flat);

  const auto views = std::vector<terrain::terrain_view>{{.position = math::vector3{0.0f, 4.0f, 0.0f}, .tolerance = 0.001f}};

  EXPECT_EQ(flat_quadtree.select(views).size(), 1u);
}

TEST(terrain_quadtree, skirts_close_the_gap_between_levels) {
  const auto map = make_hills(257u, 129u);
  auto quadtree = terrain::terrain_quadtree{map};
  quadtree.update(map);

  // The two tiles meet at sample 128 along X.
  const auto depth = std::min(quadtree.skirt_depth_of(terrain::terrain_tile_id{0u, 1u, 0u}), quadtree.skirt_depth_of(terrain::terrain_tile_id{1u, 1u, 0u}));

  for (auto z = std::uint32_t{1u}; z < 64u; z += 2u) {
    const auto coarse_height = (map.height_at(128u, z - 1u) + map.height_at(128u, z + 1u)) * 0.5f;

    EXPECT_LE(std::abs(map.height_at(128u, z) - coarse_height), depth);
  }
}

TEST(terrain_quadtree, selection_covers_the_terrain_once_with_balanced_neighbors) {
  const auto map = make_hills(1001u, 801u);
  auto quadtree = terrain::terrain_quadtree{map};
  quadtree.update(map);

  EXPECT_EQ(quadtree.select({}).size(), 1u);

  const auto views = std::vector<terrain::terrain_view>{{.position = math::vector3{-900.0f, 10.0f, -700.0f}, .tolerance = 0.02f}};
  const auto levels = level_grid(quadtree, quadtree.select(views));

  const auto columns = quadtree.count_x(0u);
  const auto rows = quadtree.count_z(0u);

  EXPECT_EQ(levels.front(), 0u);
  EXPECT_GT(levels.back(), 0u);

  for (auto z = std::uint32_t{0u}; z < rows; ++z) {
    for (auto x = std::uint32_t{0u}; x < columns; ++x) {
      const auto level = levels[z * columns + x];

      ASSERT_NE(level, 0xFFFFFFFFu);

      if (x > 0u) {
        const auto other = levels[z * columns + x - 1u];

        EXPECT_LE(std::max(level, other) - std::min(level, other), 1u);
      }

      if (z > 0u) {
        const auto other = levels[(z - 1u) * columns + x];

        EXPECT_LE(std::max(level, other) - std::min(level, other), 1u);
      }
    }
  }
}

TEST(terrain_quadtree, an_edit_updates_only_the_tiles_that_show_it) {
  const auto map = make_hills(257u, 257u);
  auto quadtree = terrain::terrain_quadtree{map};
  quadtree.update(map);

  // Sample 64 is on the border of the first two tiles along X.
  quadtree.mark_dirty(64u, 10u, 1u, 1u);

  const auto updated = quadtree.update(map);
  const auto expected = std::vector<terrain::terrain_tile_id>{{0u, 0u, 0u}, {0u, 1u, 0u}, {1u, 0u, 0u}, {2u, 0u, 0u}};

  EXPECT_EQ(updated, expected);
}

TEST(heightmap, set_region_replaces_only_the_rectangle) {
  auto map = physics::heightmap{4u, 3u, 1.0f, std::vector<std::float_t>(12u, 0.0f)};
  const auto heights = std::vector<std::float_t>{1.0f, 2.0f, 3.0f, 4.0f};

  map.set_region(2u, 1u, 2u, 2u, heights);

  EXPECT_FLOAT_EQ(map.height_at(2u, 1u), 1.0f);
  EXPECT_FLOAT_EQ(map.height_at(3u, 1u), 2.0f);
  EXPECT_FLOAT_EQ(map.height_at(2u, 2u), 3.0f);
  EXPECT_FLOAT_EQ(map.height_at(3u, 2u), 4.0f);
  EXPECT_FLOAT_EQ(map.height_at(1u, 1u), 0.0f);
  EXPECT_FLOAT_EQ(map.height_at(2u, 0u), 0.0f);

  EXPECT_FALSE(map.contains_region(3u, 0u, 2u, 1u));
  EXPECT_FALSE(map.contains_region(0u, 0u, 0u, 1u));
  EXPECT_TRUE(map.contains_region(0u, 0u, 4u, 3u));
}
