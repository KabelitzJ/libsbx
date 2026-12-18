// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include <libsbx/math/vector3.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/scene.hpp>

#include <libsbx/physics/nav/crowd.hpp>
#include <libsbx/physics/nav/heightfield.hpp>

namespace scenes = sbx::scenes;
namespace math = sbx::math;
namespace physics = sbx::physics;

// A 10 m square per entry of min_x, linked to the previous square when their edges touch.
static auto make_mesh(const std::vector<std::float_t>& min_x) -> physics::navmesh {
  auto mesh = physics::navmesh{};

  for (auto i = std::size_t{0}; i < min_x.size(); ++i) {
    const auto base = static_cast<std::uint16_t>(mesh.verts.size());
    const auto x = min_x[i];

    mesh.verts.push_back(math::vector3{x, 0.0f, 0.0f});
    mesh.verts.push_back(math::vector3{x + 10.0f, 0.0f, 0.0f});
    mesh.verts.push_back(math::vector3{x + 10.0f, 0.0f, 10.0f});
    mesh.verts.push_back(math::vector3{x, 0.0f, 10.0f});

    auto poly = physics::nav_poly{};
    poly.verts = {base, static_cast<std::uint16_t>(base + 1u), static_cast<std::uint16_t>(base + 2u), static_cast<std::uint16_t>(base + 3u)};
    poly.neighbors.assign(4u, physics::null_poly_reference);

    if (i > 0u && min_x[i - 1u] + 10.0f == x) {
      poly.neighbors[3] = physics::poly_index_to_ref(i - 1u);
      mesh.polys[i - 1u].neighbors[1] = physics::poly_index_to_ref(i);
    }

    mesh.polys.push_back(poly);
  }

  return mesh;
}

static auto make_agent(scenes::scene& scene, const math::vector3& position) -> scenes::node {
  auto node = scene.create_node("Agent", scenes::local_transform{position});
  node.add_component<physics::nav_agent>();

  return node;
}

static auto expect_valid_path(const physics::nav_agent& agent, const physics::navmesh& mesh) -> void {
  ASSERT_FALSE(agent.corridor.path.empty());

  for (const auto reference : agent.corridor.path) {
    EXPECT_GE(reference, 1u);
    EXPECT_LE(reference, mesh.polys.size());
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
  agent.corridor.path = {7u, 8u, 9u};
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
  agent.corridor.path = {1u, 2u};
  auto crowd = physics::crowd{};

  crowd.revalidate(scene, physics::navmesh{});

  EXPECT_TRUE(agent.corridor.path.empty());
}

TEST(crowd_test, move_target_before_first_update_starts_at_agent_position) {
  auto agent = physics::nav_agent{};
  auto crowd = physics::crowd{};

  ASSERT_TRUE(crowd.request_move_target(agent, {35.0f, 0.0f, 5.0f}, make_mesh({0.0f, 10.0f, 20.0f, 30.0f}), {25.0f, 0.0f, 5.0f}));

  EXPECT_EQ(agent.corridor.path.front(), physics::poly_index_to_ref(3u));
}

TEST(crowd_test, surface_move_lists_the_polys_walked_through) {
  const auto mesh = make_mesh({0.0f, 10.0f});
  auto walk = physics::surface_move_result{};

  physics::move_along_surface(mesh, physics::poly_index_to_ref(0u), {5.0f, 0.0f, 5.0f}, {15.0f, 0.0f, 15.0f}, walk);

  EXPECT_EQ(walk.position, (math::vector3{15.0f, 0.0f, 10.0f}));
  EXPECT_EQ(walk.visited, (std::vector<physics::poly_reference>{physics::poly_index_to_ref(0u), physics::poly_index_to_ref(1u)}));
}

TEST(crowd_test, surface_on_a_cell_boundary_is_not_rounded_up) {
  const auto bounds = math::volume{math::vector3{0.0f, -1.2f, 0.0f}, math::vector3{1.0f, 1.0f, 1.0f}};
  auto hf = physics::create_heightfield(5, 5, bounds, 0.2f, 0.2f);

  physics::rasterize_triangle(hf, {0.0f, 0.000001f, 0.0f}, {0.0f, 0.000001f, 1.0f}, {1.0f, 0.000001f, 0.0f}, physics::walkable_area);

  ASSERT_TRUE(hf.columns.front());
  EXPECT_EQ(static_cast<std::uint32_t>(hf.columns.front()->max), 6u);
}
