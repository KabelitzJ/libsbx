// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_TILE_CACHE_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_TILE_CACHE_HPP_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/math/vector3.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/async/job.hpp>
#include <libsbx/async/worker_pool.hpp>

#include <libsbx/physics/nav/heightfield.hpp>
#include <libsbx/physics/nav/nav_geometry.hpp>
#include <libsbx/physics/nav/nav_obstacle.hpp>
#include <libsbx/physics/nav/nav_settings.hpp>
#include <libsbx/physics/nav/nav_tile_bake.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

/** @brief Identifies an obstacle added to a nav_tile_cache. 0 is never a valid id. */
using nav_obstacle_id = std::uint32_t;

/**
 * @brief Rebuilds the tiles of a navmesh when obstacles are added or removed at runtime.
 *
 * The cache keeps the walkable triangles of the bake and nothing per tile.
 * A rebuild gathers the triangles of one tile, carves the obstacles into its heightfield and runs the normal tile pipeline, so a tile costs memory only while it is being rebuilt.
 * Rebuilds run on the worker pool in small batches.
 * The old tile stays in the navmesh until its replacement is done and is swapped in by update(), which the owner calls at a fixed point of the frame.
 *
 * Only profiles baked with nav_settings::runtime_obstacles take part.
 */
class nav_tile_cache : public utility::noncopyable {

public:

  nav_tile_cache() = default;

  ~nav_tile_cache();

  /**
   * @brief Starts caching for a fresh bake or a loaded file and drops every obstacle.
   *
   * Waits for tiles that are still being rebuilt.
   *
   * @param geometry The walkable triangles. Empty geometry, or no profile with runtime_obstacles, leaves the cache not ready.
   * @param profiles The settings of each profile, indexed by profile id.
   */
  auto reset(nav_geometry geometry, std::span<const nav_settings> profiles) -> void;

  /** @brief Drops the geometry and every obstacle, waiting for tiles that are still being rebuilt. */
  auto clear() -> void;

  /** @brief Whether obstacles can be added, which needs geometry and a profile with runtime_obstacles. */
  [[nodiscard]] auto ready() const noexcept -> bool {
    return _ready;
  }

  /**
   * @brief Adds an obstacle and marks the tiles under it for a rebuild.
   *
   * @param obstacle The obstacle in world space.
   *
   * @return Its id, or 0 if the cache is not ready.
   */
  auto add_obstacle(const nav_obstacle& obstacle) -> nav_obstacle_id;

  /**
   * @brief Removes an obstacle and marks the tiles under it for a rebuild.
   *
   * @param id The id add_obstacle() returned.
   *
   * @return False if there is no such obstacle.
   */
  auto remove_obstacle(nav_obstacle_id id) -> bool;

  /**
   * @brief Swaps finished tiles into the navmeshes and starts the next batch of rebuilds.
   *
   * Call it once per frame at a fixed point, before anything reads the navmeshes.
   * A pool without workers rebuilds the tiles inside this call.
   *
   * @param meshes The navmesh of each profile, indexed by profile id. They must not be resized or replaced between calls while tiles are being rebuilt.
   * @param pool The pool to rebuild on, or null to rebuild on the calling thread.
   *
   * @return True if at least one tile was swapped, so references into the changed tiles are now stale.
   */
  [[nodiscard]] auto update(std::span<navmesh> meshes, memory::observer_ptr<async::worker_pool> pool) -> bool;

  /** @brief Tiles that are waiting for a rebuild or being rebuilt. */
  [[nodiscard]] auto pending_tiles() const noexcept -> std::size_t;

  [[nodiscard]] auto obstacle_count() const noexcept -> std::size_t {
    return _obstacles.size();
  }

  /** @brief The kept triangles, which a file stores so that a loaded navmesh can take obstacles too. */
  [[nodiscard]] auto geometry() const noexcept -> const nav_geometry& {
    return _geometry;
  }

  /** @brief Memory held by the kept triangles in bytes. */
  [[nodiscard]] auto bytes() const noexcept -> std::size_t;

private:

  struct profile_state {
    config cfg{};
    tile_layout layout{};
    bool enabled{false};
  }; // struct profile_state

  struct obstacle_entry {
    nav_obstacle_id id{0u};
    nav_obstacle obstacle{};
  }; // struct obstacle_entry

  struct rebuild_job {
    std::uint64_t key{0u};
    tile_bake_result result{};
  }; // struct rebuild_job

  struct rebuild_batch {
    async::job_counter counter{};
    std::vector<rebuild_job> jobs{};
    std::vector<nav_obstacle> obstacles{};
  }; // struct rebuild_batch

  [[nodiscard]] static auto _make_key(std::size_t profile, std::int32_t x, std::int32_t z) noexcept -> std::uint64_t;

  auto _mark_dirty(const nav_obstacle& obstacle) -> void;

  auto _run(const rebuild_batch& batch, rebuild_job& job) const -> void;

  auto _swap_results(std::span<navmesh> meshes) -> bool;

  auto _finish_batch() noexcept -> void;

  bool _ready{false};
  nav_geometry _geometry{};
  std::vector<profile_state> _profiles{};
  std::vector<obstacle_entry> _obstacles{};
  nav_obstacle_id _next_id{1u};
  std::vector<std::uint64_t> _dirty{};
  std::unique_ptr<rebuild_batch> _batch{};
  memory::observer_ptr<async::worker_pool> _pool{};

}; // class nav_tile_cache

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_TILE_CACHE_HPP_
