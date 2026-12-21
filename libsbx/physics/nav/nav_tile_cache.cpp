// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/nav_tile_cache.hpp>

#include <algorithm>
#include <cmath>

#include <libsbx/physics/nav/compact_heightfield.hpp>

namespace sbx::physics {

nav_tile_cache::~nav_tile_cache() {
  _finish_batch();
}

auto nav_tile_cache::reset(nav_geometry geometry, std::span<const nav_settings> profiles) -> void {
  clear();

  _geometry = std::move(geometry);

  for (const auto& settings : profiles) {
    auto state = profile_state{};

    state.cfg = to_config(settings);
    state.enabled = settings.runtime_obstacles != 0 && !_geometry.empty();

    if (state.enabled) {
      auto bounds = math::volume{};

      state.enabled = make_tile_layout(state.cfg, _geometry.vertices, bounds, state.layout);
    }

    _ready = _ready || state.enabled;
    _profiles.push_back(state);
  }

  if (!_ready) {
    _geometry = nav_geometry{};
    _profiles.clear();
  }
}

auto nav_tile_cache::clear() -> void {
  _finish_batch();

  _ready = false;
  _geometry = nav_geometry{};
  _profiles.clear();
  _obstacles.clear();
  _dirty.clear();
  _next_id = 1u;
}

auto nav_tile_cache::add_obstacle(const nav_obstacle& obstacle) -> nav_obstacle_id {
  if (!_ready) {
    return 0u;
  }

  const auto id = _next_id++;

  _obstacles.push_back(obstacle_entry{id, obstacle});
  _mark_dirty(obstacle);

  return id;
}

auto nav_tile_cache::remove_obstacle(nav_obstacle_id id) -> bool {
  const auto entry = std::find_if(_obstacles.begin(), _obstacles.end(), [id](const obstacle_entry& other) {
    return other.id == id;
  });

  if (entry == _obstacles.end()) {
    return false;
  }

  const auto obstacle = entry->obstacle;

  _obstacles.erase(entry);
  _mark_dirty(obstacle);

  return true;
}

auto nav_tile_cache::update(std::span<navmesh> meshes, memory::observer_ptr<async::worker_pool> pool) -> bool {
  _pool = pool;

  auto swapped = false;

  if (_batch) {
    if (!_batch->counter.is_done()) {
      return false;
    }

    _pool->wait(_batch->counter);

    swapped = _swap_results(meshes);
    _batch.reset();
  }

  if (!_ready || _dirty.empty()) {
    return swapped;
  }

  std::sort(_dirty.begin(), _dirty.end());
  _dirty.erase(std::unique(_dirty.begin(), _dirty.end()), _dirty.end());

  const auto has_workers = pool && pool->worker_count() > 0u;
  const auto batch_size = has_workers ? std::max(std::size_t{1u}, static_cast<std::size_t>(pool->worker_count()) / 2u) : std::size_t{2u};
  const auto count = std::min(batch_size, _dirty.size());

  _batch = std::make_unique<rebuild_batch>();
  _batch->obstacles.reserve(_obstacles.size());

  for (const auto& entry : _obstacles) {
    _batch->obstacles.push_back(entry.obstacle);
  }

  _batch->jobs.resize(count);

  for (auto i = std::size_t{0}; i < count; ++i) {
    _batch->jobs[i].key = _dirty[i];
  }

  _dirty.erase(_dirty.begin(), _dirty.begin() + static_cast<std::ptrdiff_t>(count));

  if (!has_workers) {
    for (auto& job : _batch->jobs) {
      _run(*_batch, job);
    }

    swapped = _swap_results(meshes) || swapped;
    _batch.reset();

    return swapped;
  }

  for (auto& job : _batch->jobs) {
    pool->schedule(_batch->counter, [this, batch = _batch.get(), &job]() {
      _run(*batch, job);
    });
  }

  return swapped;
}

auto nav_tile_cache::pending_tiles() const noexcept -> std::size_t {
  return _dirty.size() + (_batch ? _batch->jobs.size() : std::size_t{0u});
}

auto nav_tile_cache::bytes() const noexcept -> std::size_t {
  return _geometry.vertices.capacity() * sizeof(math::vector3) + _geometry.indices.capacity() * sizeof(std::uint32_t) + _geometry.areas.capacity() * sizeof(std::uint8_t);
}

// The key sorts by profile, then row, then column, so batches and swaps happen in the same order for the same inputs.
auto nav_tile_cache::_make_key(std::size_t profile, std::int32_t x, std::int32_t z) noexcept -> std::uint64_t {
  return (static_cast<std::uint64_t>(profile) << 48u) | (static_cast<std::uint64_t>(z) << 24u) | static_cast<std::uint64_t>(x);
}

auto nav_tile_cache::_mark_dirty(const nav_obstacle& obstacle) -> void {
  const auto is_box = obstacle.shape == nav_obstacle_shape::box;
  const auto cos_yaw = is_box ? std::cos(obstacle.yaw) : 1.0f;
  const auto sin_yaw = is_box ? std::sin(obstacle.yaw) : 0.0f;
  const auto local_z = is_box ? obstacle.half_extents.z() : obstacle.half_extents.x();

  const auto reach_x = is_box ? std::abs(cos_yaw) * obstacle.half_extents.x() + std::abs(sin_yaw) * local_z : obstacle.half_extents.x();
  const auto reach_z = is_box ? std::abs(sin_yaw) * obstacle.half_extents.x() + std::abs(cos_yaw) * local_z : local_z;

  const auto low = math::vector3{obstacle.center.x() - reach_x, 0.0f, obstacle.center.z() - reach_z};
  const auto high = math::vector3{obstacle.center.x() + reach_x, 0.0f, obstacle.center.z() + reach_z};

  for (auto profile = std::size_t{0}; profile < _profiles.size(); ++profile) {
    const auto& state = _profiles[profile];

    if (!state.enabled) {
      continue;
    }

    auto x0 = std::int32_t{0};
    auto x1 = std::int32_t{0};
    auto z0 = std::int32_t{0};
    auto z1 = std::int32_t{0};

    box_tile_range(state.layout, state.cfg.cell_size, low, high, x0, x1, z0, z1);

    for (auto z = z0; z <= z1; ++z) {
      for (auto x = x0; x <= x1; ++x) {
        _dirty.push_back(_make_key(profile, x, z));
      }
    }
  }
}

auto nav_tile_cache::_run(const rebuild_batch& batch, rebuild_job& job) const -> void {
  thread_local auto scratch = tile_scratch{};
  thread_local auto triangles = std::vector<std::uint32_t>{};
  thread_local auto relevant = std::vector<nav_obstacle>{};

  const auto profile = static_cast<std::size_t>(job.key >> 48u);
  const auto tile_z = static_cast<std::int32_t>((job.key >> 24u) & 0xffffffu);
  const auto tile_x = static_cast<std::int32_t>(job.key & 0xffffffu);

  const auto& state = _profiles[profile];

  relevant.clear();

  for (const auto& obstacle : batch.obstacles) {
    const auto is_box = obstacle.shape == nav_obstacle_shape::box;
    const auto extent = std::max(obstacle.half_extents.x(), is_box ? obstacle.half_extents.z() : 0.0f) * (is_box ? 1.4143f : 1.0f);
    const auto low = math::vector3{obstacle.center.x() - extent, 0.0f, obstacle.center.z() - extent};
    const auto high = math::vector3{obstacle.center.x() + extent, 0.0f, obstacle.center.z() + extent};

    auto x0 = std::int32_t{0};
    auto x1 = std::int32_t{0};
    auto z0 = std::int32_t{0};
    auto z1 = std::int32_t{0};

    box_tile_range(state.layout, state.cfg.cell_size, low, high, x0, x1, z0, z1);

    if (tile_x >= x0 && tile_x <= x1 && tile_z >= z0 && tile_z <= z1) {
      relevant.push_back(obstacle);
    }
  }

  collect_tile_triangles(state.layout, state.cfg.cell_size, _geometry.vertices, _geometry.indices, tile_x, tile_z, triangles);

  if (!triangles.empty()) {
    job.result = bake_tile(state.cfg, state.layout, _geometry.vertices, _geometry.indices, _geometry.areas, triangles, relevant, _geometry.regions, tile_x, tile_z, scratch);
  }

  job.result.tile.tile_x = tile_x;
  job.result.tile.tile_z = tile_z;
}

auto nav_tile_cache::_swap_results(std::span<navmesh> meshes) -> bool {
  auto swapped = false;

  for (auto& job : _batch->jobs) {
    const auto profile = static_cast<std::size_t>(job.key >> 48u);

    if (job.result.failed || profile >= meshes.size()) {
      continue;
    }

    swapped = replace_tile(meshes[profile], std::move(job.result.tile)) || swapped;
  }

  return swapped;
}

auto nav_tile_cache::_finish_batch() noexcept -> void {
  if (!_batch) {
    return;
  }

  try {
    _pool->wait(_batch->counter);
  } catch (...) {
  }

  _batch.reset();
}

} // namespace sbx::physics
