// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TERRAIN_TERRAIN_QUADTREE_HPP_
#define LIBSBX_TERRAIN_TERRAIN_QUADTREE_HPP_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/terrain/heightmap.hpp>

#include <libsbx/terrain/terrain_chunking.hpp>

namespace sbx::terrain {

/** @brief What a camera asks of the terrain's detail. */
struct terrain_view {
  math::vector3 position{0.0f, 0.0f, 0.0f};
  std::float_t tolerance{0.0f}; // height error accepted at a distance of one world unit, growing with the distance; for an orthographic camera, the error accepted everywhere
  bool is_orthographic{false};
}; // struct terrain_view

/**
 * @brief Chooses which terrain tiles to draw: small ones where a camera would notice a coarser surface, large ones everywhere else.
 *
 * It knows how far each tile's surface is off the full heightmap, but holds no meshes.
 */
class terrain_quadtree final {

public:

  /**
   * @brief Lays out the tiles of a heightmap. update() has to fill them in before the first select().
   *
   * @param map The heights, at least 2 x 2 samples.
   */
  explicit terrain_quadtree(const physics::heightmap& map)
  : _width{map.width()},
    _depth{map.depth()},
    _cell_size{map.cell_size()} {
    auto count = std::size_t{0u};

    do {
      _offsets.push_back(count);
      count += static_cast<std::size_t>(count_x(level_count() - 1u)) * count_z(level_count() - 1u);
    } while (count_x(level_count() - 1u) > 1u || count_z(level_count() - 1u) > 1u);

    _tiles.resize(count);
  }

  /**
   * @brief Detail levels, from the full heightmap up to one tile for the whole terrain.
   *
   * @return The number of levels, at least 1.
   */
  [[nodiscard]] auto level_count() const noexcept -> std::uint32_t {
    return static_cast<std::uint32_t>(_offsets.size());
  }

  /**
   * @brief Tiles of every level together.
   *
   * @return The number of tiles; index_of() stays below it.
   */
  [[nodiscard]] auto tile_count() const noexcept -> std::size_t {
    return _tiles.size();
  }

  /**
   * @brief Tiles of a level along X.
   *
   * @param level The detail level.
   *
   * @return The number of tiles.
   */
  [[nodiscard]] auto count_x(std::uint32_t level) const -> std::uint32_t {
    return terrain_tile_count(_width, level);
  }

  /**
   * @brief Tiles of a level along Z.
   *
   * @param level The detail level.
   *
   * @return The number of tiles.
   */
  [[nodiscard]] auto count_z(std::uint32_t level) const -> std::uint32_t {
    return terrain_tile_count(_depth, level);
  }

  /**
   * @brief A tile's place in a flat array of every tile.
   *
   * @param id The tile.
   *
   * @return The index, below tile_count().
   */
  [[nodiscard]] auto index_of(const terrain_tile_id& id) const -> std::size_t {
    return _offsets[id.level] + static_cast<std::size_t>(id.z) * count_x(id.level) + id.x;
  }

  /**
   * @brief How far a tile's surface is off the full heightmap at most.
   *
   * @param id The tile.
   *
   * @return The height error in world units, never below that of the tiles it covers.
   */
  [[nodiscard]] auto error_of(const terrain_tile_id& id) const -> std::float_t {
    return _tiles[index_of(id)].error;
  }

  /**
   * @brief How deep a tile's skirt has to hang to close the gap to any neighbor select() puts next to it.
   *
   * @param id The tile.
   *
   * @return The depth in world units.
   */
  [[nodiscard]] auto skirt_depth_of(const terrain_tile_id& id) const -> std::float_t {
    auto neighbor_error = error_of(id);

    // A neighbor is at most one level coarser, and a coarser tile's error is never below that of the tiles it covers.
    if (const auto level = id.level + 1u; level < level_count()) {
      const auto parent_x = id.x / 2u;
      const auto parent_z = id.z / 2u;

      for (auto z = parent_z == 0u ? 0u : parent_z - 1u; z <= std::min(parent_z + 1u, count_z(level) - 1u); ++z) {
        for (auto x = parent_x == 0u ? 0u : parent_x - 1u; x <= std::min(parent_x + 1u, count_x(level) - 1u); ++x) {
          neighbor_error = std::max(neighbor_error, error_of(terrain_tile_id{level, x, z}));
        }
      }
    }

    return error_of(id) + neighbor_error + 0.1f * _cell_size;
  }

  /**
   * @brief Marks the tiles that show a rectangle of samples for the next update().
   *
   * @param x First sample along X.
   * @param z First sample along Z.
   * @param width Samples along X, at least 1.
   * @param depth Samples along Z, at least 1.
   */
  auto mark_dirty(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth) -> void {
    for (auto level = std::uint32_t{0u}; level < level_count(); ++level) {
      const auto span = terrain_tile_cells << level;

      // Neighbors share the samples on their border.
      const auto first_x = x == 0u ? 0u : (x - 1u) / span;
      const auto first_z = z == 0u ? 0u : (z - 1u) / span;
      const auto last_x = std::min((x + width - 1u) / span, count_x(level) - 1u);
      const auto last_z = std::min((z + depth - 1u) / span, count_z(level) - 1u);

      for (auto tile_z = first_z; tile_z <= last_z; ++tile_z) {
        for (auto tile_x = first_x; tile_x <= last_x; ++tile_x) {
          _tiles[index_of(terrain_tile_id{level, tile_x, tile_z})].is_dirty = true;
        }
      }
    }

    _has_dirty = true;
  }

  /**
   * @brief Measures every marked tile again; at first, that is every tile.
   *
   * @param map The heights, of the size this was made with.
   *
   * @return The measured tiles, whose meshes are out of date.
   */
  auto update(const physics::heightmap& map) -> std::vector<terrain_tile_id> {
    auto updated = std::vector<terrain_tile_id>{};

    if (!_has_dirty) {
      return updated;
    }

    _has_dirty = false;

    // Finest first: a tile's error builds on those of the tiles it covers.
    for (auto level = std::uint32_t{0u}; level < level_count(); ++level) {
      for (auto z = std::uint32_t{0u}; z < count_z(level); ++z) {
        for (auto x = std::uint32_t{0u}; x < count_x(level); ++x) {
          const auto id = terrain_tile_id{level, x, z};

          if (_tiles[index_of(id)].is_dirty) {
            _measure(map, id);
            updated.push_back(id);
          }
        }
      }
    }

    return updated;
  }

  /**
   * @brief Chooses the tiles to draw. Together they cover the terrain once, and neighbors are at most one level apart.
   *
   * A tile that was split the last time is only merged again once its error is well within the tolerance, so a camera at the border doesn't switch back and forth.
   *
   * @param views The cameras; each gets at least the detail it needs. Without one, the terrain is a single tile.
   *
   * @return The chosen tiles.
   */
  [[nodiscard]] auto select(std::span<const terrain_view> views) -> std::vector<terrain_tile_id> {
    auto selected = std::vector<terrain_tile_id>{};

    _select(terrain_tile_id{level_count() - 1u, 0u, 0u}, views, selected);
    _balance(selected);

    return selected;
  }

private:

  // How much of the tolerance a split tile's error has to fall below to merge.
  inline static constexpr auto merge_share = 0.8f;

  struct tile_data {
    std::float_t min_height{0.0f};
    std::float_t max_height{0.0f};
    std::float_t error{0.0f};
    bool is_dirty{true};
    bool is_split{false}; // by the last select()
  }; // struct tile_data

  // Calls function(child) for the up to four tiles of the next finer level that a tile covers.
  template<typename Function>
  auto _for_each_child(const terrain_tile_id& id, Function&& function) const -> void {
    const auto level = id.level - 1u;

    for (auto z = id.z * 2u; z < std::min(id.z * 2u + 2u, count_z(level)); ++z) {
      for (auto x = id.x * 2u; x < std::min(id.x * 2u + 2u, count_x(level)); ++x) {
        function(terrain_tile_id{level, x, z});
      }
    }
  }

  auto _measure(const physics::heightmap& map, const terrain_tile_id& id) -> void {
    auto& tile = _tiles[index_of(id)];

    tile.is_dirty = false;
    tile.min_height = std::numeric_limits<std::float_t>::max();
    tile.max_height = std::numeric_limits<std::float_t>::lowest();
    tile.error = 0.0f;

    const auto lines_x = terrain_tile_lines(id.x, id.level, map.width());
    const auto lines_z = terrain_tile_lines(id.z, id.level, map.depth());

    if (id.level == 0u) {
      for (const auto z : lines_z) {
        for (const auto x : lines_x) {
          tile.min_height = std::min(tile.min_height, map.height_at(x, z));
          tile.max_height = std::max(tile.max_height, map.height_at(x, z));
        }
      }

      return;
    }

    auto child_error = 0.0f;

    _for_each_child(id, [&](const terrain_tile_id& child_id) {
      const auto& child = _tiles[index_of(child_id)];

      tile.min_height = std::min(tile.min_height, child.min_height);
      tile.max_height = std::max(tile.max_height, child.max_height);
      child_error = std::max(child_error, child.error);
    });

    // The largest height difference to the next finer level, at the samples this one skips. That level's own error comes on top.
    const auto step = std::uint32_t{1u} << (id.level - 1u);

    for (auto row = std::size_t{0u}; row + 1u < lines_z.size(); ++row) {
      for (auto column = std::size_t{0u}; column + 1u < lines_x.size(); ++column) {
        const auto x0 = lines_x[column];
        const auto x1 = lines_x[column + 1u];
        const auto z0 = lines_z[row];
        const auto z1 = lines_z[row + 1u];

        const auto h00 = map.height_at(x0, z0);
        const auto h10 = map.height_at(x1, z0);
        const auto h01 = map.height_at(x0, z1);
        const auto h11 = map.height_at(x1, z1);

        for (const auto z : {z0, std::min(z0 + step, z1), z1}) {
          for (const auto x : {x0, std::min(x0 + step, x1), x1}) {
            const auto u = static_cast<std::float_t>(x - x0) / static_cast<std::float_t>(x1 - x0);
            const auto v = static_cast<std::float_t>(z - z0) / static_cast<std::float_t>(z1 - z0);
            const auto surface = u + v <= 1.0f ? h00 + (h10 - h00) * u + (h01 - h00) * v : h11 + (h01 - h11) * (1.0f - u) + (h10 - h11) * (1.0f - v);

            tile.error = std::max(tile.error, std::abs(map.height_at(x, z) - surface));
          }
        }
      }
    }

    tile.error += child_error;
  }

  [[nodiscard]] auto _needs_split(const terrain_tile_id& id, std::span<const terrain_view> views) const -> bool {
    const auto& tile = _tiles[index_of(id)];
    const auto span = terrain_tile_cells << id.level;

    const auto min_x = (static_cast<std::float_t>(id.x * span) - static_cast<std::float_t>(_width - 1u) * 0.5f) * _cell_size;
    const auto min_z = (static_cast<std::float_t>(id.z * span) - static_cast<std::float_t>(_depth - 1u) * 0.5f) * _cell_size;
    const auto size = static_cast<std::float_t>(span) * _cell_size;

    return std::ranges::any_of(views, [&](const terrain_view& view) {
      const auto offset = math::vector3{
        std::max({min_x - view.position.x(), 0.0f, view.position.x() - (min_x + size)}),
        std::max({tile.min_height - view.position.y(), 0.0f, view.position.y() - tile.max_height}),
        std::max({min_z - view.position.z(), 0.0f, view.position.z() - (min_z + size)})
      };

      const auto accepted = view.tolerance * (view.is_orthographic ? 1.0f : offset.length());

      return tile.error > accepted * (tile.is_split ? merge_share : 1.0f);
    });
  }

  auto _select(const terrain_tile_id& id, std::span<const terrain_view> views, std::vector<terrain_tile_id>& selected) -> void {
    auto& tile = _tiles[index_of(id)];

    tile.is_split = id.level > 0u && _needs_split(id, views);

    if (!tile.is_split) {
      selected.push_back(id);
      return;
    }

    _for_each_child(id, [&](const terrain_tile_id& child) { _select(child, views, selected); });
  }

  // Splits tiles until no neighbors are more than one level apart, which is what the skirts are made for.
  auto _balance(std::vector<terrain_tile_id>& selected) const -> void {
    const auto columns = count_x(0u);
    const auto rows = count_z(0u);

    // The chosen level over each finest tile.
    auto levels = std::vector<std::uint32_t>(static_cast<std::size_t>(columns) * rows);

    const auto fill = [&](const terrain_tile_id& id) {
      for (auto z = id.z << id.level; z < std::min((id.z + 1u) << id.level, rows); ++z) {
        for (auto x = id.x << id.level; x < std::min((id.x + 1u) << id.level, columns); ++x) {
          levels[static_cast<std::size_t>(z) * columns + x] = id.level;
        }
      }
    };

    const auto has_much_finer_neighbor = [&](const terrain_tile_id& id) {
      const auto first_x = id.x << id.level;
      const auto first_z = id.z << id.level;
      const auto end_x = std::min((id.x + 1u) << id.level, columns);
      const auto end_z = std::min((id.z + 1u) << id.level, rows);

      const auto is_much_finer = [&](std::uint32_t x, std::uint32_t z) {
        return levels[static_cast<std::size_t>(z) * columns + x] + 1u < id.level;
      };

      for (auto z = first_z; z < end_z; ++z) {
        if ((first_x > 0u && is_much_finer(first_x - 1u, z)) || (end_x < columns && is_much_finer(end_x, z))) {
          return true;
        }
      }

      for (auto x = first_x; x < end_x; ++x) {
        if ((first_z > 0u && is_much_finer(x, first_z - 1u)) || (end_z < rows && is_much_finer(x, end_z))) {
          return true;
        }
      }

      return false;
    };

    for (const auto& id : selected) {
      fill(id);
    }

    for (auto has_changed = true; has_changed;) {
      has_changed = false;

      for (auto index = std::size_t{0u}; index < selected.size();) {
        const auto id = selected[index];

        if (id.level < 2u || !has_much_finer_neighbor(id)) {
          ++index;
          continue;
        }

        // The last tile takes this one's place and is looked at next; the children follow at the end.
        selected[index] = selected.back();
        selected.pop_back();

        _for_each_child(id, [&](const terrain_tile_id& child) {
          selected.push_back(child);
          fill(child);
        });

        has_changed = true;
      }
    }
  }

  std::uint32_t _width{0u};
  std::uint32_t _depth{0u};
  std::float_t _cell_size{1.0f};
  std::vector<std::size_t> _offsets{}; // each level's first tile in _tiles
  std::vector<tile_data> _tiles{};
  bool _has_dirty{true};

}; // class terrain_quadtree

} // namespace sbx::terrain

#endif // LIBSBX_TERRAIN_TERRAIN_QUADTREE_HPP_
