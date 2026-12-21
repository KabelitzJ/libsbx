// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAVMESH_HPP_
#define LIBSBX_PHYSICS_NAV_NAVMESH_HPP_

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/volume.hpp>

#include <libsbx/physics/nav/poly_mesh.hpp>
#include <libsbx/physics/nav/poly_mesh_detail.hpp>

namespace sbx::physics {

/**
 * @brief Identifies one polygon of one tile of a navmesh.
 *
 * Layout from the low bits: 24 bits polygon index, 24 bits tile index, 16 bits tile salt.
 * The salt of a live tile is never 0, so no valid reference equals null_poly_reference.
 * A reference to a tile that was rebuilt carries an old salt and fails is_valid_reference().
 */
using poly_reference = std::uint64_t;

inline constexpr auto null_poly_reference = poly_reference{0};

struct poly_reference_layout {
  inline static constexpr auto poly_bits = 24u;
  inline static constexpr auto tile_bits = 24u;
  inline static constexpr auto salt_bits = 16u;
  inline static constexpr auto poly_mask = (std::uint64_t{1} << poly_bits) - 1u;
  inline static constexpr auto tile_mask = (std::uint64_t{1} << tile_bits) - 1u;
  inline static constexpr auto salt_mask = (std::uint64_t{1} << salt_bits) - 1u;
}; // struct poly_reference_layout

/**
 * @brief Packs a salt, a tile index and a polygon index into a reference.
 *
 * @param salt Tile salt, 1 to 65535.
 * @param tile Index of the tile in navmesh::tiles.
 * @param poly Index of the polygon in the tile.
 *
 * @return The reference.
 */
[[nodiscard]] constexpr auto make_poly_reference(std::uint32_t salt, std::uint32_t tile, std::uint32_t poly) -> poly_reference {
  return (static_cast<poly_reference>(salt) << (poly_reference_layout::poly_bits + poly_reference_layout::tile_bits)) | (static_cast<poly_reference>(tile) << poly_reference_layout::poly_bits) | static_cast<poly_reference>(poly);
}

[[nodiscard]] constexpr auto poly_reference_salt(poly_reference reference) -> std::uint32_t {
  return static_cast<std::uint32_t>((reference >> (poly_reference_layout::poly_bits + poly_reference_layout::tile_bits)) & poly_reference_layout::salt_mask);
}

[[nodiscard]] constexpr auto poly_reference_tile(poly_reference reference) -> std::uint32_t {
  return static_cast<std::uint32_t>((reference >> poly_reference_layout::poly_bits) & poly_reference_layout::tile_mask);
}

[[nodiscard]] constexpr auto poly_reference_poly(poly_reference reference) -> std::uint32_t {
  return static_cast<std::uint32_t>(reference & poly_reference_layout::poly_mask);
}

/**
 * @brief How a polygon edge is stored in nav_tile::poly_neighbors.
 *
 * 0 is a wall, 1 to neighbor_max_poly is the index of the neighbouring polygon of the same tile plus one, and neighbor_portal_base plus a side from 0 to 3 is an edge on the tile border.
 */
struct neighbor_slot {
  inline static constexpr auto none = std::uint16_t{0};
  inline static constexpr auto portal_base = std::uint16_t{0xfff8};
  inline static constexpr auto max_poly_count = std::uint32_t{0xfff7};
}; // struct neighbor_slot

/**
 * @brief A connection from a polygon edge on a tile border to a polygon of the neighbouring tile.
 *
 * One edge can have several links when it overlaps several polygons of the other tile.
 */
struct nav_link {
  poly_reference target{null_poly_reference};
  std::uint32_t poly{0u};
  std::uint8_t edge{0u};
  std::uint8_t side{0u};
  std::float_t min{0.0f};
  std::float_t max{1.0f};
}; // struct nav_link

/**
 * @brief The navigation data of one square of the map, stored in flat arrays.
 *
 * Polygon data is laid out per polygon with max_verts_per_poly entries each: poly_verts holds vertex indices and poly_neighbors holds neighbor_slot values.
 */
struct nav_tile {
  std::int32_t tile_x{0};
  std::int32_t tile_z{0};
  std::uint32_t salt{1u};
  std::uint32_t max_verts_per_poly{0u};
  math::volume bounds{};
  std::vector<math::vector3> verts{};
  std::vector<std::uint16_t> poly_verts{};
  std::vector<std::uint16_t> poly_neighbors{};
  std::vector<std::uint8_t> poly_vert_counts{};
  std::vector<std::uint8_t> poly_areas{};
  std::vector<std::uint16_t> poly_flags{};
  std::vector<std::array<std::uint32_t, 4>> poly_details{};
  std::vector<math::vector3> detail_verts{};
  std::vector<std::array<std::uint32_t, 3>> detail_tris{};
  std::int32_t lookup_cells_x{0};
  std::int32_t lookup_cells_z{0};
  std::float_t lookup_cell_size{0.0f};
  std::float_t lookup_origin_x{0.0f};
  std::float_t lookup_origin_z{0.0f};
  std::vector<std::uint32_t> lookup_cell_starts{};
  std::vector<std::uint32_t> lookup_polys{};
  std::vector<nav_link> links{};
  std::vector<std::uint32_t> poly_link_starts{};

  [[nodiscard]] auto poly_count() const noexcept -> std::size_t {
    return poly_vert_counts.size();
  }
}; // struct nav_tile

/**
 * @brief A read only view of one polygon.
 *
 * Valid while the navmesh it came from is neither modified nor destroyed.
 */
class poly_view {

public:

  poly_view(const nav_tile& tile, std::uint32_t tile_index, std::uint32_t poly_index) noexcept
  : _tile{&tile},
    _tile_index{tile_index},
    _poly_index{poly_index} {}

  [[nodiscard]] auto reference() const noexcept -> poly_reference {
    return make_poly_reference(_tile->salt, _tile_index, _poly_index);
  }

  [[nodiscard]] auto tile() const noexcept -> const nav_tile& {
    return *_tile;
  }

  [[nodiscard]] auto tile_index() const noexcept -> std::uint32_t {
    return _tile_index;
  }

  [[nodiscard]] auto index() const noexcept -> std::uint32_t {
    return _poly_index;
  }

  [[nodiscard]] auto count() const noexcept -> std::size_t {
    return _tile->poly_vert_counts[_poly_index];
  }

  [[nodiscard]] auto vertex(std::size_t edge) const noexcept -> const math::vector3& {
    return _tile->verts[_tile->poly_verts[_base() + edge]];
  }

  [[nodiscard]] auto slot(std::size_t edge) const noexcept -> std::uint16_t {
    return _tile->poly_neighbors[_base() + edge];
  }

  /**
   * @brief The polygon of the same tile across an edge.
   *
   * @param edge Edge index, from 0 to count() - 1.
   *
   * @return The reference, or null_poly_reference for a wall and for an edge on the tile border.
   */
  [[nodiscard]] auto neighbor(std::size_t edge) const noexcept -> poly_reference {
    const auto value = slot(edge);

    if (value == neighbor_slot::none || value >= neighbor_slot::portal_base) {
      return null_poly_reference;
    }

    return make_poly_reference(_tile->salt, _tile_index, static_cast<std::uint32_t>(value) - 1u);
  }

  [[nodiscard]] auto is_portal(std::size_t edge) const noexcept -> bool {
    return slot(edge) >= neighbor_slot::portal_base;
  }

  /** @brief The links of this polygon, sorted by edge. Empty for a polygon with no tile border edge or a tile that is not connected. */
  [[nodiscard]] auto links() const noexcept -> std::span<const nav_link> {
    if (_poly_index + 1u >= _tile->poly_link_starts.size()) {
      return {};
    }

    const auto begin = _tile->poly_link_starts[_poly_index];
    const auto end = _tile->poly_link_starts[_poly_index + 1u];

    return std::span<const nav_link>{_tile->links.data() + begin, end - begin};
  }

  [[nodiscard]] auto area() const noexcept -> std::uint8_t {
    return _tile->poly_areas[_poly_index];
  }

  [[nodiscard]] auto flags() const noexcept -> std::uint16_t {
    return _tile->poly_flags[_poly_index];
  }

  [[nodiscard]] auto detail() const noexcept -> const std::array<std::uint32_t, 4>& {
    return _tile->poly_details[_poly_index];
  }

private:

  [[nodiscard]] auto _base() const noexcept -> std::size_t {
    return static_cast<std::size_t>(_poly_index) * _tile->max_verts_per_poly;
  }

  const nav_tile* _tile;
  std::uint32_t _tile_index;
  std::uint32_t _poly_index;

}; // class poly_view

/**
 * @brief A set of tiles that together describe where agents can walk.
 */
struct navmesh {
  std::vector<nav_tile> tiles{};
  math::volume bounds{};
  std::float_t walkable_climb{0.0f};
  std::int32_t grid_width{0};
  std::int32_t grid_height{0};
  std::vector<std::uint32_t> tile_grid{};

  /** @brief The index of the tile at a grid position, or none if the position is outside the grid or has no tile. */
  [[nodiscard]] auto tile_at(std::int32_t x, std::int32_t z) const noexcept -> std::uint32_t {
    if (x < 0 || z < 0 || x >= grid_width || z >= grid_height) {
      return none;
    }

    const auto value = tile_grid[static_cast<std::size_t>(z) * static_cast<std::size_t>(grid_width) + static_cast<std::size_t>(x)];

    return value == 0u ? none : value - 1u;
  }

  inline static constexpr auto none = std::uint32_t{0xffffffffu};
}; // struct navmesh

/** @brief Sizes of a navmesh, for the editor and the log. */
struct navmesh_stats {
  std::size_t tiles{0u};
  std::size_t polys{0u};
  std::size_t verts{0u};
  std::size_t links{0u};
  std::size_t bytes{0u};
}; // struct navmesh_stats

/**
 * @brief Counts what a navmesh holds and the memory its arrays take.
 *
 * @param mesh The navmesh.
 *
 * @return The counts. bytes is the capacity of every array, so it is what the navmesh occupies, not what it needs.
 */
[[nodiscard]] auto measure_navmesh(const navmesh& mesh) -> navmesh_stats;

/**
 * @brief Builds the polygon lookup grid that find_nearest_poly() searches.
 *
 * Call it after filling the polygon arrays of a tile by hand.
 * build_nav_tile() already calls it.
 *
 * @param tile The tile. Its lookup arrays are replaced.
 */
auto build_tile_lookup(nav_tile& tile) -> void;

/**
 * @brief Converts one finished poly mesh into a tile.
 *
 * Vertex and polygon positions are converted to world space.
 * When the poly mesh has a border, edges on its outer border are stored as portals.
 *
 * @param pmesh The poly mesh.
 * @param dmesh The matching detail mesh.
 * @param tile_x Tile column in the tile grid, 0 for a navmesh of one tile.
 * @param tile_z Tile row in the tile grid, 0 for a navmesh of one tile.
 *
 * @return The tile, or an empty tile with no polygons if the poly mesh has more polygons or vertices than a tile can hold.
 */
[[nodiscard]] auto build_nav_tile(const poly_mesh& pmesh, const poly_mesh_detail& dmesh, std::int32_t tile_x, std::int32_t tile_z) -> nav_tile;

/**
 * @brief Builds a navmesh of one tile from a poly mesh.
 *
 * @param pmesh The poly mesh.
 * @param dmesh The matching detail mesh.
 * @param walkable_climb Largest step an agent climbs, in world units.
 *
 * @return The navmesh. It has no tiles if the poly mesh has more polygons than a tile can hold.
 */
[[nodiscard]] auto build_runtime_navmesh(const poly_mesh& pmesh, const poly_mesh_detail& dmesh, std::float_t walkable_climb) -> navmesh;

/**
 * @brief Whether a reference names a polygon that exists in the navmesh right now.
 *
 * @param mesh The navmesh.
 * @param reference The reference to check.
 *
 * @return False for null_poly_reference, for an unknown tile or polygon and for a reference whose tile was rebuilt since.
 */
[[nodiscard]] auto is_valid_reference(const navmesh& mesh, poly_reference reference) -> bool;

/**
 * @brief Looks up a polygon.
 *
 * @param mesh The navmesh.
 * @param reference A reference for which is_valid_reference() holds.
 *
 * @return The view of the polygon.
 */
[[nodiscard]] auto poly_of(const navmesh& mesh, poly_reference reference) -> poly_view;

/**
 * @brief Calls a function for every polygon that can be entered from a polygon.
 *
 * @tparam Callback Callable taking the edge index and the neighbouring reference.
 *
 * @param mesh The navmesh.
 * @param poly The polygon to leave.
 * @param callback The function to call.
 */
template<typename Callback>
auto for_each_neighbor(const navmesh& mesh, const poly_view& poly, Callback&& callback) -> void {
  static_cast<void>(mesh);

  const auto count = poly.count();

  for (auto edge = std::size_t{0}; edge < count; ++edge) {
    if (const auto neighbor = poly.neighbor(edge); neighbor != null_poly_reference) {
      callback(edge, neighbor);
    }
  }

  for (const auto& link : poly.links()) {
    if (is_valid_reference(mesh, link.target)) {
      callback(static_cast<std::size_t>(link.edge), link.target);
    }
  }
}

/**
 * @brief Whether an edge leads to another polygon.
 *
 * @param mesh The navmesh.
 * @param poly The polygon.
 * @param edge Edge index, from 0 to poly.count() - 1.
 *
 * @return False if the edge is a wall.
 */
[[nodiscard]] auto edge_has_neighbor(const navmesh& mesh, const poly_view& poly, std::size_t edge) -> bool;

/**
 * @brief The polygon entered by crossing an edge at a point.
 *
 * @param mesh The navmesh.
 * @param poly The polygon to leave.
 * @param edge Edge index, from 0 to poly.count() - 1.
 * @param point A point on the edge, in world space.
 *
 * @return The reference, or null_poly_reference for a wall.
 */
[[nodiscard]] auto neighbor_across_edge(const navmesh& mesh, const poly_view& poly, std::size_t edge, const math::vector3& point) -> poly_reference;

/**
 * @brief Fills navmesh::grid_width, grid_height and tile_grid from the tile positions.
 *
 * @param mesh The navmesh.
 */
auto build_tile_grid(navmesh& mesh) -> void;

/**
 * @brief Computes the links of one tile to the tiles next to it.
 *
 * Only reads the neighbouring tiles, so different tiles can be connected at the same time.
 * Links the tile already had are replaced.
 *
 * @param mesh The navmesh.
 * @param tile_index Index of the tile in mesh.tiles.
 *
 * @return The links of the tile, sorted by polygon and edge, and the link start index of every polygon.
 */
[[nodiscard]] auto compute_tile_links(const navmesh& mesh, std::uint32_t tile_index) -> std::pair<std::vector<nav_link>, std::vector<std::uint32_t>>;

/**
 * @brief Rebuilds the tile grid of a navmesh and connects every tile to its neighbours.
 *
 * @param mesh The navmesh. Each tile needs tile_x and tile_z set and the grid size is taken from them.
 */
auto connect_tiles(navmesh& mesh) -> void;

/**
 * @brief Swaps a freshly baked tile into a navmesh while agents keep using the rest.
 *
 * A tile that was already there keeps its index and gets a new salt, so every reference into the old tile becomes invalid.
 * The tile and its four neighbours get their cross tile links recomputed.
 * A tile without polygons stays in the navmesh as an empty tile, so its salt keeps counting.
 *
 * @param mesh The navmesh.
 * @param tile The new tile with tile_x and tile_z set. Its lookup grid must be built, which build_nav_tile() does.
 *
 * @return True if the navmesh changed, false if the tile is empty and there was no tile at its position before.
 */
auto replace_tile(navmesh& mesh, nav_tile tile) -> bool;

[[nodiscard]] auto poly_center(const poly_view& poly) -> math::vector3;

[[nodiscard]] auto poly_center(const navmesh& mesh, poly_reference reference) -> math::vector3;

[[nodiscard]] auto closest_point_on_poly(const poly_view& poly, const math::vector3& point) -> math::vector3;

[[nodiscard]] auto closest_point_on_poly(const navmesh& mesh, poly_reference reference, const math::vector3& point) -> math::vector3;

[[nodiscard]] auto sample_height_on_poly(const navmesh& mesh, poly_reference reference, const math::vector3& point) -> std::float_t;

[[nodiscard]] auto poly_edge_midpoint(const poly_view& poly, std::uint32_t edge_index) -> math::vector3;

[[nodiscard]] auto poly_edge_midpoint(const navmesh& mesh, poly_reference reference, std::uint32_t edge_index) -> math::vector3;

/**
 * @brief Finds the polygon closest to a point.
 *
 * A polygon the point is above or below counts as distance 0 when the height difference is within walkable_climb.
 * Ties go to the lower tile, then the lower polygon index.
 *
 * @param mesh The navmesh.
 * @param point The point, in world space.
 *
 * @return The reference, or null_poly_reference if the navmesh has no polygons.
 */
[[nodiscard]] auto find_nearest_poly(const navmesh& mesh, const math::vector3& point) -> poly_reference;

[[nodiscard]] auto poly_portal_points(const navmesh& mesh, poly_reference from, poly_reference to, math::vector3& left, math::vector3& right) -> bool;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAVMESH_HPP_
