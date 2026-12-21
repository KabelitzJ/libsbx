// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <queue>
#include <span>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <gtest/gtest.h>

#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/nav/heightfield.hpp>
#include <libsbx/physics/nav/nav_area.hpp>
#include <libsbx/physics/nav/nav_filter.hpp>
#include <libsbx/physics/nav/nav_geometry.hpp>
#include <libsbx/physics/nav/nav_obstacle.hpp>
#include <libsbx/physics/nav/nav_tile_cache.hpp>
#include <libsbx/physics/nav/path_follow.hpp>
#include <libsbx/physics/nav/navmesh.hpp>
#include <libsbx/physics/nav/navmesh_builder.hpp>
#include <libsbx/physics/nav/navmesh_io.hpp>
#include <libsbx/physics/nav/navmesh_query.hpp>

namespace math = sbx::math;
namespace physics = sbx::physics;

static constexpr auto cell_extent = 10.0f;

static auto cell_is_open(std::int32_t x, std::int32_t z, std::int32_t width, std::int32_t depth, const std::vector<bool>& blocked) -> bool {
  return x >= 0 && z >= 0 && x < width && z < depth && !blocked[static_cast<std::size_t>(z * width + x)];
}

// A width by depth grid of 10 m squares, one polygon per open cell, in row order, linked to the open cells next to them.
static auto make_grid_mesh(std::int32_t width, std::int32_t depth, const std::vector<bool>& blocked) -> physics::navmesh {
  auto tile = physics::nav_tile{};
  tile.max_verts_per_poly = 4u;

  auto index_of = std::vector<std::int32_t>(static_cast<std::size_t>(width * depth), -1);

  for (auto z = std::int32_t{0}; z < depth; ++z) {
    for (auto x = std::int32_t{0}; x < width; ++x) {
      if (cell_is_open(x, z, width, depth, blocked)) {
        index_of[static_cast<std::size_t>(z * width + x)] = static_cast<std::int32_t>(tile.poly_vert_counts.size());

        const auto base = static_cast<std::uint16_t>(tile.verts.size());
        const auto min_x = static_cast<std::float_t>(x) * cell_extent;
        const auto min_z = static_cast<std::float_t>(z) * cell_extent;

        tile.verts.push_back(math::vector3{min_x, 0.0f, min_z});
        tile.verts.push_back(math::vector3{min_x + cell_extent, 0.0f, min_z});
        tile.verts.push_back(math::vector3{min_x + cell_extent, 0.0f, min_z + cell_extent});
        tile.verts.push_back(math::vector3{min_x, 0.0f, min_z + cell_extent});

        tile.poly_verts.insert(tile.poly_verts.end(), {base, static_cast<std::uint16_t>(base + 1u), static_cast<std::uint16_t>(base + 2u), static_cast<std::uint16_t>(base + 3u)});
        tile.poly_neighbors.insert(tile.poly_neighbors.end(), {physics::neighbor_slot::none, physics::neighbor_slot::none, physics::neighbor_slot::none, physics::neighbor_slot::none});
        tile.poly_vert_counts.push_back(4u);
        tile.poly_areas.push_back(physics::walkable_area);
        tile.poly_flags.push_back(0u);
        tile.poly_details.push_back({0u, 0u, 0u, 0u});
      }
    }
  }

  const auto link = [&](std::int32_t x, std::int32_t z, std::int32_t other_x, std::int32_t other_z, std::size_t edge) {
    if (!cell_is_open(other_x, other_z, width, depth, blocked)) {
      return;
    }

    const auto poly = static_cast<std::size_t>(index_of[static_cast<std::size_t>(z * width + x)]);
    const auto other = static_cast<std::size_t>(index_of[static_cast<std::size_t>(other_z * width + other_x)]);

    tile.poly_neighbors[poly * 4u + edge] = static_cast<std::uint16_t>(other + 1u);
  };

  for (auto z = std::int32_t{0}; z < depth; ++z) {
    for (auto x = std::int32_t{0}; x < width; ++x) {
      if (cell_is_open(x, z, width, depth, blocked)) {
        link(x, z, x, z - 1, 0u);
        link(x, z, x + 1, z, 1u);
        link(x, z, x, z + 1, 2u);
        link(x, z, x - 1, z, 3u);
      }
    }
  }

  physics::build_tile_lookup(tile);

  auto mesh = physics::navmesh{};
  mesh.walkable_climb = 0.4f;
  mesh.tiles.push_back(std::move(tile));

  return mesh;
}

static auto poly_ref(std::size_t index) -> physics::poly_reference {
  return physics::make_poly_reference(1u, 0u, static_cast<std::uint32_t>(index));
}

static auto random_unit(std::uint32_t& state) -> std::float_t {
  state = state * 1664525u + 1013904223u;

  return static_cast<std::float_t>(state >> 8u) / static_cast<std::float_t>(1u << 24u);
}

static auto scattered_blocks(std::int32_t width, std::int32_t depth, std::uint32_t seed) -> std::vector<bool> {
  auto blocked = std::vector<bool>(static_cast<std::size_t>(width * depth), false);
  auto state = seed;

  for (auto i = std::size_t{0}; i < blocked.size(); ++i) {
    blocked[i] = random_unit(state) < 0.25f;
  }

  return blocked;
}

static auto distance_xz(const math::vector3& a, const math::vector3& b) -> std::float_t {
  const auto dx = a.x() - b.x();
  const auto dz = a.z() - b.z();

  return std::sqrt(dx * dx + dz * dz);
}

// The search find_nearest_poly replaced: every polygon is measured.
static auto scan_nearest(const physics::navmesh& mesh, const math::vector3& point) -> physics::poly_reference {
  auto best = physics::null_poly_reference;
  auto best_distance = std::numeric_limits<std::float_t>::max();

  const auto& tile = mesh.tiles[0];

  for (auto poly = std::uint32_t{0}; poly < tile.poly_count(); ++poly) {
    const auto reference = physics::make_poly_reference(tile.salt, 0u, poly);
    const auto closest = physics::closest_point_on_poly(mesh, reference, point);

    auto distance = std::float_t{0.0f};

    if (closest.x() == point.x() && closest.z() == point.z()) {
      const auto vertical = std::abs(point.y() - closest.y()) - mesh.walkable_climb;
      distance = vertical > 0.0f ? vertical * vertical : 0.0f;
    } else {
      const auto dx = point.x() - closest.x();
      const auto dy = point.y() - closest.y();
      const auto dz = point.z() - closest.z();
      distance = dx * dx + dy * dy + dz * dz;
    }

    if (distance < best_distance) {
      best_distance = distance;
      best = reference;
    }
  }

  return best;
}

// The search find_path replaced, with hash maps and a priority queue.
static auto reference_path(const physics::navmesh& mesh, physics::poly_reference start, physics::poly_reference end, const math::vector3& start_pos, const math::vector3& end_pos) -> std::vector<physics::poly_reference> {
  struct entry {
    std::float_t f_score;
    physics::poly_reference reference;
  }; // struct entry

  const auto compare = [](const entry& a, const entry& b) {
    return a.f_score > b.f_score;
  };

  auto open = std::priority_queue<entry, std::vector<entry>, decltype(compare)>{compare};

  auto g_score = std::unordered_map<physics::poly_reference, std::float_t>{};
  auto came_from = std::unordered_map<physics::poly_reference, physics::poly_reference>{};
  auto node_position = std::unordered_map<physics::poly_reference, math::vector3>{};
  auto closed = std::unordered_set<physics::poly_reference>{};

  g_score[start] = 0.0f;
  node_position[start] = start_pos;
  open.push(entry{distance_xz(start_pos, end_pos), start});

  while (!open.empty()) {
    const auto current = open.top().reference;
    open.pop();

    if (current == end) {
      auto path = std::vector<physics::poly_reference>{current};

      for (auto it = came_from.find(current); it != came_from.end(); it = came_from.find(it->second)) {
        path.push_back(it->second);
      }

      std::reverse(path.begin(), path.end());

      return path;
    }

    if (closed.contains(current)) {
      continue;
    }

    closed.insert(current);

    const auto poly = physics::poly_of(mesh, current);

    for (auto edge = std::size_t{0}; edge < poly.count(); ++edge) {
      const auto neighbor = poly.neighbor(edge);

      if (neighbor == physics::null_poly_reference || closed.contains(neighbor)) {
        continue;
      }

      const auto portal = physics::poly_edge_midpoint(poly, static_cast<std::uint32_t>(edge));
      const auto tentative = g_score[current] + distance_xz(node_position[current], portal);

      const auto existing = g_score.find(neighbor);

      if (existing == g_score.end() || tentative < existing->second) {
        g_score[neighbor] = tentative;
        came_from[neighbor] = current;
        node_position[neighbor] = portal;
        open.push(entry{tentative + distance_xz(portal, end_pos), neighbor});
      }
    }
  }

  return {};
}

static auto path_cost(const physics::navmesh& mesh, const std::vector<physics::poly_reference>& path, const math::vector3& start_pos) -> std::float_t {
  auto cost = std::float_t{0.0f};
  auto position = start_pos;

  for (auto i = std::size_t{0}; i + 1u < path.size(); ++i) {
    const auto poly = physics::poly_of(mesh, path[i]);

    for (auto edge = std::size_t{0}; edge < poly.count(); ++edge) {
      if (poly.neighbor(edge) == path[i + 1u]) {
        const auto portal = physics::poly_edge_midpoint(poly, static_cast<std::uint32_t>(edge));

        cost += distance_xz(position, portal);
        position = portal;

        break;
      }
    }
  }

  return cost;
}

TEST(nav_query_test, references_round_trip_and_null_is_never_valid) {
  const auto reference = physics::make_poly_reference(7u, 300u, 70000u);

  EXPECT_EQ(physics::poly_reference_salt(reference), 7u);
  EXPECT_EQ(physics::poly_reference_tile(reference), 300u);
  EXPECT_EQ(physics::poly_reference_poly(reference), 70000u);

  const auto mesh = make_grid_mesh(2, 2, std::vector<bool>(4u, false));

  EXPECT_FALSE(physics::is_valid_reference(mesh, physics::null_poly_reference));
  EXPECT_TRUE(physics::is_valid_reference(mesh, poly_ref(0u)));
  EXPECT_FALSE(physics::is_valid_reference(mesh, poly_ref(4u)));
  EXPECT_FALSE(physics::is_valid_reference(mesh, physics::make_poly_reference(1u, 1u, 0u)));
}

TEST(nav_query_test, a_reference_to_a_rebuilt_tile_is_rejected) {
  auto mesh = make_grid_mesh(2, 2, std::vector<bool>(4u, false));
  const auto before = poly_ref(1u);

  ASSERT_TRUE(physics::is_valid_reference(mesh, before));

  mesh.tiles[0].salt = 2u;

  EXPECT_FALSE(physics::is_valid_reference(mesh, before));
  EXPECT_TRUE(physics::is_valid_reference(mesh, physics::make_poly_reference(2u, 0u, 1u)));

  auto result = physics::path_result{};
  physics::find_path(mesh, before, physics::make_poly_reference(2u, 0u, 3u), {5.0f, 0.0f, 5.0f}, {15.0f, 0.0f, 15.0f}, result);

  EXPECT_FALSE(result.success);
}

TEST(nav_query_test, the_nearest_polygon_matches_a_scan_of_every_polygon) {
  constexpr auto width = 14;
  constexpr auto depth = 11;

  const auto mesh = make_grid_mesh(width, depth, scattered_blocks(width, depth, 11u));
  auto state = std::uint32_t{5u};

  for (auto i = 0; i < 600; ++i) {
    const auto point = math::vector3{random_unit(state) * 190.0f - 25.0f, random_unit(state) * 2.0f - 1.0f, random_unit(state) * 160.0f - 25.0f};

    EXPECT_EQ(physics::find_nearest_poly(mesh, point), scan_nearest(mesh, point)) << "at " << point.x() << ", " << point.y() << ", " << point.z();
  }
}

TEST(nav_query_test, paths_cost_no_more_than_the_search_they_replaced) {
  constexpr auto width = 14;
  constexpr auto depth = 11;

  const auto mesh = make_grid_mesh(width, depth, scattered_blocks(width, depth, 23u));
  auto state = std::uint32_t{9u};

  auto compared = 0;
  auto result = physics::path_result{};

  for (auto i = 0; i < 200; ++i) {
    const auto start_pos = math::vector3{random_unit(state) * 140.0f, 0.0f, random_unit(state) * 110.0f};
    const auto end_pos = math::vector3{random_unit(state) * 140.0f, 0.0f, random_unit(state) * 110.0f};

    const auto start = physics::find_nearest_poly(mesh, start_pos);
    const auto end = physics::find_nearest_poly(mesh, end_pos);

    const auto expected = reference_path(mesh, start, end, start_pos, end_pos);

    physics::find_path(mesh, start, end, start_pos, end_pos, result);

    ASSERT_EQ(result.success, !expected.empty());

    if (!result.success) {
      continue;
    }

    ++compared;

    EXPECT_EQ(result.polys.front(), start);
    EXPECT_EQ(result.polys.back(), end);

    for (auto k = std::size_t{0}; k + 1u < result.polys.size(); ++k) {
      const auto poly = physics::poly_of(mesh, result.polys[k]);
      auto linked = false;

      for (auto edge = std::size_t{0}; edge < poly.count(); ++edge) {
        linked = linked || poly.neighbor(edge) == result.polys[k + 1u];
      }

      EXPECT_TRUE(linked);
    }

    EXPECT_LE(path_cost(mesh, result.polys, start_pos), path_cost(mesh, expected, start_pos) + 0.001f);
  }

  EXPECT_GT(compared, 20);
}

TEST(nav_query_test, a_search_pool_is_reused_across_calls) {
  const auto mesh = make_grid_mesh(6, 6, std::vector<bool>(36u, false));
  auto result = physics::path_result{};

  physics::find_path(mesh, poly_ref(0u), poly_ref(35u), {5.0f, 0.0f, 5.0f}, {55.0f, 0.0f, 55.0f}, result);
  const auto first = result.polys;

  physics::find_path(mesh, poly_ref(35u), poly_ref(0u), {55.0f, 0.0f, 55.0f}, {5.0f, 0.0f, 5.0f}, result);
  physics::find_path(mesh, poly_ref(0u), poly_ref(35u), {5.0f, 0.0f, 5.0f}, {55.0f, 0.0f, 55.0f}, result);

  ASSERT_TRUE(result.success);
  EXPECT_EQ(result.polys, first);
}

// One 10 m square polygon whose min corner is at (min_x, min_z), with its edges on the tile border marked as portals.
static auto make_square_tile(std::int32_t tile_x, float min_x, float min_z) -> physics::nav_tile {
  auto tile = physics::nav_tile{};
  tile.tile_x = tile_x;
  tile.max_verts_per_poly = 4u;

  tile.verts = {math::vector3{min_x, 0.0f, min_z}, math::vector3{min_x + 10.0f, 0.0f, min_z}, math::vector3{min_x + 10.0f, 0.0f, min_z + 10.0f}, math::vector3{min_x, 0.0f, min_z + 10.0f}};
  tile.poly_verts = {0u, 1u, 2u, 3u};
  tile.poly_neighbors = {physics::neighbor_slot::none, physics::neighbor_slot::none, physics::neighbor_slot::none, physics::neighbor_slot::none};
  tile.poly_vert_counts = {4u};
  tile.poly_areas = {physics::walkable_area};
  tile.poly_flags = {0u};
  tile.poly_details = {std::array<std::uint32_t, 4>{0u, 0u, 0u, 0u}};

  physics::build_tile_lookup(tile);

  return tile;
}

static auto make_two_tile_mesh(float second_min_z) -> physics::navmesh {
  auto left = make_square_tile(0, 0.0f, 0.0f);
  auto right = make_square_tile(1, 10.0f, second_min_z);

  left.poly_neighbors[1] = static_cast<std::uint16_t>(physics::neighbor_slot::portal_base + 2u);
  right.poly_neighbors[3] = static_cast<std::uint16_t>(physics::neighbor_slot::portal_base + 0u);

  auto mesh = physics::navmesh{};
  mesh.walkable_climb = 0.4f;
  mesh.tiles.push_back(std::move(left));
  mesh.tiles.push_back(std::move(right));

  physics::connect_tiles(mesh);

  return mesh;
}

TEST(nav_query_test, tiles_next_to_each_other_are_linked_across_their_border) {
  const auto mesh = make_two_tile_mesh(0.0f);

  const auto from = physics::make_poly_reference(1u, 0u, 0u);
  const auto to = physics::make_poly_reference(1u, 1u, 0u);
  const auto poly = physics::poly_of(mesh, from);

  EXPECT_TRUE(physics::edge_has_neighbor(mesh, poly, 1u));
  EXPECT_FALSE(physics::edge_has_neighbor(mesh, poly, 0u));
  EXPECT_EQ(physics::neighbor_across_edge(mesh, poly, 1u, {10.0f, 0.0f, 5.0f}), to);

  auto reached = std::vector<physics::poly_reference>{};
  physics::for_each_neighbor(mesh, poly, [&](std::size_t, physics::poly_reference neighbor) {
    reached.push_back(neighbor);
  });

  EXPECT_EQ(reached, (std::vector<physics::poly_reference>{to}));

  auto result = physics::path_result{};
  physics::find_path(mesh, from, to, {5.0f, 0.0f, 5.0f}, {15.0f, 0.0f, 5.0f}, result);

  ASSERT_TRUE(result.success);
  EXPECT_EQ(result.polys, (std::vector<physics::poly_reference>{from, to}));
}

TEST(nav_query_test, a_link_covers_only_the_part_of_the_border_the_tiles_share) {
  const auto mesh = make_two_tile_mesh(5.0f);

  const auto from = physics::make_poly_reference(1u, 0u, 0u);
  const auto to = physics::make_poly_reference(1u, 1u, 0u);

  auto left = math::vector3{};
  auto right = math::vector3{};

  ASSERT_TRUE(physics::poly_portal_points(mesh, from, to, left, right));

  EXPECT_FLOAT_EQ(left.z(), 5.0f);
  EXPECT_FLOAT_EQ(right.z(), 10.0f);
  EXPECT_FLOAT_EQ(left.x(), 10.0f);
  EXPECT_FLOAT_EQ(right.x(), 10.0f);
}

TEST(nav_query_test, a_tile_without_a_neighbour_keeps_its_border_closed) {
  auto mesh = make_two_tile_mesh(0.0f);
  mesh.tiles.pop_back();

  physics::connect_tiles(mesh);

  const auto poly = physics::poly_of(mesh, physics::make_poly_reference(1u, 0u, 0u));

  EXPECT_FALSE(physics::edge_has_neighbor(mesh, poly, 1u));
  EXPECT_EQ(physics::neighbor_across_edge(mesh, poly, 1u, {10.0f, 0.0f, 5.0f}), physics::null_poly_reference);
}

TEST(nav_query_test, a_link_to_a_rebuilt_tile_is_not_followed) {
  auto mesh = make_two_tile_mesh(0.0f);
  mesh.tiles[1].salt = 2u;

  const auto poly = physics::poly_of(mesh, physics::make_poly_reference(1u, 0u, 0u));

  EXPECT_FALSE(physics::edge_has_neighbor(mesh, poly, 1u));
}

static auto flat_plane_config() -> physics::config {
  auto cfg = physics::config{};
  cfg.cell_size = 0.5f;
  cfg.cell_height = 0.25f;
  cfg.walkable_slope_angle = 45.0f;
  cfg.walkable_height = 8;
  cfg.walkable_climb = 2;
  cfg.walkable_radius = 1;
  cfg.max_edge_length = 40;
  cfg.max_simplification_error = 1.3f;
  cfg.min_region_area = 8;
  cfg.merge_region_area = 20;
  cfg.max_verts_per_poly = 6;
  cfg.detail_sample_distance = 3.0f;
  cfg.detail_sample_max_error = 0.25f;
  cfg.border_size = cfg.walkable_radius + 3;

  return cfg;
}

// Two triangles that cover [0, size_x] by [0, size_z] at height 0 and face up.
static auto flat_plane(float size_x, float size_z, std::vector<math::vector3>& vertices, std::vector<std::uint32_t>& indices) -> void {
  vertices = {math::vector3{0.0f, 0.0f, 0.0f}, math::vector3{0.0f, 0.0f, size_z}, math::vector3{size_x, 0.0f, 0.0f}, math::vector3{size_x, 0.0f, size_z}};
  indices = {0u, 1u, 2u, 3u, 2u, 1u};
}

TEST(nav_query_test, a_tiled_bake_of_a_plane_is_connected_across_tiles) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto baked = physics::build_navmesh_from_triangles(cfg, vertices, indices);

  ASSERT_TRUE(baked.success);
  ASSERT_GT(baked.mesh.tiles.size(), 4u);

  for (auto tile_index = std::uint32_t{0}; tile_index < baked.mesh.tiles.size(); ++tile_index) {
    const auto& tile = baked.mesh.tiles[tile_index];

    for (const auto& link : tile.links) {
      ASSERT_TRUE(physics::is_valid_reference(baked.mesh, link.target));

      const auto from = physics::make_poly_reference(tile.salt, tile_index, link.poly);
      const auto back = physics::poly_of(baked.mesh, link.target).links();

      EXPECT_TRUE(std::any_of(back.begin(), back.end(), [&](const physics::nav_link& other) {
        return other.target == from;
      }));
    }
  }

  const auto start_pos = math::vector3{4.0f, 0.0f, 4.0f};
  const auto end_pos = math::vector3{56.0f, 0.0f, 36.0f};
  const auto start = physics::find_nearest_poly(baked.mesh, start_pos);
  const auto end = physics::find_nearest_poly(baked.mesh, end_pos);

  ASSERT_NE(start, physics::null_poly_reference);
  ASSERT_NE(end, physics::null_poly_reference);

  auto result = physics::path_result{};
  physics::find_path(baked.mesh, start, end, start_pos, end_pos, result);

  ASSERT_TRUE(result.success);

  auto tiles_visited = std::unordered_set<std::uint32_t>{};

  for (const auto reference : result.polys) {
    tiles_visited.insert(physics::poly_reference_tile(reference));
  }

  EXPECT_GE(tiles_visited.size(), 3u);
}

TEST(nav_query_test, a_tiled_bake_is_repeatable) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto first = physics::build_navmesh_from_triangles(cfg, vertices, indices);
  const auto second = physics::build_navmesh_from_triangles(cfg, vertices, indices);

  ASSERT_EQ(first.mesh.tiles.size(), second.mesh.tiles.size());

  for (auto i = std::size_t{0}; i < first.mesh.tiles.size(); ++i) {
    EXPECT_EQ(first.mesh.tiles[i].poly_verts, second.mesh.tiles[i].poly_verts);
    EXPECT_EQ(first.mesh.tiles[i].poly_neighbors, second.mesh.tiles[i].poly_neighbors);
    EXPECT_EQ(first.mesh.tiles[i].links.size(), second.mesh.tiles[i].links.size());
  }
}

TEST(nav_query_test, a_bake_without_a_tile_size_is_one_tile) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(30.0f, 20.0f, vertices, indices);

  const auto baked = physics::build_navmesh_from_triangles(flat_plane_config(), vertices, indices);

  ASSERT_TRUE(baked.success);
  EXPECT_EQ(baked.mesh.tiles.size(), 1u);
  EXPECT_TRUE(baked.mesh.tiles[0].links.empty());
}

static auto baked_plane_bytes(physics::nav_settings settings) -> std::string {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto baked = physics::build_navmesh_from_triangles(cfg, vertices, indices);

  auto out = std::ostringstream{std::ios::binary};
  physics::write_navmesh(out, std::span<const physics::navmesh>{&baked.mesh, 1u}, std::span<const physics::nav_settings>{&settings, 1u});

  return out.str();
}

TEST(nav_query_test, a_saved_navmesh_loads_back_the_same) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto baked = physics::build_navmesh_from_triangles(cfg, vertices, indices);
  ASSERT_TRUE(baked.success);

  auto settings = physics::nav_settings{};
  settings.agent_radius = 0.45f;
  settings.tile_size = 48.0f;

  auto out = std::ostringstream{std::ios::binary};
  physics::write_navmesh(out, std::span<const physics::navmesh>{&baked.mesh, 1u}, std::span<const physics::nav_settings>{&settings, 1u});

  const auto loaded = physics::parse_navmesh(out.str());

  ASSERT_TRUE(loaded.has_value());
  ASSERT_EQ(loaded->meshes.size(), 1u);
  ASSERT_EQ(loaded->settings.size(), 1u);
  EXPECT_FLOAT_EQ(loaded->settings[0].agent_radius, 0.45f);
  EXPECT_FLOAT_EQ(loaded->settings[0].tile_size, 48.0f);
  ASSERT_EQ(loaded->meshes[0].tiles.size(), baked.mesh.tiles.size());

  for (auto i = std::size_t{0}; i < baked.mesh.tiles.size(); ++i) {
    const auto& a = baked.mesh.tiles[i];
    const auto& b = loaded->meshes[0].tiles[i];

    EXPECT_EQ(a.tile_x, b.tile_x);
    EXPECT_EQ(a.tile_z, b.tile_z);
    EXPECT_EQ(a.poly_verts, b.poly_verts);
    EXPECT_EQ(a.poly_neighbors, b.poly_neighbors);
    EXPECT_EQ(a.links.size(), b.links.size());
    EXPECT_EQ(a.lookup_polys, b.lookup_polys);
  }

  const auto start_pos = math::vector3{4.0f, 0.0f, 4.0f};
  const auto end_pos = math::vector3{56.0f, 0.0f, 36.0f};
  auto result = physics::path_result{};
  physics::find_path(loaded->meshes[0], physics::find_nearest_poly(loaded->meshes[0], start_pos), physics::find_nearest_poly(loaded->meshes[0], end_pos), start_pos, end_pos, result);

  EXPECT_TRUE(result.success);
}

TEST(nav_query_test, a_damaged_navmesh_file_is_rejected) {
  const auto bytes = baked_plane_bytes(physics::nav_settings{});

  ASSERT_TRUE(physics::parse_navmesh(bytes).has_value());

  EXPECT_FALSE(physics::parse_navmesh(std::string_view{}).has_value());
  EXPECT_FALSE(physics::parse_navmesh(std::string_view{bytes}.substr(0u, bytes.size() / 2u)).has_value());
  EXPECT_FALSE(physics::parse_navmesh(std::string_view{bytes}.substr(0u, bytes.size() - 1u)).has_value());

  auto wrong_magic = bytes;
  wrong_magic[0] = 'X';
  EXPECT_FALSE(physics::parse_navmesh(wrong_magic).has_value());

  auto wrong_version = bytes;
  wrong_version[4] = 99;
  EXPECT_FALSE(physics::parse_navmesh(wrong_version).has_value());

  auto trailing = bytes + "x";
  EXPECT_FALSE(physics::parse_navmesh(trailing).has_value());

  for (auto offset = std::size_t{0}; offset < bytes.size(); offset += 97u) {
    auto damaged = bytes;
    damaged[offset] = static_cast<char>(damaged[offset] ^ 0x5a);

    static_cast<void>(physics::parse_navmesh(damaged));
  }
}

TEST(nav_query_test, a_navmesh_file_sits_next_to_its_scene) {
  EXPECT_EQ(physics::navmesh_path_for_scene("maps/greybox.scene"), std::filesystem::path{"maps/greybox.sbxnav"});
}

TEST(nav_query_test, measuring_a_navmesh_counts_what_it_holds) {
  const auto mesh = make_grid_mesh(3, 3, std::vector<bool>(9u, false));
  const auto stats = physics::measure_navmesh(mesh);

  EXPECT_EQ(stats.tiles, 1u);
  EXPECT_EQ(stats.polys, 9u);
  EXPECT_EQ(stats.verts, 36u);
  EXPECT_GT(stats.bytes, 0u);
}

// Game defined area ids used by the filter tests: one cheap to cross, one costly, one that a filter forbids.
static constexpr auto cheap_area = std::uint8_t{1};
static constexpr auto costly_area = std::uint8_t{2};
static constexpr auto closed_area = std::uint8_t{3};

// The cell of a 3 by 3 grid at column x and row z has polygon index z * 3 + x.
static auto set_area(physics::navmesh& mesh, std::size_t polygon, std::uint8_t area) -> void {
  mesh.tiles[0].poly_areas[polygon] = area;
}

static auto path_visits(const physics::path_result& result, std::size_t polygon) -> bool {
  return std::find(result.polys.begin(), result.polys.end(), poly_ref(polygon)) != result.polys.end();
}

TEST(nav_query_test, the_default_filter_gives_the_same_path_as_a_filter_of_ones) {
  const auto mesh = make_grid_mesh(5, 5, scattered_blocks(5, 5, 3u));

  auto filter = physics::nav_filter{};
  filter.set_area_cost(cheap_area, 1.0f);

  for (auto from = std::size_t{0}; from < mesh.tiles[0].poly_count(); ++from) {
    for (auto to = std::size_t{0}; to < mesh.tiles[0].poly_count(); ++to) {
      const auto start_pos = physics::poly_center(mesh, poly_ref(from));
      const auto end_pos = physics::poly_center(mesh, poly_ref(to));

      const auto plain = physics::find_path(mesh, poly_ref(from), poly_ref(to), start_pos, end_pos);
      const auto filtered = physics::find_path(mesh, poly_ref(from), poly_ref(to), start_pos, end_pos, filter);

      ASSERT_EQ(plain.success, filtered.success);
      EXPECT_EQ(plain.polys, filtered.polys);
    }
  }
}

TEST(nav_query_test, a_cheap_area_beats_a_shorter_route_through_a_costly_one) {
  auto mesh = make_grid_mesh(3, 3, std::vector<bool>(9u, false));

  set_area(mesh, 1u, costly_area);
  set_area(mesh, 3u, cheap_area);
  set_area(mesh, 4u, cheap_area);
  set_area(mesh, 5u, cheap_area);

  auto filter = physics::nav_filter{};
  filter.set_area_cost(costly_area, 6.0f);
  filter.set_area_cost(cheap_area, 0.3f);

  const auto start_pos = math::vector3{5.0f, 0.0f, 5.0f};
  const auto end_pos = math::vector3{25.0f, 0.0f, 5.0f};

  const auto plain = physics::find_path(mesh, poly_ref(0u), poly_ref(2u), start_pos, end_pos);
  const auto weighted = physics::find_path(mesh, poly_ref(0u), poly_ref(2u), start_pos, end_pos, filter);

  ASSERT_TRUE(plain.success);
  ASSERT_TRUE(weighted.success);
  EXPECT_TRUE(path_visits(plain, 1u));
  EXPECT_FALSE(path_visits(weighted, 1u));
  EXPECT_TRUE(path_visits(weighted, 4u));
}

TEST(nav_query_test, a_blocked_area_is_never_entered) {
  auto mesh = make_grid_mesh(3, 3, std::vector<bool>(9u, false));

  set_area(mesh, 1u, closed_area);
  set_area(mesh, 4u, closed_area);

  auto filter = physics::nav_filter{};
  filter.set_area_cost(closed_area, physics::nav_filter::blocked_cost);

  const auto start_pos = math::vector3{5.0f, 0.0f, 5.0f};
  const auto end_pos = math::vector3{25.0f, 0.0f, 5.0f};

  const auto around = physics::find_path(mesh, poly_ref(0u), poly_ref(2u), start_pos, end_pos, filter);

  ASSERT_TRUE(around.success);
  EXPECT_FALSE(path_visits(around, 1u));
  EXPECT_FALSE(path_visits(around, 4u));
  EXPECT_TRUE(path_visits(around, 7u));

  const auto into = physics::find_path(mesh, poly_ref(0u), poly_ref(1u), start_pos, {15.0f, 0.0f, 5.0f}, filter);

  EXPECT_FALSE(into.success);

  set_area(mesh, 6u, closed_area);
  set_area(mesh, 7u, closed_area);

  const auto cut_off = physics::find_path(mesh, poly_ref(0u), poly_ref(2u), start_pos, end_pos, filter);

  EXPECT_FALSE(cut_off.success);
}

TEST(nav_query_test, a_ray_stops_at_a_blocked_area_and_a_walk_does_not_enter_it) {
  auto mesh = make_grid_mesh(3, 1, std::vector<bool>(3u, false));

  set_area(mesh, 1u, closed_area);

  auto filter = physics::nav_filter{};
  filter.set_area_cost(closed_area, physics::nav_filter::blocked_cost);

  const auto plain_ray = physics::raycast(mesh, poly_ref(0u), {5.0f, 0.0f, 5.0f}, {25.0f, 0.0f, 5.0f});
  const auto filtered_ray = physics::raycast(mesh, poly_ref(0u), {5.0f, 0.0f, 5.0f}, {25.0f, 0.0f, 5.0f}, filter);

  EXPECT_GT(plain_ray.t, 1.0f);
  EXPECT_LT(filtered_ray.t, 1.0f);

  auto walk = physics::surface_move_result{};
  physics::move_along_surface(mesh, poly_ref(0u), {5.0f, 0.0f, 5.0f}, {25.0f, 0.0f, 5.0f}, walk, filter);

  EXPECT_LE(walk.position.x(), 10.001f);
  EXPECT_EQ(walk.visited, (std::vector<physics::poly_reference>{poly_ref(0u)}));
}

static auto add_quad(std::vector<math::vector3>& vertices, std::vector<std::uint32_t>& indices, std::vector<std::uint8_t>& areas, float x0, float z0, float x1, float z1, float y, std::uint8_t area) -> void {
  const auto base = static_cast<std::uint32_t>(vertices.size());

  vertices.push_back(math::vector3{x0, y, z0});
  vertices.push_back(math::vector3{x0, y, z1});
  vertices.push_back(math::vector3{x1, y, z0});
  vertices.push_back(math::vector3{x1, y, z1});

  indices.insert(indices.end(), {base, base + 1u, base + 2u, base + 3u, base + 2u, base + 1u});
  areas.resize(indices.size() / 3u, physics::no_area_override);
  areas[areas.size() - 1u] = area;
  areas[areas.size() - 2u] = area;
}

static auto area_at(const physics::navmesh& mesh, const math::vector3& point) -> std::uint8_t {
  return physics::poly_of(mesh, physics::find_nearest_poly(mesh, point)).area();
}

TEST(nav_query_test, an_area_collider_paints_the_ground_under_it_and_a_blocked_one_cuts_it_out) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto areas = std::vector<std::uint8_t>(indices.size() / 3u, physics::no_area_override);

  add_quad(vertices, indices, areas, 20.0f, 0.0f, 40.0f, 40.0f, 0.0f, cheap_area);
  add_quad(vertices, indices, areas, 5.0f, 10.0f, 11.0f, 16.0f, 0.0f, physics::nav_areas::blocked);

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto baked = physics::build_navmesh_from_triangles(cfg, vertices, indices, areas);

  ASSERT_TRUE(baked.success);

  EXPECT_EQ(area_at(baked.mesh, {30.0f, 0.0f, 20.0f}), cheap_area);
  EXPECT_EQ(area_at(baked.mesh, {50.0f, 0.0f, 20.0f}), physics::nav_areas::walkable);
  EXPECT_EQ(area_at(baked.mesh, {12.0f, 0.0f, 30.0f}), physics::nav_areas::walkable);

  const auto hole = math::vector3{8.0f, 0.0f, 13.0f};
  const auto nearest = physics::find_nearest_poly(baked.mesh, hole);
  const auto closest = physics::closest_point_on_poly(baked.mesh, nearest, hole);

  EXPECT_GT(distance_xz(closest, hole), 1.0f);
}

static auto make_region(std::float_t x, std::float_t z, std::float_t half_x, std::float_t half_z, std::uint32_t area, std::int32_t priority) -> physics::nav_area_region {
  auto region = physics::nav_area_region{};
  region.center_x = x;
  region.center_z = z;
  region.half_x = half_x;
  region.half_y = 2.0f;
  region.half_z = half_z;
  region.area = area;
  region.priority = priority;

  return region;
}

TEST(nav_query_test, an_area_volume_repaints_the_ground_and_a_higher_priority_one_wins_where_they_overlap) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  const auto regions = std::vector<physics::nav_area_region>{
    make_region(30.0f, 20.0f, 15.0f, 15.0f, 7u, 0),
    make_region(30.0f, 20.0f, 4.0f, 4.0f, 9u, 1),
    make_region(8.0f, 13.0f, 3.0f, 3.0f, physics::nav_areas::blocked, 2)
  };

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto baked = physics::build_navmesh_from_triangles(cfg, vertices, indices, {}, regions);

  ASSERT_TRUE(baked.success);

  EXPECT_EQ(area_at(baked.mesh, {40.0f, 0.0f, 20.0f}), 7u);
  EXPECT_EQ(area_at(baked.mesh, {30.0f, 0.0f, 20.0f}), 9u);
  EXPECT_EQ(area_at(baked.mesh, {55.0f, 0.0f, 20.0f}), physics::nav_areas::walkable);

  const auto hole = math::vector3{8.0f, 0.0f, 13.0f};
  const auto nearest = physics::find_nearest_poly(baked.mesh, hole);
  const auto closest = physics::closest_point_on_poly(baked.mesh, nearest, hole);

  EXPECT_GT(distance_xz(closest, hole), 1.0f);
}

TEST(nav_query_test, areas_do_not_change_a_bake_that_has_none) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto cfg = flat_plane_config();
  cfg.tile_size = 32;

  const auto plain = physics::build_navmesh_from_triangles(cfg, vertices, indices);
  const auto with_empty_areas = physics::build_navmesh_from_triangles(cfg, vertices, indices, std::vector<std::uint8_t>(indices.size() / 3u, physics::no_area_override));

  ASSERT_EQ(plain.mesh.tiles.size(), with_empty_areas.mesh.tiles.size());

  for (auto i = std::size_t{0}; i < plain.mesh.tiles.size(); ++i) {
    EXPECT_EQ(plain.mesh.tiles[i].poly_verts, with_empty_areas.mesh.tiles[i].poly_verts);
    EXPECT_EQ(plain.mesh.tiles[i].poly_areas, with_empty_areas.mesh.tiles[i].poly_areas);
  }
}

// A wall of blocked area across a 40 by 20 plane with a 2 m gap in it.
static auto walled_plane(std::vector<math::vector3>& vertices, std::vector<std::uint32_t>& indices, std::vector<std::uint8_t>& areas) -> void {
  flat_plane(40.0f, 20.0f, vertices, indices);
  areas.assign(indices.size() / 3u, physics::no_area_override);

  add_quad(vertices, indices, areas, 18.0f, 0.0f, 20.0f, 9.0f, 0.0f, physics::nav_areas::blocked);
  add_quad(vertices, indices, areas, 18.0f, 11.0f, 20.0f, 20.0f, 0.0f, physics::nav_areas::blocked);
}

static auto walled_plane_config(std::int32_t radius_cells) -> physics::config {
  auto cfg = flat_plane_config();
  cfg.walkable_radius = radius_cells;
  cfg.border_size = radius_cells + 3;
  cfg.tile_size = 0;

  return cfg;
}

static auto crosses_wall(const physics::navmesh& mesh) -> bool {
  const auto start_pos = math::vector3{5.0f, 0.0f, 10.0f};
  const auto end_pos = math::vector3{35.0f, 0.0f, 10.0f};

  const auto start = physics::find_nearest_poly(mesh, start_pos);
  const auto end = physics::find_nearest_poly(mesh, end_pos);

  if (start == physics::null_poly_reference || end == physics::null_poly_reference) {
    return false;
  }

  return physics::find_path(mesh, start, end, start_pos, end_pos).success;
}

TEST(nav_query_test, only_the_small_profile_fits_through_a_narrow_gap) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  auto areas = std::vector<std::uint8_t>{};
  walled_plane(vertices, indices, areas);

  const auto infantry = physics::build_navmesh_from_triangles(walled_plane_config(1), vertices, indices, areas);
  const auto vehicle = physics::build_navmesh_from_triangles(walled_plane_config(3), vertices, indices, areas);

  ASSERT_TRUE(infantry.success);
  ASSERT_TRUE(vehicle.success);

  EXPECT_TRUE(crosses_wall(infantry.mesh));
  EXPECT_FALSE(crosses_wall(vehicle.mesh));
}

TEST(nav_query_test, a_file_keeps_every_profile_including_an_empty_one) {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  auto areas = std::vector<std::uint8_t>{};
  walled_plane(vertices, indices, areas);

  const auto infantry = physics::build_navmesh_from_triangles(walled_plane_config(1), vertices, indices, areas);
  ASSERT_TRUE(infantry.success);

  const auto meshes = std::vector<physics::navmesh>{infantry.mesh, physics::navmesh{}, infantry.mesh};
  auto settings = std::vector<physics::nav_settings>(3u);
  settings[1].agent_radius = 5.0f;

  auto out = std::ostringstream{std::ios::binary};
  physics::write_navmesh(out, meshes, settings);

  const auto loaded = physics::parse_navmesh(out.str());

  ASSERT_TRUE(loaded.has_value());
  ASSERT_EQ(loaded->meshes.size(), 3u);
  EXPECT_TRUE(loaded->meshes[1].tiles.empty());
  EXPECT_FLOAT_EQ(loaded->settings[1].agent_radius, 5.0f);
  EXPECT_TRUE(crosses_wall(loaded->meshes[0]));
  EXPECT_TRUE(crosses_wall(loaded->meshes[2]));
  EXPECT_FALSE(crosses_wall(loaded->meshes[1]));
}

TEST(nav_query_test, a_turn_rate_limit_bends_the_heading_by_at_most_the_rate_times_the_step) {
  const auto current = math::vector3{3.0f, 0.0f, 0.0f};
  const auto wanted = math::vector3{0.0f, 0.0f, 3.0f};

  const auto turned = physics::limit_turn_rate(current, wanted, 1.0f, 0.1f);

  EXPECT_NEAR(std::atan2(turned.z(), turned.x()), 0.1f, 1e-4f);
  EXPECT_NEAR(std::sqrt(turned.x() * turned.x() + turned.z() * turned.z()), 3.0f, 1e-4f);

  EXPECT_EQ(physics::limit_turn_rate(current, wanted, 0.0f, 0.1f), wanted);
  EXPECT_EQ(physics::limit_turn_rate(math::vector3{}, wanted, 1.0f, 0.1f), wanted);
  EXPECT_EQ(physics::limit_turn_rate(current, wanted, 100.0f, 0.1f), wanted);

  const auto across_the_seam = physics::limit_turn_rate(math::vector3{-3.0f, 0.0f, 0.1f}, math::vector3{-3.0f, 0.0f, -0.1f}, 0.01f, 1.0f);

  EXPECT_LT(across_the_seam.z(), 0.1f);
  EXPECT_LT(across_the_seam.x(), 0.0f);
}

TEST(nav_query_test, a_vehicle_rounds_a_corner_without_reaching_it) {
  const auto position = math::vector3{0.0f, 0.0f, 0.0f};
  const auto corner = math::vector3{10.0f, 0.0f, 0.0f};
  const auto after = math::vector3{10.0f, 0.0f, 10.0f};

  EXPECT_EQ(physics::smoothed_corner_target(position, corner, after, 0.0f), corner);
  EXPECT_EQ(physics::smoothed_corner_target(position, corner, after, 5.0f), corner);

  const auto near_corner = physics::smoothed_corner_target(math::vector3{8.0f, 0.0f, 0.0f}, corner, after, 4.0f);

  EXPECT_NEAR(near_corner.x(), 10.0f, 1e-4f);
  EXPECT_NEAR(near_corner.z(), 2.5f, 1e-4f);

  const auto on_corner = physics::smoothed_corner_target(corner, corner, after, 4.0f);

  EXPECT_NEAR(on_corner.z(), 5.0f, 1e-4f);
}

// Settings that bake the 60 by 40 plane in 16 m tiles and keep it for obstacles.
static auto obstacle_settings() -> physics::nav_settings {
  auto settings = physics::nav_settings{};
  settings.cell_size = 0.5f;
  settings.cell_height = 0.25f;
  settings.agent_radius = 0.5f;
  settings.agent_height = 2.0f;
  settings.agent_max_climb = 0.5f;
  settings.agent_max_slope = 45.0f;
  settings.region_min_size = 2.83f;
  settings.region_merge_size = 4.48f;
  settings.edge_max_length = 20.0f;
  settings.edge_max_error = 1.3f;
  settings.verts_per_poly = 6;
  settings.tile_size = 16.0f;
  settings.runtime_obstacles = 1;

  return settings;
}

static auto plane_geometry() -> physics::nav_geometry {
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  auto geometry = physics::nav_geometry{};
  geometry.vertices.assign(vertices.begin(), vertices.end());
  geometry.indices.assign(indices.begin(), indices.end());
  geometry.areas.assign(indices.size() / 3u, physics::no_area_override);

  return geometry;
}

static auto crosses_plane(const physics::navmesh& mesh) -> bool {
  const auto start_pos = math::vector3{5.0f, 0.0f, 20.0f};
  const auto end_pos = math::vector3{55.0f, 0.0f, 20.0f};

  const auto start = physics::find_nearest_poly(mesh, start_pos);
  const auto end = physics::find_nearest_poly(mesh, end_pos);

  return start != physics::null_poly_reference && end != physics::null_poly_reference && physics::find_path(mesh, start, end, start_pos, end_pos).success;
}

// Runs update() until every rebuild is swapped in.
static auto settle(physics::nav_tile_cache& cache, std::vector<physics::navmesh>& meshes) -> void {
  for (auto i = 0; i < 100 && cache.pending_tiles() > 0u; ++i) {
    static_cast<void>(cache.update(meshes, nullptr));
  }
}

static auto baked_plane_meshes(const physics::nav_settings& settings, const physics::nav_geometry& geometry) -> std::vector<physics::navmesh> {
  auto baked = physics::build_navmesh_from_triangles(physics::to_config(settings), geometry.vertices, geometry.indices, geometry.areas, geometry.regions);

  auto meshes = std::vector<physics::navmesh>{};
  meshes.push_back(std::move(baked.mesh));

  return meshes;
}

TEST(nav_query_test, an_obstacle_blocks_a_path_and_removing_it_reopens_it) {
  const auto settings = obstacle_settings();
  const auto geometry = plane_geometry();

  auto meshes = baked_plane_meshes(settings, geometry);
  ASSERT_FALSE(meshes[0].tiles.empty());
  ASSERT_TRUE(crosses_plane(meshes[0]));

  auto cache = physics::nav_tile_cache{};
  cache.reset(geometry, std::span<const physics::nav_settings>{&settings, 1u});
  ASSERT_TRUE(cache.ready());

  const auto far_tile = meshes[0].tile_at(0, 0);
  const auto near_tile = meshes[0].tile_at(1, 1);
  ASSERT_NE(far_tile, physics::navmesh::none);
  ASSERT_NE(near_tile, physics::navmesh::none);

  const auto stale = physics::find_nearest_poly(meshes[0], {20.0f, 0.0f, 20.0f});
  const auto far_salt = meshes[0].tiles[far_tile].salt;

  auto wall = physics::nav_obstacle{};
  wall.shape = physics::nav_obstacle_shape::box;
  wall.center = math::vector3{30.0f, 0.0f, 20.0f};
  wall.half_extents = math::vector3{1.0f, 2.0f, 21.0f};

  const auto id = cache.add_obstacle(wall);
  ASSERT_NE(id, 0u);
  EXPECT_GT(cache.pending_tiles(), 0u);

  settle(cache, meshes);

  EXPECT_EQ(cache.pending_tiles(), 0u);
  EXPECT_FALSE(crosses_plane(meshes[0]));
  EXPECT_EQ(meshes[0].tiles[far_tile].salt, far_salt);
  EXPECT_GT(meshes[0].tiles[near_tile].salt, 1u);
  EXPECT_FALSE(physics::is_valid_reference(meshes[0], stale));

  EXPECT_TRUE(cache.remove_obstacle(id));
  EXPECT_FALSE(cache.remove_obstacle(id));

  settle(cache, meshes);

  EXPECT_TRUE(crosses_plane(meshes[0]));
}

TEST(nav_query_test, a_cylinder_obstacle_leaves_a_hole_in_the_navmesh) {
  const auto settings = obstacle_settings();
  const auto geometry = plane_geometry();

  auto meshes = baked_plane_meshes(settings, geometry);

  auto cache = physics::nav_tile_cache{};
  cache.reset(geometry, std::span<const physics::nav_settings>{&settings, 1u});

  auto wreck = physics::nav_obstacle{};
  wreck.shape = physics::nav_obstacle_shape::cylinder;
  wreck.center = math::vector3{30.0f, 0.0f, 20.0f};
  wreck.half_extents = math::vector3{3.0f, 1.5f, 0.0f};

  ASSERT_NE(cache.add_obstacle(wreck), 0u);
  settle(cache, meshes);

  const auto middle = math::vector3{30.0f, 0.0f, 20.0f};
  const auto nearest = physics::find_nearest_poly(meshes[0], middle);

  ASSERT_NE(nearest, physics::null_poly_reference);
  EXPECT_GT(distance_xz(physics::closest_point_on_poly(meshes[0], nearest, middle), middle), 2.5f);
  EXPECT_TRUE(crosses_plane(meshes[0]));
}

TEST(nav_query_test, a_profile_without_runtime_obstacles_keeps_no_geometry) {
  auto settings = obstacle_settings();
  settings.runtime_obstacles = 0;

  auto cache = physics::nav_tile_cache{};
  cache.reset(plane_geometry(), std::span<const physics::nav_settings>{&settings, 1u});

  EXPECT_FALSE(cache.ready());
  EXPECT_EQ(cache.add_obstacle(physics::nav_obstacle{}), 0u);
  EXPECT_EQ(cache.bytes(), 0u);
}

TEST(nav_query_test, replacing_a_tile_bumps_its_salt_and_wraps_before_zero) {
  const auto settings = obstacle_settings();
  auto meshes = baked_plane_meshes(settings, plane_geometry());
  auto& mesh = meshes[0];

  const auto copy = mesh.tiles[0];
  const auto before = mesh.tiles[0].salt;

  ASSERT_TRUE(physics::replace_tile(mesh, copy));
  EXPECT_EQ(mesh.tiles[0].salt, before + 1u);

  mesh.tiles[0].salt = 65535u;

  ASSERT_TRUE(physics::replace_tile(mesh, copy));
  EXPECT_EQ(mesh.tiles[0].salt, 1u);

  auto empty = physics::nav_tile{};
  empty.tile_x = 99;
  empty.tile_z = 99;

  EXPECT_FALSE(physics::replace_tile(mesh, empty));
}

TEST(nav_query_test, a_file_keeps_the_geometry_for_runtime_obstacles) {
  const auto settings = obstacle_settings();
  const auto geometry = plane_geometry();
  const auto meshes = baked_plane_meshes(settings, geometry);

  auto out = std::ostringstream{std::ios::binary};
  physics::write_navmesh(out, meshes, std::span<const physics::nav_settings>{&settings, 1u}, geometry);

  const auto loaded = physics::parse_navmesh(out.str());

  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->geometry.vertices.size(), geometry.vertices.size());
  EXPECT_EQ(loaded->geometry.indices.size(), geometry.indices.size());
  EXPECT_EQ(loaded->geometry.areas.size(), geometry.areas.size());
  EXPECT_EQ(loaded->settings[0].runtime_obstacles, 1);

  auto without = std::ostringstream{std::ios::binary};
  physics::write_navmesh(without, meshes, std::span<const physics::nav_settings>{&settings, 1u});

  const auto no_geometry = physics::parse_navmesh(without.str());

  ASSERT_TRUE(no_geometry.has_value());
  EXPECT_TRUE(no_geometry->geometry.empty());
}

TEST(nav_query_test, area_volumes_survive_the_navmesh_file) {
  auto geometry = physics::nav_geometry{};
  auto vertices = std::vector<math::vector3>{};
  auto indices = std::vector<std::uint32_t>{};
  flat_plane(60.0f, 40.0f, vertices, indices);

  geometry.vertices.assign(vertices.begin(), vertices.end());
  geometry.indices.assign(indices.begin(), indices.end());
  geometry.areas.assign(indices.size() / 3u, physics::no_area_override);
  geometry.regions.push_back(make_region(30.0f, 20.0f, 4.0f, 6.0f, 9u, 3));

  auto settings = obstacle_settings();
  auto baked = physics::build_navmesh_from_triangles(physics::to_config(settings), geometry.vertices, geometry.indices, geometry.areas, geometry.regions);

  const auto meshes = std::vector<physics::navmesh>{std::move(baked.mesh)};
  const auto path = std::filesystem::temp_directory_path() / "sbx_area_volume_test.sbxnav";

  ASSERT_TRUE(physics::save_navmesh(path, meshes, std::span<const physics::nav_settings>{&settings, 1u}, geometry));

  const auto loaded = physics::load_navmesh(path);
  std::filesystem::remove(path);

  ASSERT_TRUE(loaded.has_value());
  ASSERT_EQ(loaded->geometry.regions.size(), 1u);
  EXPECT_EQ(loaded->geometry.regions[0].area, 9u);
  EXPECT_EQ(loaded->geometry.regions[0].priority, 3);
  EXPECT_FLOAT_EQ(loaded->geometry.regions[0].half_z, 6.0f);
}
