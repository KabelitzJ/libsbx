// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scripting/interop.hpp>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <libsbx/utility/logger.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/math/noise.hpp>

#include <libsbx/physics/rigidbody.hpp>
#include <libsbx/physics/physics_module.hpp>
#include <libsbx/physics/character_controller.hpp>
#include <libsbx/physics/nav/nav_agent.hpp>
#include <libsbx/physics/nav/nav_area.hpp>
#include <libsbx/physics/nav/nav_obstacle.hpp>
#include <libsbx/physics/nav/nav_settings.hpp>
#include <libsbx/physics/nav/navmesh_query.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

#include <libsbx/terrain/terrain_module.hpp>

#include <libsbx/scenes/components.hpp>

namespace sbx::scripting {

auto interop::physics_raycast(math::ray* ray, std::float_t max_distance, std::uint32_t layer_mask, std::uint64_t* out_node_uuid, math::vector3* out_point, math::vector3* out_normal, std::float_t* out_distance) -> managed::bool32 {
  if (!ray) {
    utility::logger<"scripting">::error("Attempting to call physics_raycast with a null ray");

    return false;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  const auto hit = physics_module.raycast(scene, *ray, max_distance, scenes::layer_mask{layer_mask});

  if (!hit) {
    return false;
  }

  if (out_node_uuid) { 
    *out_node_uuid = hit->node.id().value(); 
  }

  if (out_point) { 
    *out_point = hit->point; 
  }

  if (out_normal) { 
    *out_normal = hit->normal; 
  }

  if (out_distance) {
    *out_distance = hit->distance;
  }

  return true;
}

auto interop::physics_overlap_sphere(math::vector3* center, std::float_t radius, std::uint32_t layer_mask, std::uint64_t* out_node_uuids, std::uint32_t capacity) -> std::uint32_t {
  if (!center) {
    utility::logger<"scripting">::error("Attempting to call physics_overlap_sphere with a null center");

    return 0u;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  auto hits = std::vector<physics::sphere_query_hit>{};

  physics_module.query_sphere_contacts(scene, *center, radius, hits, scenes::layer_mask{layer_mask});

  if (out_node_uuids) {
    const auto written = std::min(static_cast<std::size_t>(capacity), hits.size());

    for (auto i = std::size_t{0u}; i < written; ++i) {
      out_node_uuids[i] = hits[i].node.id().value();
    }
  }

  return static_cast<std::uint32_t>(hits.size());
}

static auto controller_of(std::uint64_t uuid, std::string_view call) -> std::optional<scenes::node> {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !node.has_component<physics::character_controller>()) {
    utility::logger<"scripting">::error("{}: node {} has no character_controller", call, uuid);
    return std::nullopt;
  }

  return node;
}

auto interop::character_controller_get_settings(std::uint64_t uuid, character_controller_data* out_value) -> void {
  auto node = controller_of(uuid, "CharacterController settings");

  if (!node || !out_value) {
    return;
  }

  const auto& controller = node->get_component<physics::character_controller>();

  *out_value = character_controller_data{controller.height, controller.radius, controller.skin_width, controller.slope_limit, controller.step_offset, controller.min_move_distance, controller.center};
}

auto interop::character_controller_set_settings(std::uint64_t uuid, const character_controller_data* value) -> void {
  auto node = controller_of(uuid, "CharacterController settings");

  if (!node || !value) {
    return;
  }

  auto& controller = node->get_component<physics::character_controller>();

  controller.height = std::max(value->height, 0.02f);
  controller.radius = std::max(value->radius, 0.01f);
  controller.skin_width = std::max(value->skin_width, 0.001f);
  controller.slope_limit = std::clamp(value->slope_limit, 0.0f, 90.0f);
  controller.step_offset = std::max(value->step_offset, 0.0f);
  controller.min_move_distance = std::max(value->min_move_distance, 0.0f);
  controller.center = value->center;
}

auto interop::character_controller_get_is_grounded(std::uint64_t uuid) -> managed::bool32 {
  auto node = controller_of(uuid, "CharacterController.IsGrounded");

  return node && node->get_component<physics::character_controller>().is_grounded;
}

auto interop::character_controller_get_flags(std::uint64_t uuid) -> std::uint32_t {
  auto node = controller_of(uuid, "CharacterController.Flags");

  return node ? node->get_component<physics::character_controller>().collision_flags : 0u;
}

auto interop::character_controller_get_velocity(std::uint64_t uuid, math::vector3* out_velocity) -> void {
  if (auto node = controller_of(uuid, "CharacterController.Velocity"); node && out_velocity) {
    *out_velocity = node->get_component<physics::character_controller>().velocity;
  }
}

auto interop::character_controller_move(std::uint64_t uuid, math::vector3* displacement) -> std::uint32_t {
  auto node = controller_of(uuid, "CharacterController.Move");

  if (!node || !displacement) {
    return 0u;
  }

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  return core::engine::get_module<physics::physics_module>().move_character(scene, *node, *displacement);
}

auto interop::character_controller_simple_move(std::uint64_t uuid, math::vector3* speed) -> managed::bool32 {
  auto node = controller_of(uuid, "CharacterController.SimpleMove");

  if (!node || !speed) {
    return false;
  }

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  return core::engine::get_module<physics::physics_module>().simple_move_character(scene, *node, *speed);
}

// nullopt for an unknown kind.
static auto query_shape_of(const physics_shape_data& data) -> std::optional<std::pair<physics::convex_shape, physics::transform>> {
  const auto pose = physics::transform{data.position, data.rotation, math::vector3::one};

  switch (data.kind) {
    case 0u: return std::pair{physics::convex_shape{physics::sphere{data.radius}}, pose};
    case 1u: return std::pair{physics::convex_shape{physics::box{data.half_extents}}, pose};
    case 2u: return std::pair{physics::convex_shape{physics::capsule{data.radius, data.half_height}}, pose};
    default: return std::nullopt;
  }
}

auto interop::physics_shape_cast(const physics_shape_data* shape, math::vector3* direction, std::float_t max_distance, std::uint32_t layer_mask, std::uint64_t* out_node_uuid, math::vector3* out_point, math::vector3* out_normal, std::float_t* out_distance) -> managed::bool32 {
  const auto query = (shape && direction) ? query_shape_of(*shape) : std::nullopt;

  if (!query) {
    utility::logger<"scripting">::error("physics_shape_cast: null arguments or unknown shape kind");
    return false;
  }

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  const auto hit = core::engine::get_module<physics::physics_module>().shape_cast(scene, query->first, query->second, *direction, max_distance, scenes::layer_mask{layer_mask});

  if (!hit) {
    return false;
  }

  if (out_node_uuid) {
    *out_node_uuid = hit->node.id().value();
  }

  if (out_point) {
    *out_point = hit->point;
  }

  if (out_normal) {
    *out_normal = hit->normal;
  }

  if (out_distance) {
    *out_distance = hit->distance;
  }

  return true;
}

auto interop::physics_overlap_shape(const physics_shape_data* shape, std::uint32_t layer_mask, std::uint64_t* out_node_uuids, std::uint32_t capacity) -> std::uint32_t {
  const auto query = shape ? query_shape_of(*shape) : std::nullopt;

  if (!query) {
    utility::logger<"scripting">::error("physics_overlap_shape: null shape or unknown shape kind");
    return 0u;
  }

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  auto hits = std::vector<physics::sphere_query_hit>{};

  core::engine::get_module<physics::physics_module>().overlap_shape(scene, query->first, query->second, hits, scenes::layer_mask{layer_mask});

  // A compound body, mesh or terrain yields several hits; scripts get each node once.
  auto nodes = std::vector<std::uint64_t>{};

  for (const auto& hit : hits) {
    if (const auto id = hit.node.id().value(); std::ranges::find(nodes, id) == nodes.end()) {
      nodes.push_back(id);
    }
  }

  if (out_node_uuids) {
    std::ranges::copy(nodes | std::views::take(capacity), out_node_uuids);
  }

  return static_cast<std::uint32_t>(nodes.size());
}

auto interop::nav_bake(std::float_t agent_radius, std::float_t agent_height, std::float_t agent_max_slope, std::float_t agent_max_climb, std::float_t cell_size, std::float_t cell_height, std::float_t region_min_size, std::float_t region_merge_size, std::float_t edge_max_length, std::float_t edge_max_error, std::int32_t verts_per_poly) -> managed::bool32 {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  auto settings = physics::nav_settings{};
  settings.agent_radius = agent_radius;
  settings.agent_height = agent_height;
  settings.agent_max_slope = agent_max_slope;
  settings.agent_max_climb = agent_max_climb;
  settings.cell_size = cell_size;
  settings.cell_height = cell_height;
  settings.region_min_size = region_min_size;
  settings.region_merge_size = region_merge_size;
  settings.edge_max_length = edge_max_length;
  settings.edge_max_error = edge_max_error;
  settings.verts_per_poly = verts_per_poly;

  return physics_module.bake_navmesh(scene, settings);
}

auto interop::nav_has_navmesh() -> managed::bool32 {
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return physics_module.has_navmesh();
}

auto interop::nav_sample_position(math::vector3* point, std::int32_t profile, math::vector3* out_result) -> managed::bool32 {
  if (!point) {
    utility::logger<"scripting">::error("Attempting to call nav_sample_position with a null point");

    return false;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  if (!physics_module.has_navmesh() || profile < 0 || static_cast<std::size_t>(profile) >= physics_module.nav_profiles().size()) {
    return false;
  }

  const auto& mesh = physics_module.navmesh(static_cast<std::size_t>(profile));
  const auto ref = physics::find_nearest_poly(mesh, *point);

  if (ref == physics::null_poly_reference) {
    return false;
  }

  if (out_result) {
    *out_result = physics::closest_point_on_poly(mesh, ref, *point);
  }

  return true;
}

auto interop::nav_get_area_at(math::vector3* point, std::int32_t profile) -> std::int32_t {
  if (!point) {
    utility::logger<"scripting">::error("Attempting to call nav_get_area_at with a null point");

    return -1;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  if (!physics_module.has_navmesh() || profile < 0 || static_cast<std::size_t>(profile) >= physics_module.nav_profiles().size()) {
    return -1;
  }

  const auto& mesh = physics_module.navmesh(static_cast<std::size_t>(profile));
  const auto ref = physics::find_nearest_poly(mesh, *point);

  if (ref == physics::null_poly_reference) {
    return -1;
  }

  return static_cast<std::int32_t>(physics::poly_of(mesh, ref).area());
}

auto interop::nav_agent_set_destination(std::uint64_t uuid, math::vector3* target) -> managed::bool32 {
  if (!target) {
    utility::logger<"scripting">::error("Attempting to call nav_agent_set_destination with a null target");

    return false;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("Attempting to set nav_agent destination of invalid node");

    return false;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return physics_module.request_agent_move(node, *target);
}

auto interop::nav_move_group(std::uint64_t* uuids, std::int32_t count, math::vector3* targets, std::int32_t target_count) -> std::int32_t {
  if (!uuids || !targets || count <= 0 || target_count <= 0 || (target_count != 1 && target_count != count)) {
    utility::logger<"scripting">::error("Attempting to call nav_move_group with {} agents and {} targets", count, target_count);

    return 0;
  }

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  thread_local auto members = std::vector<physics::crowd::group_member>{};

  members.clear();

  for (auto i = std::int32_t{0}; i < count; ++i) {
    auto node = scene.find(math::uuid::from_value(uuids[i]));

    if (!node.is_valid()) {
      continue;
    }

    auto agent = node.try_get_component<physics::nav_agent>();
    auto transform = node.try_get_component<scenes::local_transform>();

    if (agent && transform) {
      members.push_back({memory::make_observer(*agent), transform->position, targets[target_count == 1 ? 0 : i]});
    }
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return static_cast<std::int32_t>(physics_module.request_group_move(members));
}

auto interop::bone_attachment_get_joint(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t {
  auto component = find_component<scenes::bone_attachment>(uuid, "Attempting to get bone_attachment joint");

  if (!component) {
    return result.write("");
  }

  return result.write(component->joint);
}

auto interop::bone_attachment_set_joint(std::uint64_t uuid, managed::utf8_view joint) -> void {
  auto component = find_component<scenes::bone_attachment>(uuid, "Attempting to set bone_attachment joint");

  if (component) {
    component->joint = joint.str();
    component->joint_index = -1;
  }
}

auto interop::nav_agent_get_state(std::uint64_t uuid) -> std::uint8_t {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent state");

  if (!component) {
    return 0u;
  }

  return static_cast<std::uint8_t>(component->state);
}

auto interop::nav_agent_get_velocity(std::uint64_t uuid, math::vector3* out_velocity) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent velocity");

  if (!component || !out_velocity) {
    return;
  }

  *out_velocity = component->velocity;
}

auto interop::nav_agent_set_velocity(std::uint64_t uuid, const math::vector3* velocity) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent velocity");

  if (component && velocity) {
    component->velocity = *velocity;
  }
}

auto interop::nav_agent_get_remaining_distance(std::uint64_t uuid, std::float_t* out_distance) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent remaining distance");

  if (!component || !out_distance) {
    return;
  }

  const auto& agent = *component;

  *out_distance = math::vector3::distance(agent.corridor.position, agent.corridor.target);
}

auto interop::nav_agent_get_radius(std::uint64_t uuid, std::float_t* out_radius) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent radius");

  if (!component || !out_radius) {
    return;
  }

  *out_radius = component->radius;
}

auto interop::nav_agent_set_radius(std::uint64_t uuid, std::float_t radius) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent radius");

  if (!component) {
    return;
  }

  component->radius = radius;
}

auto interop::nav_agent_get_height(std::uint64_t uuid, std::float_t* out_height) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent height");

  if (!component || !out_height) {
    return;
  }

  *out_height = component->height;
}

auto interop::nav_agent_set_height(std::uint64_t uuid, std::float_t height) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent height");

  if (!component) {
    return;
  }

  component->height = height;
}

auto interop::nav_agent_get_base_offset(std::uint64_t uuid, std::float_t* out_base_offset) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent base offset");

  if (!component || !out_base_offset) {
    return;
  }

  *out_base_offset = component->base_offset;
}

auto interop::nav_agent_set_base_offset(std::uint64_t uuid, std::float_t base_offset) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent base offset");

  if (!component) {
    return;
  }

  component->base_offset = base_offset;
}

auto interop::nav_agent_get_speed(std::uint64_t uuid, std::float_t* out_speed) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent speed");

  if (!component || !out_speed) {
    return;
  }

  *out_speed = component->max_speed;
}

auto interop::nav_agent_set_speed(std::uint64_t uuid, std::float_t speed) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent speed");

  if (!component) {
    return;
  }

  component->max_speed = speed;
}

auto interop::nav_agent_get_update_rotation(std::uint64_t uuid) -> managed::bool32 {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent update rotation");

  if (!component) {
    return false;
  }

  return component->update_rotation;
}

auto interop::nav_agent_set_update_rotation(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent update rotation");

  if (!component) {
    return;
  }

  component->update_rotation = value;
}

static_assert(sizeof(math::vector3) == 3u * sizeof(std::float_t), "Vector3 arrays from C# are read with a 12 byte stride");
static_assert(sizeof(physics::nav_settings) == 13u * sizeof(std::int32_t), "Sbx.Core.Physics.NavProfile must mirror physics::nav_settings");

auto interop::nav_bake_profiles(physics::nav_settings* profiles, std::int32_t count) -> managed::bool32 {
  if (!profiles || count <= 0) {
    utility::logger<"scripting">::error("Attempting to bake the navmesh without profiles");

    return false;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return physics_module.bake_navmesh(scenes_module.active_scene(), std::span<const physics::nav_settings>{profiles, static_cast<std::size_t>(count)});
}

auto interop::nav_get_profile_count() -> std::int32_t {
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return physics_module.has_navmesh() ? static_cast<std::int32_t>(physics_module.nav_profiles().size()) : 0;
}

auto interop::nav_find_path(math::vector3* start, math::vector3* end, std::int32_t profile, std::int32_t filter, math::vector3* out_corners, std::int32_t capacity) -> std::int32_t {
  if (!start || !end || !out_corners || capacity < 2) {
    utility::logger<"scripting">::error("Attempting to call nav_find_path without points or room for two corners");

    return -1;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  if (!physics_module.has_navmesh() || profile < 0 || static_cast<std::size_t>(profile) >= physics_module.nav_profiles().size()) {
    return -1;
  }

  const auto& mesh = physics_module.navmesh(static_cast<std::size_t>(profile));
  const auto start_ref = physics::find_nearest_poly(mesh, *start);
  const auto end_ref = physics::find_nearest_poly(mesh, *end);

  if (start_ref == physics::null_poly_reference || end_ref == physics::null_poly_reference) {
    return -1;
  }

  const auto& area_filter = physics_module.nav_filter_slot(filter < 0 ? 0u : static_cast<std::size_t>(filter));

  thread_local auto path = physics::path_result{};
  thread_local auto corners = std::vector<physics::straight_path_point>{};

  physics::find_path(mesh, start_ref, end_ref, *start, *end, path, area_filter);

  if (!path.success) {
    return -1;
  }

  physics::find_straight_path(mesh, *start, *end, path.polys, static_cast<std::size_t>(capacity), corners);

  const auto count = std::min(corners.size(), static_cast<std::size_t>(capacity));

  for (auto i = std::size_t{0}; i < count; ++i) {
    out_corners[i] = corners[i].position;
  }

  return static_cast<std::int32_t>(count);
}

auto interop::nav_raycast(math::vector3* start, math::vector3* end, std::int32_t profile, std::int32_t filter, math::vector3* out_hit) -> managed::bool32 {
  if (!start || !end) {
    utility::logger<"scripting">::error("Attempting to call nav_raycast without points");

    return false;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  if (!physics_module.has_navmesh() || profile < 0 || static_cast<std::size_t>(profile) >= physics_module.nav_profiles().size()) {
    return false;
  }

  const auto& mesh = physics_module.navmesh(static_cast<std::size_t>(profile));
  const auto start_ref = physics::find_nearest_poly(mesh, *start);

  if (start_ref == physics::null_poly_reference) {
    return false;
  }

  const auto& area_filter = physics_module.nav_filter_slot(filter < 0 ? 0u : static_cast<std::size_t>(filter));

  thread_local auto result = physics::raycast_result{};

  physics::raycast(mesh, start_ref, *start, *end, result, area_filter);

  const auto blocked = result.t <= 1.0f;

  if (out_hit) {
    *out_hit = blocked ? *start + (*end - *start) * result.t : *end;
  }

  return blocked;
}

auto interop::nav_move_along_surface(math::vector3* start, math::vector3* end, std::int32_t profile, std::int32_t filter, math::vector3* out_result) -> managed::bool32 {
  if (!start || !end || !out_result) {
    utility::logger<"scripting">::error("Attempting to call nav_move_along_surface without points");

    return false;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  if (!physics_module.has_navmesh() || profile < 0 || static_cast<std::size_t>(profile) >= physics_module.nav_profiles().size()) {
    return false;
  }

  const auto& mesh = physics_module.navmesh(static_cast<std::size_t>(profile));
  const auto start_ref = physics::find_nearest_poly(mesh, *start);

  if (start_ref == physics::null_poly_reference) {
    return false;
  }

  const auto& area_filter = physics_module.nav_filter_slot(filter < 0 ? 0u : static_cast<std::size_t>(filter));

  thread_local auto result = physics::surface_move_result{};

  physics::move_along_surface(mesh, start_ref, *start, *end, result, area_filter);

  *out_result = result.position;

  return true;
}

auto interop::nav_add_obstacle(std::uint8_t shape, math::vector3* center, math::vector3* half_extents, std::float_t yaw) -> std::uint32_t {
  if (!center || !half_extents || shape > 1u) {
    utility::logger<"scripting">::error("Attempting to add a navmesh obstacle without a center, extents or with an unknown shape");

    return 0u;
  }

  auto obstacle = physics::nav_obstacle{};
  obstacle.shape = shape == 0u ? physics::nav_obstacle_shape::cylinder : physics::nav_obstacle_shape::box;
  obstacle.center = *center;
  obstacle.half_extents = *half_extents;
  obstacle.yaw = yaw;

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return physics_module.add_nav_obstacle(obstacle);
}

auto interop::nav_remove_obstacle(std::uint32_t id) -> managed::bool32 {
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return physics_module.remove_nav_obstacle(id);
}

auto interop::nav_get_pending_tiles() -> std::int32_t {
  auto& physics_module = core::engine::get_module<physics::physics_module>();

  return static_cast<std::int32_t>(physics_module.pending_nav_tiles());
}

auto interop::nav_set_area_cost(std::int32_t filter, std::int32_t area, std::float_t cost) -> managed::bool32 {
  if (filter < 0 || area < 0 || area >= static_cast<std::int32_t>(physics::nav_areas::count) || !(cost > 0.0f)) {
    return false;
  }

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  auto updated = physics_module.nav_filter_slot(static_cast<std::size_t>(filter));
  updated.set_area_cost(static_cast<std::uint8_t>(area), cost);

  return physics_module.set_nav_filter(static_cast<std::size_t>(filter), updated);
}

auto interop::nav_agent_get_following(std::uint64_t uuid) -> managed::bool32 {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent following");

  return component ? component->following : false;
}

auto interop::nav_agent_set_following(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent following");

  if (component) {
    component->following = value;
  }
}

auto interop::nav_agent_set_follow_goal(std::uint64_t uuid, math::vector3* goal) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent follow goal");

  if (component && goal) {
    component->follow_goal = *goal;
  }
}

auto interop::nav_area_get_area(std::uint64_t uuid) -> std::int32_t {
  auto component = find_component<physics::nav_area>(uuid, "Attempting to get nav_area area");

  return component ? component->area : 0;
}

auto interop::nav_area_set_area(std::uint64_t uuid, std::int32_t area) -> void {
  auto component = find_component<physics::nav_area>(uuid, "Attempting to set nav_area area");

  if (component) {
    component->area = std::clamp(area, std::int32_t{0}, std::int32_t{physics::nav_areas::count} - 1);
  }
}

auto interop::nav_agent_get_profile(std::uint64_t uuid) -> std::int32_t {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent profile");

  return component ? component->profile : 0;
}

auto interop::nav_agent_set_profile(std::uint64_t uuid, std::int32_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent profile");

  if (component) {
    component->profile = value;
  }
}

auto interop::nav_agent_get_group(std::uint64_t uuid) -> std::int32_t {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent group");

  return component ? component->group : 0;
}

auto interop::nav_agent_set_group(std::uint64_t uuid, std::int32_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent group");

  if (component) {
    component->group = value;
  }
}

auto interop::nav_agent_get_priority(std::uint64_t uuid) -> std::int32_t {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent priority");

  return component ? component->priority : 0;
}

auto interop::nav_agent_set_priority(std::uint64_t uuid, std::int32_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent priority");

  if (component) {
    component->priority = value;
  }
}

auto interop::nav_agent_get_filter_index(std::uint64_t uuid) -> std::int32_t {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent filter_index");

  return component ? component->filter_index : 0;
}

auto interop::nav_agent_set_filter_index(std::uint64_t uuid, std::int32_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent filter_index");

  if (component) {
    component->filter_index = value;
  }
}

auto interop::nav_agent_get_speed_cap(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent speed_cap");

  if (component && out_value) {
    *out_value = component->speed_cap;
  }
}

auto interop::nav_agent_set_speed_cap(std::uint64_t uuid, std::float_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent speed_cap");

  if (component) {
    component->speed_cap = value;
  }
}

auto interop::nav_agent_get_cohesion(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent cohesion");

  if (component && out_value) {
    *out_value = component->cohesion;
  }
}

auto interop::nav_agent_set_cohesion(std::uint64_t uuid, std::float_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent cohesion");

  if (component) {
    component->cohesion = value;
  }
}

auto interop::nav_agent_get_cohesion_radius(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent cohesion_radius");

  if (component && out_value) {
    *out_value = component->cohesion_radius;
  }
}

auto interop::nav_agent_set_cohesion_radius(std::uint64_t uuid, std::float_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent cohesion_radius");

  if (component) {
    component->cohesion_radius = value;
  }
}

auto interop::nav_agent_get_max_turn_rate(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent max_turn_rate");

  if (component && out_value) {
    *out_value = component->max_turn_rate;
  }
}

auto interop::nav_agent_set_max_turn_rate(std::uint64_t uuid, std::float_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent max_turn_rate");

  if (component) {
    component->max_turn_rate = value;
  }
}

auto interop::nav_agent_get_min_turn_radius(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent min_turn_radius");

  if (component && out_value) {
    *out_value = component->min_turn_radius;
  }
}

auto interop::nav_agent_set_min_turn_radius(std::uint64_t uuid, std::float_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent min_turn_radius");

  if (component) {
    component->min_turn_radius = value;
  }
}

auto interop::nav_agent_get_corner_smoothing(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent corner_smoothing");

  if (component && out_value) {
    *out_value = component->corner_smoothing;
  }
}

auto interop::nav_agent_set_corner_smoothing(std::uint64_t uuid, std::float_t value) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent corner_smoothing");

  if (component) {
    component->corner_smoothing = value;
  }
}

auto interop::nav_agent_get_acceleration(std::uint64_t uuid, std::float_t* out_acceleration) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to get nav_agent acceleration");

  if (!component || !out_acceleration) {
    return;
  }

  *out_acceleration = component->max_acceleration;
}

auto interop::nav_agent_set_acceleration(std::uint64_t uuid, std::float_t acceleration) -> void {
  auto component = find_component<physics::nav_agent>(uuid, "Attempting to set nav_agent acceleration");

  if (!component) {
    return;
  }

  component->max_acceleration = acceleration;
}

auto interop::terrain_generate(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::float_t frequency, std::float_t amplitude, std::uint32_t octaves) -> void {
  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();

  terrain_module.generate(terrain::heightmap_generator_settings{width, depth, cell_size, frequency, amplitude, octaves});
}

auto interop::terrain_load(managed::utf8_view path, std::float_t cell_size, std::float_t height_scale) -> managed::bool32 {
  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();

  return terrain_module.load(std::filesystem::path{path.view()}, cell_size, height_scale);
}

auto interop::terrain_create(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::float_t* heights) -> managed::bool32 {
  if (!heights) {
    utility::logger<"scripting">::error("Attempting to call terrain_create with a null pointer");

    return false;
  }

  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();

  return terrain_module.create(width, depth, cell_size, std::span<const std::float_t>{heights, static_cast<std::size_t>(width) * depth});
}

auto interop::terrain_set_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::float_t* heights) -> managed::bool32 {
  if (!heights) {
    utility::logger<"scripting">::error("Attempting to call terrain_set_heights with a null pointer");

    return false;
  }

  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();

  return terrain_module.set_heights(x, z, width, depth, std::span<const std::float_t>{heights, static_cast<std::size_t>(width) * depth});
}

auto interop::terrain_get_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::float_t* out_heights) -> managed::bool32 {
  const auto heightmap = core::engine::get_module<terrain::terrain_module>().heightmap();

  if (!out_heights || !heightmap || !heightmap->contains_region(x, z, width, depth)) {
    return false;
  }

  for (auto row = std::uint32_t{0u}; row < depth; ++row) {
    for (auto column = std::uint32_t{0u}; column < width; ++column) {
      out_heights[static_cast<std::size_t>(row) * width + column] = heightmap->height_at(x + column, z + row);
    }
  }

  return true;
}

auto interop::terrain_get_size(std::uint32_t* out_width, std::uint32_t* out_depth, std::float_t* out_cell_size) -> void {
  if (!out_width || !out_depth || !out_cell_size) {
    utility::logger<"scripting">::error("Attempting to call terrain_get_size with a null pointer");

    return;
  }

  const auto heightmap = core::engine::get_module<terrain::terrain_module>().heightmap();

  *out_width = heightmap ? heightmap->width() : 0u;
  *out_depth = heightmap ? heightmap->depth() : 0u;
  *out_cell_size = heightmap ? heightmap->cell_size() : 0.0f;
}

auto interop::terrain_set_material(std::uint64_t material_uuid) -> void {
  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  terrain_module.set_material(material_uuid != 0u ? assets_module.load_material(math::uuid::from_value(material_uuid)) : assets::material_handle{});
}

auto interop::terrain_get_pixel_error() -> std::float_t {
  return core::engine::get_module<terrain::terrain_module>().pixel_error();
}

auto interop::terrain_set_pixel_error(std::float_t pixels) -> void {
  core::engine::get_module<terrain::terrain_module>().set_pixel_error(pixels);
}

auto interop::terrain_sample_height(math::vector2* world_xz, std::float_t* out_height) -> void {
  if (!world_xz || !out_height) {
    utility::logger<"scripting">::error("Attempting to call terrain_sample_height with a null pointer");

    return;
  }

  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();

  *out_height = terrain_module.sample_height(*world_xz);
}

auto interop::terrain_sample_normal(math::vector2* world_xz, math::vector3* out_normal) -> void {
  if (!world_xz || !out_normal) {
    utility::logger<"scripting">::error("Attempting to call terrain_sample_normal with a null pointer");

    return;
  }

  auto& terrain_module = core::engine::get_module<terrain::terrain_module>();

  *out_normal = terrain_module.sample_normal(*world_xz);
}

auto interop::math_noise_simplex(std::float_t x, std::float_t y, std::float_t z) -> std::float_t {
  return math::noise::simplex(x, y, z);
}

auto interop::math_noise_fractal(std::float_t x, std::float_t y, std::float_t z, std::uint32_t octaves, std::float_t lacunarity, std::float_t gain) -> std::float_t {
  return math::noise::fractal(x, y, z, octaves, lacunarity, gain);
}

} // namespace sbx::scripting
