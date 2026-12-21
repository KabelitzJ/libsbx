// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAVMESH_BUILDER_HPP_
#define LIBSBX_PHYSICS_NAV_NAVMESH_BUILDER_HPP_

#include <cstdint>
#include <span>
#include <vector>

#include <libsbx/math/vector3.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/async/worker_pool.hpp>

#include <libsbx/scenes/scene.hpp>

#include <libsbx/physics/nav/heightfield.hpp>
#include <libsbx/physics/nav/nav_geometry.hpp>
#include <libsbx/physics/nav/nav_settings.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

struct navmesh_build_result {
  navmesh mesh{};
  bool success{false};
}; // struct navmesh_build_result

/** @brief The navmeshes of all profiles from one bake, and the triangles when they are kept for runtime obstacles. */
struct navmesh_build_set {
  std::vector<navmesh_build_result> results{};
  nav_geometry geometry{};
}; // struct navmesh_build_set

/**
 * @brief Bakes a navmesh from triangles, in tiles when the map is larger than one tile.
 *
 * Tiles are baked independently, each from the triangles that touch it plus the border around it, so the result does not depend on how tiles are spread over workers.
 *
 * @param cfg Bake settings. A tile_size of 0 bakes the whole map as one tile.
 * @param vertices World space positions.
 * @param indices Three vertex indices per triangle.
 * @param areas One area id per triangle, or no_area_override for a triangle that takes the default area. May be empty or shorter than the triangle count.
 * @param regions The area regions, sorted by priority with the lowest first. They set the area of the walkable surface inside them after the triangle areas.
 * @param pool Where to run tile bakes in parallel, or null to bake on the calling thread.
 *
 * @return The navmesh, with success false if no tile produced a polygon or the tile layout is invalid.
 */
[[nodiscard]] auto build_navmesh_from_triangles(const config& cfg, std::span<const math::vector3> vertices, std::span<const std::uint32_t> indices, std::span<const std::uint8_t> areas = {}, std::span<const nav_area_region> regions = {}, memory::observer_ptr<async::worker_pool> pool = nullptr) -> navmesh_build_result;

[[nodiscard]] auto build_navmesh(const config& cfg, scenes::scene& scene) -> navmesh_build_result;

[[nodiscard]] auto build_navmesh(const nav_settings& settings, scenes::scene& scene) -> navmesh_build_result;


/**
 * @brief Bakes one navmesh per agent profile from the scene's walkable geometry.
 *
 * The triangles are gathered from the scene once and shared by all profiles, so each extra profile costs its own tiles and bake time but not a second gather.
 *
 * @param profiles The settings of each profile, indexed by profile id.
 * @param scene The scene whose colliders are baked.
 *
 * @return The result of each profile, in the same order, and the gathered triangles if any profile has runtime_obstacles set. A profile with no walkable surface has success false and an empty mesh.
 */
[[nodiscard]] auto build_navmeshes(std::span<const nav_settings> profiles, scenes::scene& scene) -> navmesh_build_set;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAVMESH_BUILDER_HPP_
