// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/terrain/heightmap.hpp>

#include <libsbx/terrain/terrain_chunking.hpp>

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

// The area a level's upward triangles cover seen from above, and whether any triangle faces down.
auto covered_area(const terrain::terrain_mesh_data& data, std::uint32_t offset, std::uint32_t count, bool& has_downward) -> std::float_t {
  auto area = 0.0f;

  for (auto index = offset; index < offset + count; index += 3u) {
    const auto& a = data.vertices[data.indices[index]].position;
    const auto& b = data.vertices[data.indices[index + 1u]].position;
    const auto& c = data.vertices[data.indices[index + 2u]].position;

    const auto up = (b.z() - a.z()) * (c.x() - a.x()) - (b.x() - a.x()) * (c.z() - a.z());

    has_downward = has_downward || up < -0.001f;
    area += up * 0.5f;
  }

  return area;
}

TEST(terrain_chunking, chunk_count_covers_every_cell) {
  EXPECT_EQ(terrain::terrain_chunk_count(1u), 0u);
  EXPECT_EQ(terrain::terrain_chunk_count(2u), 1u);
  EXPECT_EQ(terrain::terrain_chunk_count(65u), 1u);
  EXPECT_EQ(terrain::terrain_chunk_count(66u), 2u);
}

TEST(terrain_chunking, every_level_covers_the_chunk_and_faces_up) {
  // 100 cells along X: a full chunk and one of 36 cells, which the coarser strides don't divide.
  const auto map = make_hills(101u, 65u);

  for (auto chunk_x = std::uint32_t{0u}; chunk_x < 2u; ++chunk_x) {
    const auto data = terrain::build_terrain_chunk(map, chunk_x, 0u, {});
    const auto& submesh = data.submeshes.front();
    const auto expected = (chunk_x == 0u ? 64.0f : 36.0f) * 64.0f * 4.0f;

    auto has_downward = false;

    EXPECT_NEAR(covered_area(data, submesh.index_offset, submesh.index_count, has_downward), expected, 0.5f);

    auto previous_error = 0.0f;

    EXPECT_EQ(submesh.lods.size(), 4u);

    for (const auto& lod : submesh.lods) {
      EXPECT_NEAR(covered_area(data, lod.index_offset, lod.index_count, has_downward), expected, 0.5f);
      EXPECT_GE(lod.error, previous_error);

      previous_error = lod.error;
    }

    EXPECT_FALSE(has_downward);
    EXPECT_GT(previous_error, 0.0f);
  }
}

TEST(terrain_chunking, neighbors_share_positions_and_normals_on_their_border) {
  const auto map = make_hills(129u, 65u);

  const auto left = terrain::build_terrain_chunk(map, 0u, 0u, {});
  const auto right = terrain::build_terrain_chunk(map, 1u, 0u, {});

  for (auto z = std::size_t{0u}; z <= 64u; ++z) {
    const auto& a = left.vertices[z * 65u + 64u];
    const auto& b = right.vertices[z * 65u];

    EXPECT_NEAR((a.position - b.position).length(), 0.0f, 0.0001f);
    EXPECT_NEAR((a.normal - b.normal).length(), 0.0f, 0.0001f);
  }
}

TEST(terrain_chunking, flat_ground_has_no_level_error) {
  const auto map = physics::heightmap{65u, 65u, 1.0f, std::vector<std::float_t>(65u * 65u, 3.0f)};
  const auto data = terrain::build_terrain_chunk(map, 0u, 0u, {});

  for (const auto& lod : data.submeshes.front().lods) {
    EXPECT_FLOAT_EQ(lod.error, 0.0f);
  }
}

TEST(heightmap, with_region_replaces_only_the_rectangle) {
  const auto map = physics::heightmap{4u, 3u, 1.0f, std::vector<std::float_t>(12u, 0.0f)};
  const auto heights = std::vector<std::float_t>{1.0f, 2.0f, 3.0f, 4.0f};
  const auto edited = map.with_region(2u, 1u, 2u, 2u, heights);

  EXPECT_FLOAT_EQ(edited.height_at(2u, 1u), 1.0f);
  EXPECT_FLOAT_EQ(edited.height_at(3u, 1u), 2.0f);
  EXPECT_FLOAT_EQ(edited.height_at(2u, 2u), 3.0f);
  EXPECT_FLOAT_EQ(edited.height_at(3u, 2u), 4.0f);
  EXPECT_FLOAT_EQ(edited.height_at(1u, 1u), 0.0f);
  EXPECT_FLOAT_EQ(edited.height_at(2u, 0u), 0.0f);
  EXPECT_FLOAT_EQ(map.height_at(2u, 1u), 0.0f);

  EXPECT_FALSE(map.contains_region(3u, 0u, 2u, 1u));
  EXPECT_FALSE(map.contains_region(0u, 0u, 0u, 1u));
  EXPECT_TRUE(map.contains_region(0u, 0u, 4u, 3u));
}
