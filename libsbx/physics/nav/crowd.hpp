// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_CROWD_HPP_
#define LIBSBX_PHYSICS_NAV_CROWD_HPP_

#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/math/vector3.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scene.hpp>

#include <libsbx/physics/nav/nav_agent.hpp>
#include <libsbx/physics/nav/nav_filter.hpp>
#include <libsbx/physics/nav/navmesh.hpp>
#include <libsbx/physics/nav/navmesh_query.hpp>
#include <libsbx/physics/nav/obstacle_avoidance.hpp>
#include <libsbx/physics/nav/proximity_grid.hpp>

namespace sbx::physics {

class crowd final : public utility::noncopyable {

public:

  /** @brief How many filters agents can choose from through nav_agent::filter_index. */
  inline static constexpr auto filter_count = std::size_t{8u};

  crowd() = default;

  /**
   * @brief Sets one of the filters agents plan with.
   *
   * @param index The slot, 0 to filter_count - 1. Slot 0 is the default for every agent.
   * @param filter The filter. Agents replan on their next move request.
   *
   * @return False if the index is out of range.
   */
  auto set_filter(std::size_t index, const nav_filter& filter) -> bool;

  /** @brief The filter in a slot, or slot 0 for an index out of range. */
  [[nodiscard]] auto filter(std::size_t index) const noexcept -> const nav_filter&;

  /**
   * @brief Plans a path for an agent on the navmesh of its profile and starts it moving.
   *
   * @param agent The agent.
   * @param position The agent position.
   * @param meshes The navmesh of each profile, indexed by profile id.
   * @param target The world position to walk to.
   *
   * @return False if the agent's profile has no navmesh (a warning is logged) or the target cannot be reached.
   */
  auto request_move_target(nav_agent& agent, const math::vector3& position, std::span<const navmesh> meshes, const math::vector3& target) -> bool;

  /** @brief request_move_target() for a single navmesh, used as profile 0. */
  auto request_move_target(nav_agent& agent, const math::vector3& position, const navmesh& mesh, const math::vector3& target) -> bool {
    return request_move_target(agent, position, std::span<const navmesh>{&mesh, 1u}, target);
  }

  /** @brief One member of a group order. */
  struct group_member {
    memory::observer_ptr<nav_agent> agent{};
    math::vector3 position{};
    math::vector3 target{};
  }; // struct group_member

  /**
   * @brief Sends a group of agents to their targets along one shared route.
   *
   * Members with the same profile and filter are grouped.
   * The member nearest to the center of such a subgroup searches a path to its target, and the others merge into that path at the polygon nearest to them and follow it to the end, with a short search from there to their own targets.
   * The group therefore passes an obstacle on one side instead of splitting.
   * A member that cannot use the shared route, for example because the leader has no path, searches for itself.
   * Each member's path is independent afterwards, so a later replan of a single member may choose another side.
   *
   * @param members The members with their positions and targets, which may be spread out, for example as a formation. A member without an agent is skipped.
   * @param meshes The navmesh of each profile, indexed by profile id.
   *
   * @return How many members were given a path.
   */
  auto request_group_move(std::span<const group_member> members, std::span<const navmesh> meshes) -> std::size_t;

  /**
   * @brief Drops every agent's corridor and plans it again on its profile's navmesh, after a rebake or load.
   *
   * @param scene The scene whose agents are revalidated.
   * @param meshes The navmesh of each profile, indexed by profile id.
   */
  auto revalidate(scenes::scene& scene, std::span<const navmesh> meshes) -> void;

  auto revalidate(scenes::scene& scene, const navmesh& mesh) -> void {
    revalidate(scene, std::span<const navmesh>{&mesh, 1u});
  }

  /**
   * @brief Plans again for the agents whose path runs through a tile that was rebuilt.
   *
   * An agent keeps its position and its target, and gets a new path from where it stands on the rebuilt navmesh.
   * Agents whose paths are still valid are left alone, so this is cheap to call after every tile swap.
   *
   * @param scene The scene whose agents are checked.
   * @param meshes The navmesh of each profile, indexed by profile id.
   */
  auto revalidate_stale(scenes::scene& scene, std::span<const navmesh> meshes) -> void;

  /**
   * @brief Moves every nav agent one step along its path on the navmesh of its profile.
   *
   * @param scene The scene whose agents are updated.
   * @param meshes The navmesh of each profile, indexed by profile id.
   * @param dt The time step in seconds.
   */
  auto update(scenes::scene& scene, std::span<const navmesh> meshes, std::float_t dt) -> void;

  auto update(scenes::scene& scene, const navmesh& mesh, std::float_t dt) -> void {
    update(scene, std::span<const navmesh>{&mesh, 1u}, dt);
  }

private:

  [[nodiscard]] auto _filter_of(const nav_agent& agent) const noexcept -> const nav_filter& {
    return filter(agent.filter_index < 0 ? std::size_t{0u} : static_cast<std::size_t>(agent.filter_index));
  }

  /**
   * @brief Plans an agent's path, merging into a route that was searched for another agent when one is given.
   *
   * @param agent The agent to plan for.
   * @param position The agent's position.
   * @param meshes The navmesh of each profile.
   * @param target The agent's target.
   * @param route A path of polygons that leads near the target, or empty to search from scratch.
   *
   * @return False if the agent's profile has no navmesh or the target cannot be reached.
   */
  auto _plan(nav_agent& agent, const math::vector3& position, std::span<const navmesh> meshes, const math::vector3& target, std::span<const poly_reference> route) -> bool;

  /**
   * @brief Plans a path that merges into a route at the polygon nearest to the agent and then follows it.
   *
   * @return True if result holds a complete path, false if the route is not usable and the caller has to search.
   */
  [[nodiscard]] auto _join_route(const nav_agent& agent, const navmesh& mesh, poly_reference start_ref, poly_reference end_ref, const math::vector3& target, std::span<const poly_reference> route, path_result& result) -> bool;

  // Keeps a following agent's corridor ending at its goal, searching only when sliding the end of the corridor fails.
  auto _update_follow(nav_agent& agent, const math::vector3& position, std::span<const navmesh> meshes, const navmesh& mesh) -> void;

  [[nodiscard]] static auto _mesh_of(std::span<const navmesh> meshes, const nav_agent& agent) noexcept -> memory::observer_ptr<const navmesh> {
    if (agent.profile < 0 || static_cast<std::size_t>(agent.profile) >= meshes.size()) {
      return nullptr;
    }

    return memory::make_observer(meshes[static_cast<std::size_t>(agent.profile)]);
  }

  struct agent_frame_state {
    scenes::node node{};
    memory::observer_ptr<nav_agent> agent{};
    memory::observer_ptr<scenes::local_transform> transform{};

    bool active{false};
    bool pushed{false};
    math::vector3 steering_velocity{};
    math::vector3 target_velocity{};
    std::vector<scenes::node> neighbor_nodes{};
    std::vector<avoidance_circle_obstacle> neighbor_obstacles{};
  }; // struct agent_frame_state

  std::array<nav_filter, filter_count> _filters{};
  /** @brief Overlaps no deeper than this in meters are ignored for an agent at rest, so it does not jitter over small contacts. */
  inline static constexpr auto idle_push_dead_zone = 0.05f;

  /** @brief How many ticks a push is remembered so that the opposite push is dropped. */
  inline static constexpr auto push_memory_ticks = std::int32_t{4};

  /** @brief The route one group order shares: members with the same profile and filter follow the path searched for the member nearest to their center. */
  struct shared_route {
    std::int32_t profile{0};
    std::int32_t filter_index{0};
    math::vector3 sum{};
    std::float_t count{0.0f};
    std::size_t leader{0};
    std::float_t leader_distance{0.0f};
    std::vector<poly_reference> polys{};
  }; // struct shared_route

  struct group_stat {
    std::int32_t group{0};
    math::vector3 sum{};
    std::float_t count{0.0f};
  }; // struct group_stat

  std::vector<shared_route> _shared_routes{};
  std::size_t _shared_route_count{0};
  std::vector<group_stat> _group_stats{};

  proximity_grid _grid{};
  std::vector<agent_frame_state> _agents{};
  std::vector<straight_path_point> _corners{};
  std::vector<math::vector3> _displacement{};
  std::vector<math::vector3> _push_total{};
  std::vector<std::float_t> _push_count{};
  std::vector<math::vector3> _tick_push{};
  std::vector<std::pair<std::float_t, scenes::node>> _neighbor_candidates{};

}; // class crowd

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_CROWD_HPP_
