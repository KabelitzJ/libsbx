// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/crowd.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/profiler.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/async/async_module.hpp>

#include <libsbx/math/quaternion.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/node.hpp>

#include <libsbx/physics/nav/crowd_push.hpp>
#include <libsbx/physics/nav/local_boundary.hpp>
#include <libsbx/physics/nav/navmesh_query.hpp>
#include <libsbx/physics/nav/obstacle_avoidance.hpp>
#include <libsbx/physics/nav/path_corridor.hpp>
#include <libsbx/physics/nav/path_follow.hpp>

namespace sbx::physics {

inline constexpr auto max_crowd_neighbors = std::size_t{6};
inline constexpr auto crowd_agents_per_chunk = std::size_t{16};

auto crowd::set_filter(std::size_t index, const nav_filter& filter) -> bool {
  if (index >= filter_count) {
    return false;
  }

  _filters[index] = filter;

  return true;
}

auto crowd::filter(std::size_t index) const noexcept -> const nav_filter& {
  return _filters[index < filter_count ? index : 0u];
}

auto crowd::request_move_target(nav_agent& agent, const math::vector3& position, std::span<const navmesh> meshes, const math::vector3& target) -> bool {
  return _plan(agent, position, meshes, target, {});
}

auto crowd::_plan(nav_agent& agent, const math::vector3& position, std::span<const navmesh> meshes, const math::vector3& target, std::span<const poly_reference> route) -> bool {
  agent.target = target;

  const auto mesh_ptr = _mesh_of(meshes, agent);

  if (!mesh_ptr) {
    utility::logger<"physics">::warn("Nav agent asked for profile {} but only {} profiles are baked", agent.profile, meshes.size());

    agent.state = nav_agent_state::idle;

    return false;
  }

  const auto& mesh = *mesh_ptr;

  if (agent.corridor_profile != agent.profile) {
    agent.corridor.path.clear();
    agent.boundary = local_boundary{};
    agent.corridor_profile = agent.profile;
  }

  if (agent.corridor.path.empty()) {
    if (const auto reference = find_nearest_poly(mesh, position); reference != null_poly_reference) {
      corridor_reset(agent.corridor, reference, position);
    }
  }

  const auto start_ref = find_nearest_poly(mesh, agent.corridor.position);
  const auto end_ref = find_nearest_poly(mesh, target);

  if (start_ref == null_poly_reference || end_ref == null_poly_reference) {
    agent.state = nav_agent_state::target_unreachable;

    return false;
  }

  thread_local auto result = path_result{};

  if (route.empty() || !_join_route(agent, mesh, start_ref, end_ref, target, route, result)) {
    find_path(mesh, start_ref, end_ref, agent.corridor.position, target, result, _filter_of(agent));
  }

  if (!result.success) {
    agent.state = nav_agent_state::target_unreachable;

    return false;
  }

  corridor_set_corridor(agent.corridor, target, result.polys);

  agent.state = nav_agent_state::moving;
  agent.arrival_settle_timer = 0.0f;

  return true;
}

auto crowd::_join_route(const nav_agent& agent, const navmesh& mesh, poly_reference start_ref, poly_reference end_ref, const math::vector3& target, std::span<const poly_reference> route, path_result& result) -> bool {
  for (const auto reference : route) {
    if (!is_valid_reference(mesh, reference)) {
      return false;
    }
  }

  const auto& position = agent.corridor.position;

  auto nearest = std::size_t{0};
  auto nearest_distance = std::numeric_limits<std::float_t>::max();

  for (auto i = std::size_t{0}; i < route.size(); ++i) {
    const auto offset = closest_point_on_poly(mesh, route[i], position) - position;
    const auto distance = offset.length_squared();

    if (distance < nearest_distance) {
      nearest_distance = distance;
      nearest = i;
    }
  }

  const auto& filter = _filter_of(agent);

  find_path(mesh, start_ref, route[nearest], position, closest_point_on_poly(mesh, route[nearest], position), result, filter);

  if (!result.success || result.polys.empty() || result.polys.back() != route[nearest]) {
    return false;
  }

  const auto end_in_route = std::find(route.begin(), route.end(), end_ref);

  if (end_in_route != route.end() && static_cast<std::size_t>(end_in_route - route.begin()) < nearest) {
    return false;
  }

  result.polys.insert(result.polys.end(), route.begin() + static_cast<std::ptrdiff_t>(nearest) + 1, end_in_route == route.end() ? route.end() : end_in_route + 1);

  if (result.polys.back() != end_ref) {
    thread_local auto tail = path_result{};

    find_path(mesh, result.polys.back(), end_ref, closest_point_on_poly(mesh, result.polys.back(), target), target, tail, filter);

    if (!tail.success || tail.polys.empty()) {
      return false;
    }

    result.polys.insert(result.polys.end(), tail.polys.begin() + 1, tail.polys.end());
  }

  result.success = true;

  return true;
}

auto crowd::request_group_move(std::span<const group_member> members, std::span<const navmesh> meshes) -> std::size_t {
  SBX_PROFILE_SCOPE("crowd::request_group_move");

  _shared_route_count = 0;

  const auto subgroup_of = [&](const nav_agent& agent) -> shared_route& {
    for (auto i = std::size_t{0}; i < _shared_route_count; ++i) {
      if (_shared_routes[i].profile == agent.profile && _shared_routes[i].filter_index == agent.filter_index) {
        return _shared_routes[i];
      }
    }

    if (_shared_route_count == _shared_routes.size()) {
      _shared_routes.emplace_back();
    }

    auto& route = _shared_routes[_shared_route_count++];

    route.profile = agent.profile;
    route.filter_index = agent.filter_index;
    route.sum = math::vector3::zero;
    route.count = 0.0f;
    route.leader = members.size();
    route.leader_distance = std::numeric_limits<std::float_t>::max();
    route.polys.clear();

    return route;
  };

  for (const auto& member : members) {
    if (member.agent) {
      auto& route = subgroup_of(*member.agent);

      route.sum = route.sum + member.position;
      route.count += 1.0f;
    }
  }

  for (auto i = std::size_t{0}; i < members.size(); ++i) {
    if (!members[i].agent) {
      continue;
    }

    auto& route = subgroup_of(*members[i].agent);
    const auto center = route.sum * (1.0f / route.count);
    const auto dx = members[i].position.x() - center.x();
    const auto dz = members[i].position.z() - center.z();
    const auto distance = dx * dx + dz * dz;

    if (distance < route.leader_distance) {
      route.leader_distance = distance;
      route.leader = i;
    }
  }

  auto planned = std::size_t{0};

  for (auto i = std::size_t{0}; i < _shared_route_count; ++i) {
    auto& route = _shared_routes[i];

    if (route.leader == members.size()) {
      continue;
    }

    const auto& leader = members[route.leader];

    if (request_move_target(*leader.agent, leader.position, meshes, leader.target)) {
      route.polys.assign(leader.agent->corridor.path.begin(), leader.agent->corridor.path.end());
      ++planned;
    }
  }

  for (auto i = std::size_t{0}; i < members.size(); ++i) {
    const auto& member = members[i];

    if (!member.agent) {
      continue;
    }

    const auto& route = subgroup_of(*member.agent);

    if (route.leader == i) {
      continue;
    }

    if (_plan(*member.agent, member.position, meshes, member.target, route.polys)) {
      ++planned;
    }
  }

  return planned;
}

auto crowd::revalidate(scenes::scene& scene, std::span<const navmesh> meshes) -> void {
  SBX_PROFILE_SCOPE("crowd::revalidate");

  for (auto&& [entity, agent, transform] : scene.query<nav_agent, scenes::local_transform>(ecs::exclude<scenes::inactive>).each()) {
    agent.boundary = local_boundary{};
    agent.corridor.path.clear();
    agent.corridor_profile = agent.profile;

    const auto mesh_ptr = _mesh_of(meshes, agent);

    if (!mesh_ptr) {
      continue;
    }

    const auto& mesh = *mesh_ptr;

    if (const auto reference = find_nearest_poly(mesh, transform.position); reference != null_poly_reference) {
      corridor_reset(agent.corridor, reference, transform.position);
    }

    if (agent.state != nav_agent_state::idle) {
      request_move_target(agent, transform.position, meshes, agent.target);
    }
  }
}

auto crowd::revalidate_stale(scenes::scene& scene, std::span<const navmesh> meshes) -> void {
  SBX_PROFILE_SCOPE("crowd::revalidate_stale");

  for (auto&& [entity, agent, transform] : scene.query<nav_agent, scenes::local_transform>(ecs::exclude<scenes::inactive>).each()) {
    const auto mesh_ptr = _mesh_of(meshes, agent);

    if (!mesh_ptr) {
      continue;
    }

    const auto& mesh = *mesh_ptr;

    const auto is_stale = std::any_of(agent.corridor.path.begin(), agent.corridor.path.end(), [&mesh](poly_reference reference) {
      return !is_valid_reference(mesh, reference);
    });

    if (!is_stale) {
      continue;
    }

    agent.boundary = local_boundary{};
    agent.corridor.path.clear();

    if (const auto reference = find_nearest_poly(mesh, transform.position); reference != null_poly_reference) {
      corridor_reset(agent.corridor, reference, transform.position);
    }

    if (agent.state != nav_agent_state::idle) {
      request_move_target(agent, transform.position, meshes, agent.target);
    }
  }
}

auto crowd::_update_follow(nav_agent& agent, const math::vector3& position, std::span<const navmesh> meshes, const navmesh& mesh) -> void {
  auto reference = agent.follow_poly;
  auto goal = agent.follow_goal;

  const auto inside_last = is_valid_reference(mesh, reference) && [&] {
    const auto closest = closest_point_on_poly(mesh, reference, goal);
    const auto dx = closest.x() - goal.x();
    const auto dz = closest.z() - goal.z();

    goal = closest;

    return dx * dx + dz * dz < 0.0001f;
  }();

  if (!inside_last) {
    reference = find_nearest_poly(mesh, agent.follow_goal);

    if (reference == null_poly_reference) {
      return;
    }

    goal = closest_point_on_poly(mesh, reference, agent.follow_goal);
  }

  const auto goal_poly_changed = reference != agent.follow_poly;

  agent.follow_poly = reference;

  const auto& filter = _filter_of(agent);

  if (agent.state == nav_agent_state::moving) {
    if (corridor_move_target(agent.corridor, mesh, goal, filter)) {
      agent.target = goal;
    } else {
      request_move_target(agent, position, meshes, goal);
    }

    return;
  }

  if (agent.state == nav_agent_state::idle) {
    const auto dx = goal.x() - position.x();
    const auto dz = goal.z() - position.z();
    const auto resume = agent.radius * 2.0f;

    if (dx * dx + dz * dz > resume * resume) {
      request_move_target(agent, position, meshes, goal);
    }

    return;
  }

  if (goal_poly_changed) {
    request_move_target(agent, position, meshes, goal);
  }
}

auto crowd::update(scenes::scene& scene, std::span<const navmesh> meshes, std::float_t dt) -> void {
  SBX_PROFILE_SCOPE("crowd::update");

  _grid.clear();
  _group_stats.clear();

  auto count = std::size_t{0};

  for (auto&& [entity, agent, transform] : scene.query<nav_agent, scenes::local_transform>(ecs::exclude<scenes::inactive>).each()) {
    auto node = scene.node_of(entity);

    _grid.insert(node, transform.position);

    if (count == _agents.size()) {
      _agents.emplace_back();
    }

    agent.frame_index = static_cast<std::int32_t>(count);

    if (agent.push_ticks > 0) {
      --agent.push_ticks;
    }

    if (agent.group != 0 && agent.cohesion > 0.0f && agent.state == nav_agent_state::moving) {
      auto stat = std::find_if(_group_stats.begin(), _group_stats.end(), [&](const auto& candidate) { return candidate.group == agent.group; });

      if (stat == _group_stats.end()) {
        stat = _group_stats.insert(_group_stats.end(), group_stat{agent.group, math::vector3::zero, 0.0f});
      }

      stat->sum = stat->sum + transform.position;
      stat->count += 1.0f;
    }

    auto& state = _agents[count++];
    state.node = node;
    state.agent = memory::make_observer(agent);
    state.transform = memory::make_observer(transform);
    state.active = false;
    state.pushed = false;
    state.steering_velocity = math::vector3{};
    state.target_velocity = math::vector3{};
    state.neighbor_nodes.clear();
    state.neighbor_obstacles.clear();
  }

  const auto agents = std::span<agent_frame_state>{_agents.data(), count};

  {
    SBX_PROFILE_SCOPE("crowd::steering");

    for (auto& state : agents) {
      auto& agent = *state.agent;
      auto& transform = *state.transform;

      const auto mesh_ptr = _mesh_of(meshes, agent);

      if (!mesh_ptr) {
        agent.state = nav_agent_state::idle;
        agent.velocity = math::vector3::zero;

        continue;
      }

      const auto& mesh = *mesh_ptr;

      if (agent.corridor_profile != agent.profile) {
        agent.corridor.path.clear();
        agent.boundary = local_boundary{};
        agent.corridor_profile = agent.profile;
      }

      if (agent.corridor.path.empty()) {
        corridor_reset(agent.corridor, find_nearest_poly(mesh, transform.position), transform.position);
      }

      if (agent.following) {
        _update_follow(agent, transform.position, meshes, mesh);
      } else if (agent.state == nav_agent_state::target_unreachable) {
        agent.target_replan_timer += dt;

        if (agent.target_replan_timer >= 1.0f) {
          agent.target_replan_timer = 0.0f;
          request_move_target(agent, transform.position, meshes, agent.target);
        }
      }

      if (agent.state != nav_agent_state::moving) {
        continue;
      }

      corridor_find_corners(agent.corridor, mesh, 4, _corners);
      const auto& corners = _corners;

      if (corners.empty()) {
        agent.state = nav_agent_state::idle;
        agent.velocity = math::vector3::zero;

        continue;
      }

      const auto optimize_target_index = std::min(std::size_t{1}, corners.size() - 1);
      optimize_path_visibility(agent.corridor, mesh, corners[optimize_target_index].position, agent.path_optimization_range, _filter_of(agent));

      const auto& next_corner = corners.front();
      const auto steer_point = corners.size() > 1u && agent.corner_smoothing > 0.0f
        ? smoothed_corner_target(transform.position, next_corner.position, corners[1].position, agent.corner_smoothing)
        : next_corner.position;
      const auto to_corner = math::vector3{steer_point.x() - transform.position.x(), 0.0f, steer_point.z() - transform.position.z()};
      const auto distance_to_corner = to_corner.length();

      const auto& final_corner = corners.back();
      const auto at_end_of_path = final_corner.reference == null_poly_reference;
      const auto slow_down_radius = agent.radius * 2.0f;

      auto distance_to_goal = slow_down_radius;
      auto raw_distance_to_final = slow_down_radius;

      if (at_end_of_path) {
        const auto to_final = math::vector3{final_corner.position.x() - transform.position.x(), 0.0f, final_corner.position.z() - transform.position.z()};
        raw_distance_to_final = to_final.length();
        distance_to_goal = std::min(raw_distance_to_final, slow_down_radius);
      }

      const auto has_arrived = at_end_of_path && raw_distance_to_final <= agent.radius;
      const auto max_speed = effective_max_speed(agent);
      const auto settle_speed = max_speed * 0.1f;
      const auto is_settling = at_end_of_path && raw_distance_to_final <= slow_down_radius && agent.velocity.length_squared() <= settle_speed * settle_speed;

      agent.arrival_settle_timer = is_settling ? (agent.arrival_settle_timer + dt) : 0.0f;

      if (has_arrived || agent.arrival_settle_timer >= 0.5f) {
        agent.state = nav_agent_state::idle;
        agent.velocity = math::vector3::zero;
        agent.arrival_settle_timer = 0.0f;

        continue;
      }

      const auto desired_direction = (distance_to_corner > 0.0001f) ? (to_corner / distance_to_corner) : math::vector3::zero;
      const auto speed_scale = distance_to_goal / slow_down_radius;

      auto cohesion_scale = 1.0f;

      if (agent.group != 0 && agent.cohesion > 0.0f) {
        const auto stat = std::find_if(_group_stats.begin(), _group_stats.end(), [&](const auto& candidate) { return candidate.group == agent.group; });

        if (stat != _group_stats.end() && stat->count > 1.0f) {
          const auto center = stat->sum * (1.0f / stat->count);
          const auto dx = transform.position.x() - center.x();
          const auto dz = transform.position.z() - center.z();
          const auto ahead = dx * desired_direction.x() + dz * desired_direction.z() > 0.0f;

          cohesion_scale = cohesion_speed_scale(std::sqrt(dx * dx + dz * dz), agent.cohesion_radius, agent.cohesion, ahead);
        }
      }

      constexpr auto degrees_to_radians = 0.01745329252f;

      const auto cruise_speed = max_speed * speed_scale * cohesion_scale;

      state.steering_velocity = desired_direction * turn_limited_speed(agent.velocity, to_corner, agent.max_turn_rate * degrees_to_radians, agent.min_turn_radius, cruise_speed);

      if (agent.obstacle_avoidance_enabled || agent.separation_enabled) {
        const auto boundary_update_threshold = agent.collision_query_range * 0.25f;
        const auto boundary_dx = transform.position.x() - agent.boundary.center.x();
        const auto boundary_dz = transform.position.z() - agent.boundary.center.z();

        if ((boundary_dx * boundary_dx + boundary_dz * boundary_dz) > boundary_update_threshold * boundary_update_threshold) {
          local_boundary_update(agent.boundary, mesh, agent.corridor.path.front(), transform.position, agent.collision_query_range);
        }

        _neighbor_candidates.clear();

        state.neighbor_nodes.clear();
        _grid.query(transform.position, agent.collision_query_range, state.neighbor_nodes);

        const auto range_sqr = agent.collision_query_range * agent.collision_query_range;

        for (const auto& neighbor_node : state.neighbor_nodes) {
          if (neighbor_node == state.node) {
            continue;
          }

          const auto neighbor_agent = neighbor_node.try_get_component<nav_agent>();
          const auto neighbor_transform = neighbor_node.try_get_component<scenes::local_transform>();

          if (!neighbor_agent || !neighbor_transform) {
            continue;
          }

          const auto dx = transform.position.x() - neighbor_transform->position.x();
          const auto dz = transform.position.z() - neighbor_transform->position.z();
          const auto vertical_gap = std::abs(transform.position.y() - neighbor_transform->position.y());

          if (vertical_gap >= (agent.height + neighbor_agent->height) * 0.5f) {
            continue;
          }

          const auto distance_sqr = dx * dx + dz * dz;

          if (distance_sqr > range_sqr) {
            continue;
          }

          _neighbor_candidates.push_back({distance_sqr, neighbor_node});
        }

        std::sort(_neighbor_candidates.begin(), _neighbor_candidates.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

        if (_neighbor_candidates.size() > max_crowd_neighbors) {
          _neighbor_candidates.resize(max_crowd_neighbors);
        }

        state.neighbor_nodes.clear();
        state.neighbor_obstacles.clear();

        for (const auto& [distance_sqr, neighbor_node] : _neighbor_candidates) {
          const auto neighbor_agent = neighbor_node.try_get_component<nav_agent>();
          const auto neighbor_transform = neighbor_node.try_get_component<scenes::local_transform>();

          state.neighbor_nodes.push_back(neighbor_node);
          state.neighbor_obstacles.push_back(avoidance_circle_obstacle{neighbor_transform->position, neighbor_agent->velocity, neighbor_agent->radius});
        }

        if (agent.separation_enabled) {
          state.steering_velocity = state.steering_velocity + compute_separation_velocity(transform.position, state.neighbor_obstacles, agent.collision_query_range, agent.separation_weight);

          const auto steering_speed_sqr = state.steering_velocity.length_squared();
          const auto max_speed_sqr = max_speed * max_speed;

          if (steering_speed_sqr > max_speed_sqr) {
            state.steering_velocity = state.steering_velocity * (max_speed_sqr / steering_speed_sqr);
          }
        }
      }

      state.active = true;
    }
  }

  {
    SBX_PROFILE_SCOPE("crowd::avoidance");

    auto& pool = core::engine::get_module<async::async_module>().pool();

    pool.parallel_for(0u, agents.size(), crowd_agents_per_chunk, [&](std::size_t index) {
      auto& state = agents[index];

      if (!state.active) {
        return;
      }

      auto& agent = *state.agent;

      state.target_velocity = agent.obstacle_avoidance_enabled
        ? sample_avoidance_velocity(state.transform->position, agent.velocity, state.steering_velocity, agent.radius, effective_max_speed(agent), state.neighbor_obstacles, agent.boundary.segments)
        : state.steering_velocity;
    });
  }

  {
    SBX_PROFILE_SCOPE("crowd::integrate");

    for (auto& state : agents) {
      if (!state.active) {
        continue;
      }

      auto& agent = *state.agent;
      auto& transform = *state.transform;

      constexpr auto degrees_to_radians = 0.01745329252f;

      const auto turn_rate = effective_turn_rate(agent.max_turn_rate * degrees_to_radians, agent.min_turn_radius, agent.velocity.length());

      state.target_velocity = limit_turn_rate(agent.velocity, state.target_velocity, turn_rate, dt);

      const auto velocity_delta = state.target_velocity - agent.velocity;
      const auto max_delta = agent.max_acceleration * dt;
      const auto delta_length = velocity_delta.length();

      agent.velocity = (delta_length > max_delta && delta_length > 0.0001f)
        ? agent.velocity + velocity_delta * (max_delta / delta_length)
        : state.target_velocity;

      transform.position = transform.position + agent.velocity * dt;
    }
  }

  auto& displacement = _displacement;
  displacement.resize(agents.size());

  _push_total.resize(agents.size());
  _push_count.resize(agents.size());
  _tick_push.assign(agents.size(), math::vector3::zero);

  {
    SBX_PROFILE_SCOPE("crowd::separate");

    const auto as_push_agent = [](const nav_agent& agent, const math::vector3& position) {
      return push_agent{position, agent.radius, agent.group, agent.priority};
    };

    for (auto iteration = 0; iteration < 4; ++iteration) {
      std::fill(_push_total.begin(), _push_total.end(), math::vector3::zero);
      std::fill(_push_count.begin(), _push_count.end(), 0.0f);

      for (auto i = std::size_t{0}; i < agents.size(); ++i) {
        auto& state = agents[i];

        if (!state.active) {
          continue;
        }

        const auto& agent = *state.agent;
        const auto& transform = *state.transform;
        const auto self = as_push_agent(agent, transform.position);

        for (const auto& neighbor_node : state.neighbor_nodes) {
          const auto neighbor_agent = neighbor_node.try_get_component<nav_agent>();
          const auto neighbor_transform = neighbor_node.try_get_component<scenes::local_transform>();

          if (!neighbor_agent || !neighbor_transform) {
            continue;
          }

          const auto other = as_push_agent(*neighbor_agent, neighbor_transform->position);

          const auto coincident = (state.node.id().value() > neighbor_node.id().value())
            ? math::vector3{-state.steering_velocity.z(), 0.0f, state.steering_velocity.x()}
            : math::vector3{state.steering_velocity.z(), 0.0f, -state.steering_velocity.x()};

          const auto own = push_displacement(self, other, coincident, 0.0f);

          if (own.length_squared() > 0.0f) {
            _push_total[i] = _push_total[i] + own;
            _push_count[i] += 1.0f;
          }

          // A neighbor that is not moving does not run this loop itself, so the moving agent pushes it.
          const auto neighbor_index = neighbor_agent->frame_index;

          if (neighbor_index < 0 || static_cast<std::size_t>(neighbor_index) >= agents.size() || agents[static_cast<std::size_t>(neighbor_index)].active) {
            continue;
          }

          const auto pushed = push_displacement(other, self, coincident * -1.0f, idle_push_dead_zone);

          if (pushed.length_squared() > 0.0f) {
            _push_total[static_cast<std::size_t>(neighbor_index)] = _push_total[static_cast<std::size_t>(neighbor_index)] + pushed;
            _push_count[static_cast<std::size_t>(neighbor_index)] += 1.0f;
          }
        }
      }

      for (auto i = std::size_t{0}; i < agents.size(); ++i) {
        auto& state = agents[i];
        auto& agent = *state.agent;

        displacement[i] = _push_count[i] > 0.0f ? _push_total[i] * (1.0f / _push_count[i]) : math::vector3::zero;
        displacement[i] = suppress_undone_push(agent.last_push, agent.push_ticks, displacement[i]);

        if (displacement[i].length_squared() > 0.0f) {
          state.transform->position = state.transform->position + displacement[i];
          _tick_push[i] = _tick_push[i] + displacement[i];
          state.pushed = state.pushed || !state.active;
        }
      }
    }

    for (auto i = std::size_t{0}; i < agents.size(); ++i) {
      if (_tick_push[i].length_squared() > 0.0f) {
        agents[i].agent->last_push = _tick_push[i];
        agents[i].agent->push_ticks = push_memory_ticks;
      }
    }
  }

  {
    SBX_PROFILE_SCOPE("crowd::move_corridor");

    auto& pool = core::engine::get_module<async::async_module>().pool();

    pool.parallel_for(0u, agents.size(), crowd_agents_per_chunk, [&](std::size_t index) {
      auto& state = agents[index];

      if (!state.active && !state.pushed) {
        return;
      }

      auto& agent = *state.agent;
      auto& transform = *state.transform;

      const auto mesh_ptr = _mesh_of(meshes, agent);

      if (!mesh_ptr) {
        return;
      }

      const auto new_position = corridor_move_position(agent.corridor, *mesh_ptr, transform.position, _filter_of(agent));

      transform.position = new_position + math::vector3{0.0f, agent.base_offset, 0.0f};

      if (agent.update_rotation && agent.velocity.length_squared() > 0.0001f) {
        transform.rotation = math::quaternion::look_at(math::vector3::normalized(agent.velocity));
      }
    });
  }
}

} // namespace sbx::physics
