// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include <libsbx/math/vector3.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/scene.hpp>

#include <libsbx/physics/nav/crowd.hpp>
#include <libsbx/physics/nav/crowd_push.hpp>
#include <libsbx/physics/nav/heightfield.hpp>
#include <libsbx/physics/nav/path_follow.hpp>

namespace scenes = sbx::scenes;
namespace math = sbx::math;
namespace memory = sbx::memory;
namespace physics = sbx::physics;

// A 10 m square per entry of min_x, linked to the previous square when their edges touch.
static auto make_mesh(const std::vector<std::float_t>& min_x) -> physics::navmesh {
  auto tile = physics::nav_tile{};
  tile.max_verts_per_poly = 4u;

  for (auto i = std::size_t{0}; i < min_x.size(); ++i) {
    const auto base = static_cast<std::uint16_t>(tile.verts.size());
    const auto x = min_x[i];

    tile.verts.push_back(math::vector3{x, 0.0f, 0.0f});
    tile.verts.push_back(math::vector3{x + 10.0f, 0.0f, 0.0f});
    tile.verts.push_back(math::vector3{x + 10.0f, 0.0f, 10.0f});
    tile.verts.push_back(math::vector3{x, 0.0f, 10.0f});

    tile.poly_verts.insert(tile.poly_verts.end(), {base, static_cast<std::uint16_t>(base + 1u), static_cast<std::uint16_t>(base + 2u), static_cast<std::uint16_t>(base + 3u)});
    tile.poly_neighbors.insert(tile.poly_neighbors.end(), {physics::neighbor_slot::none, physics::neighbor_slot::none, physics::neighbor_slot::none, physics::neighbor_slot::none});
    tile.poly_vert_counts.push_back(4u);
    tile.poly_areas.push_back(physics::walkable_area);
    tile.poly_flags.push_back(0u);
    tile.poly_details.push_back({0u, 0u, 0u, 0u});

    if (i > 0u && min_x[i - 1u] + 10.0f == x) {
      tile.poly_neighbors[i * 4u + 3u] = static_cast<std::uint16_t>(i);
      tile.poly_neighbors[(i - 1u) * 4u + 1u] = static_cast<std::uint16_t>(i + 1u);
    }
  }

  physics::build_tile_lookup(tile);

  auto mesh = physics::navmesh{};
  mesh.tiles.push_back(std::move(tile));

  return mesh;
}

static auto poly_ref(std::size_t index) -> physics::poly_reference {
  return physics::make_poly_reference(1u, 0u, static_cast<std::uint32_t>(index));
}

static auto make_agent(scenes::scene& scene, const math::vector3& position) -> scenes::node {
  auto node = scene.create_node("Agent", scenes::local_transform{position});
  node.add_component<physics::nav_agent>();

  return node;
}

static auto expect_valid_path(const physics::nav_agent& agent, const physics::navmesh& mesh) -> void {
  ASSERT_FALSE(agent.corridor.path.empty());

  for (const auto reference : agent.corridor.path) {
    EXPECT_TRUE(physics::is_valid_reference(mesh, reference));
  }
}

TEST(crowd_test, moving_agent_keeps_destination) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  auto crowd = physics::crowd{};
  const auto target = math::vector3{35.0f, 0.0f, 5.0f};

  ASSERT_TRUE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, make_mesh({0.0f, 10.0f, 20.0f, 30.0f}), target));

  const auto rebaked = make_mesh({0.0f, 10.0f});
  crowd.revalidate(scene, rebaked);

  EXPECT_EQ(agent.state, physics::nav_agent_state::moving);
  EXPECT_EQ(agent.target, target);
  expect_valid_path(agent, rebaked);
}

TEST(crowd_test, idle_agent_is_reset) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  agent.corridor.path = {poly_ref(7u), poly_ref(8u), poly_ref(9u)};
  auto crowd = physics::crowd{};

  crowd.revalidate(scene, make_mesh({0.0f, 10.0f}));

  EXPECT_EQ(agent.state, physics::nav_agent_state::idle);
  EXPECT_EQ(agent.corridor.path.size(), 1u);
}

TEST(crowd_test, unreachable_agent_remembers_target) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  auto crowd = physics::crowd{};
  const auto target = math::vector3{35.0f, 0.0f, 5.0f};

  ASSERT_TRUE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, make_mesh({0.0f, 10.0f, 20.0f, 30.0f}), target));

  crowd.revalidate(scene, make_mesh({0.0f, 30.0f}));

  EXPECT_EQ(agent.state, physics::nav_agent_state::target_unreachable);
  EXPECT_EQ(agent.target, target);
}

TEST(crowd_test, empty_mesh_clears_corridors) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  agent.corridor.path = {poly_ref(1u), poly_ref(2u)};
  auto crowd = physics::crowd{};

  crowd.revalidate(scene, physics::navmesh{});

  EXPECT_TRUE(agent.corridor.path.empty());
}

TEST(crowd_test, move_target_before_first_update_starts_at_agent_position) {
  auto agent = physics::nav_agent{};
  auto crowd = physics::crowd{};

  ASSERT_TRUE(crowd.request_move_target(agent, {35.0f, 0.0f, 5.0f}, make_mesh({0.0f, 10.0f, 20.0f, 30.0f}), {25.0f, 0.0f, 5.0f}));

  EXPECT_EQ(agent.corridor.path.front(), poly_ref(3u));
}

TEST(crowd_test, surface_move_lists_the_polys_walked_through) {
  const auto mesh = make_mesh({0.0f, 10.0f});
  auto walk = physics::surface_move_result{};

  physics::move_along_surface(mesh, poly_ref(0u), {5.0f, 0.0f, 5.0f}, {15.0f, 0.0f, 15.0f}, walk);

  EXPECT_EQ(walk.position, (math::vector3{15.0f, 0.0f, 10.0f}));
  EXPECT_EQ(walk.visited, (std::vector<physics::poly_reference>{poly_ref(0u), poly_ref(1u)}));
}

TEST(crowd_test, surface_on_a_cell_boundary_is_not_rounded_up) {
  const auto bounds = math::volume{math::vector3{0.0f, -1.2f, 0.0f}, math::vector3{1.0f, 1.0f, 1.0f}};
  auto hf = physics::create_heightfield(5, 5, bounds, 0.2f, 0.2f);

  physics::rasterize_triangle(hf, {0.0f, 0.000001f, 0.0f}, {0.0f, 0.000001f, 1.0f}, {1.0f, 0.000001f, 0.0f}, physics::walkable_area);

  ASSERT_TRUE(hf.columns.front());
  EXPECT_EQ(static_cast<std::uint32_t>(hf.columns.front()->max), 6u);
}

TEST(crowd_test, an_agent_plans_on_the_navmesh_of_its_profile) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  auto crowd = physics::crowd{};

  const auto meshes = std::vector<physics::navmesh>{make_mesh({0.0f, 10.0f, 20.0f, 30.0f}), make_mesh({0.0f, 10.0f})};
  const auto target = math::vector3{35.0f, 0.0f, 5.0f};

  agent.profile = 1;

  ASSERT_TRUE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, meshes, target));
  expect_valid_path(agent, meshes[1]);

  const auto short_path = agent.corridor.path.size();

  agent.profile = 0;

  ASSERT_TRUE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, meshes, target));
  expect_valid_path(agent, meshes[0]);

  EXPECT_GT(agent.corridor.path.size(), short_path);
}

TEST(crowd_test, an_agent_with_an_unbaked_profile_stays_idle) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  auto crowd = physics::crowd{};

  const auto meshes = std::vector<physics::navmesh>{make_mesh({0.0f, 10.0f})};

  agent.profile = 3;

  EXPECT_FALSE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, meshes, {15.0f, 0.0f, 5.0f}));
  EXPECT_EQ(agent.state, physics::nav_agent_state::idle);

  agent.profile = -1;

  EXPECT_FALSE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, meshes, {15.0f, 0.0f, 5.0f}));
}

TEST(crowd_test, an_agent_on_a_rebuilt_tile_plans_again_from_where_it_stands) {
  auto scene = scenes::scene{"Test"};
  auto node = make_agent(scene, {5.0f, 0.0f, 5.0f});
  auto& agent = node.get_component<physics::nav_agent>();
  auto crowd = physics::crowd{};

  auto meshes = std::vector<physics::navmesh>{make_mesh({0.0f, 10.0f, 20.0f, 30.0f})};
  const auto target = math::vector3{35.0f, 0.0f, 5.0f};

  ASSERT_TRUE(crowd.request_move_target(agent, {5.0f, 0.0f, 5.0f}, meshes, target));

  const auto path_before = agent.corridor.path;

  crowd.revalidate_stale(scene, meshes);

  EXPECT_EQ(agent.corridor.path, path_before);

  meshes[0].tiles[0].salt = 2u;

  crowd.revalidate_stale(scene, meshes);

  EXPECT_EQ(agent.state, physics::nav_agent_state::moving);
  EXPECT_EQ(agent.target, target);
  expect_valid_path(agent, meshes[0]);
}

TEST(crowd_test, agents_of_one_group_never_push_each_other) {
  auto a = physics::push_agent{{0.0f, 0.0f, 0.0f}, 0.5f, 7, 0};
  auto b = physics::push_agent{{0.4f, 0.0f, 0.0f}, 0.5f, 7, 0};

  EXPECT_EQ(physics::push_displacement(a, b, {0.0f, 0.0f, 1.0f}, 0.0f), math::vector3::zero);

  b.group = 8;

  EXPECT_LT(physics::push_displacement(a, b, {0.0f, 0.0f, 1.0f}, 0.0f).x(), 0.0f);

  a.group = 0;
  b.group = 0;

  EXPECT_LT(physics::push_displacement(a, b, {0.0f, 0.0f, 1.0f}, 0.0f).x(), 0.0f);
}

TEST(crowd_test, the_lower_priority_agent_yields_the_whole_overlap) {
  const auto high = physics::push_agent{{0.0f, 0.0f, 0.0f}, 0.5f, 0, 2};
  const auto low = physics::push_agent{{0.6f, 0.0f, 0.0f}, 0.5f, 0, 1};
  const auto equal = physics::push_agent{{0.6f, 0.0f, 0.0f}, 0.5f, 0, 2};

  EXPECT_EQ(physics::push_displacement(high, low, {0.0f, 0.0f, 1.0f}, 0.0f), math::vector3::zero);

  const auto whole = physics::push_displacement(low, high, {0.0f, 0.0f, 1.0f}, 0.0f);
  const auto half = physics::push_displacement(equal, high, {0.0f, 0.0f, 1.0f}, 0.0f);

  EXPECT_GT(whole.x(), 0.0f);
  EXPECT_NEAR(whole.x(), half.x() * 2.0f, 1e-5f);
}

TEST(crowd_test, small_overlaps_inside_the_dead_zone_are_ignored) {
  const auto a = physics::push_agent{{0.0f, 0.0f, 0.0f}, 0.5f, 0, 0};
  const auto b = physics::push_agent{{0.97f, 0.0f, 0.0f}, 0.5f, 0, 0};

  EXPECT_EQ(physics::push_displacement(a, b, {0.0f, 0.0f, 1.0f}, 0.05f), math::vector3::zero);
  EXPECT_NE(physics::push_displacement(a, b, {0.0f, 0.0f, 1.0f}, 0.0f), math::vector3::zero);
}

TEST(crowd_test, a_push_is_not_undone_while_it_is_remembered) {
  const auto remembered = math::vector3{1.0f, 0.0f, 0.0f};
  const auto back = math::vector3{-0.2f, 0.0f, 0.0f};
  const auto along = math::vector3{0.2f, 0.0f, 0.0f};

  EXPECT_EQ(physics::suppress_undone_push(remembered, 3, back), math::vector3::zero);
  EXPECT_EQ(physics::suppress_undone_push(remembered, 3, along), along);
  EXPECT_EQ(physics::suppress_undone_push(remembered, 0, back), back);
}

TEST(crowd_test, a_speed_cap_lowers_the_speed_limit_and_zero_means_none) {
  auto agent = physics::nav_agent{};
  agent.max_speed = 4.0f;

  EXPECT_FLOAT_EQ(physics::effective_max_speed(agent), 4.0f);

  agent.speed_cap = 2.5f;
  EXPECT_FLOAT_EQ(physics::effective_max_speed(agent), 2.5f);

  agent.speed_cap = 9.0f;
  EXPECT_FLOAT_EQ(physics::effective_max_speed(agent), 4.0f);
}

TEST(crowd_test, the_turn_radius_limits_the_turn_rate_by_speed) {
  EXPECT_FLOAT_EQ(physics::effective_turn_rate(0.0f, 0.0f, 5.0f), 0.0f);
  EXPECT_FLOAT_EQ(physics::effective_turn_rate(1.5f, 0.0f, 5.0f), 1.5f);
  EXPECT_FLOAT_EQ(physics::effective_turn_rate(0.0f, 10.0f, 5.0f), 0.5f);
  EXPECT_FLOAT_EQ(physics::effective_turn_rate(0.2f, 10.0f, 5.0f), 0.2f);
  EXPECT_FLOAT_EQ(physics::effective_turn_rate(2.0f, 10.0f, 5.0f), 0.5f);
  EXPECT_FLOAT_EQ(physics::effective_turn_rate(0.0f, 10.0f, 0.0f), physics::min_turn_radius_speed / 10.0f);
}

TEST(crowd_test, a_turn_limited_agent_slows_down_for_a_point_inside_its_turning_circle) {
  const auto heading = math::vector3{0.0f, 0.0f, 6.0f};

  EXPECT_FLOAT_EQ(physics::turn_limited_speed(heading, math::vector3{0.0f, 0.0f, 20.0f}, 1.2f, 5.0f, 6.0f), 6.0f);
  EXPECT_FLOAT_EQ(physics::turn_limited_speed(heading, math::vector3{3.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 6.0f), 6.0f);
  EXPECT_FLOAT_EQ(physics::turn_limited_speed(math::vector3::zero, math::vector3{3.0f, 0.0f, 0.0f}, 1.2f, 5.0f, 6.0f), 6.0f);
  EXPECT_LE(physics::turn_limited_speed(heading, math::vector3{3.0f, 0.0f, 0.0f}, 0.0f, 5.0f, 6.0f), physics::min_turn_radius_speed);
  EXPECT_LE(physics::turn_limited_speed(heading, math::vector3{0.0f, 0.0f, -4.0f}, 0.0f, 5.0f, 6.0f), physics::min_turn_radius_speed);
  EXPECT_FLOAT_EQ(physics::turn_limited_speed(heading, math::vector3{3.0f, 0.0f, 0.0f}, 1.0f, 0.0f, 6.0f), 1.5f);
}

TEST(crowd_test, cohesion_slows_only_an_agent_that_is_ahead_of_its_group) {
  EXPECT_FLOAT_EQ(physics::cohesion_speed_scale(5.0f, 6.0f, 1.0f, true), 1.0f);
  EXPECT_FLOAT_EQ(physics::cohesion_speed_scale(9.0f, 6.0f, 0.0f, true), 1.0f);
  EXPECT_FLOAT_EQ(physics::cohesion_speed_scale(20.0f, 6.0f, 1.0f, false), 1.0f);
  EXPECT_FLOAT_EQ(physics::cohesion_speed_scale(9.0f, 6.0f, 0.5f, true), 0.75f);
  EXPECT_FLOAT_EQ(physics::cohesion_speed_scale(12.0f, 6.0f, 0.5f, true), 0.5f);
  EXPECT_FLOAT_EQ(physics::cohesion_speed_scale(100.0f, 6.0f, 1.0f, true), physics::min_cohesion_speed_scale);
}

TEST(crowd_test, a_group_move_sends_every_member_along_the_leaders_route) {
  const auto mesh = make_mesh({0.0f, 10.0f, 20.0f, 30.0f});

  auto crowd = physics::crowd{};

  auto a = physics::nav_agent{};
  auto b = physics::nav_agent{};
  auto c = physics::nav_agent{};

  const auto members = std::vector<physics::crowd::group_member>{
    {memory::make_observer(a), {2.0f, 0.0f, 5.0f}, {35.0f, 0.0f, 5.0f}},
    {memory::make_observer(b), {12.0f, 0.0f, 5.0f}, {36.0f, 0.0f, 6.0f}},
    {memory::make_observer(c), {22.0f, 0.0f, 5.0f}, {25.0f, 0.0f, 4.0f}}
  };

  EXPECT_EQ(crowd.request_group_move(members, std::span<const physics::navmesh>{&mesh, 1u}), 3u);

  EXPECT_EQ(b.corridor.path, (std::vector<physics::poly_reference>{poly_ref(1u), poly_ref(2u), poly_ref(3u)}));
  EXPECT_EQ(a.corridor.path, (std::vector<physics::poly_reference>{poly_ref(0u), poly_ref(1u), poly_ref(2u), poly_ref(3u)}));
  EXPECT_EQ(c.corridor.path, (std::vector<physics::poly_reference>{poly_ref(2u)}));
  EXPECT_EQ(a.state, physics::nav_agent_state::moving);
  EXPECT_EQ(b.state, physics::nav_agent_state::moving);
  EXPECT_EQ(c.state, physics::nav_agent_state::moving);
}

TEST(crowd_test, a_group_move_skips_members_without_an_agent_and_reports_unreachable_targets) {
  const auto mesh = make_mesh({0.0f, 30.0f});

  auto crowd = physics::crowd{};

  auto a = physics::nav_agent{};

  const auto members = std::vector<physics::crowd::group_member>{
    {memory::observer_ptr<physics::nav_agent>{}, {2.0f, 0.0f, 5.0f}, {5.0f, 0.0f, 5.0f}},
    {memory::make_observer(a), {2.0f, 0.0f, 5.0f}, {35.0f, 0.0f, 5.0f}}
  };

  EXPECT_EQ(crowd.request_group_move(members, std::span<const physics::navmesh>{&mesh, 1u}), 0u);
  EXPECT_EQ(a.state, physics::nav_agent_state::target_unreachable);
}

TEST(crowd_test, a_moving_goal_slides_the_corridor_end_without_a_search) {
  const auto mesh = make_mesh({0.0f, 10.0f, 20.0f, 30.0f});

  auto corridor = physics::path_corridor{};
  physics::corridor_set_corridor(corridor, {5.0f, 0.0f, 5.0f}, std::vector<physics::poly_reference>{poly_ref(0u)});

  EXPECT_TRUE(physics::corridor_move_target(corridor, mesh, {8.0f, 0.0f, 5.0f}));
  EXPECT_EQ(corridor.path.size(), 1u);

  EXPECT_TRUE(physics::corridor_move_target(corridor, mesh, {15.0f, 0.0f, 5.0f}));
  EXPECT_EQ(corridor.path, (std::vector<physics::poly_reference>{poly_ref(0u), poly_ref(1u)}));

  EXPECT_TRUE(physics::corridor_move_target(corridor, mesh, {25.0f, 0.0f, 5.0f}));
  EXPECT_EQ(corridor.path.size(), 3u);

  EXPECT_TRUE(physics::corridor_move_target(corridor, mesh, {5.0f, 0.0f, 5.0f}));
  EXPECT_EQ(corridor.path, (std::vector<physics::poly_reference>{poly_ref(0u)}));

  const auto before = corridor.path;

  EXPECT_FALSE(physics::corridor_move_target(corridor, mesh, {100.0f, 0.0f, 5.0f}));
  EXPECT_EQ(corridor.path, before);
}
