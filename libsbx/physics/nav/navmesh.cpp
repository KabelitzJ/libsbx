// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/navmesh.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>

namespace sbx::physics {

auto build_tile_lookup(nav_tile& tile) -> void {
  constexpr auto target_cell_size = 4.0f;
  constexpr auto max_cells_per_side = 512.0f;

  tile.lookup_cells_x = 0;
  tile.lookup_cells_z = 0;
  tile.lookup_cell_starts.clear();
  tile.lookup_polys.clear();

  const auto count = tile.poly_count();

  if (count == 0u) {
    return;
  }

  auto min_x = std::numeric_limits<std::float_t>::max();
  auto min_z = std::numeric_limits<std::float_t>::max();
  auto max_x = std::numeric_limits<std::float_t>::lowest();
  auto max_z = std::numeric_limits<std::float_t>::lowest();

  for (const auto& vertex : tile.verts) {
    min_x = std::min(min_x, vertex.x());
    min_z = std::min(min_z, vertex.z());
    max_x = std::max(max_x, vertex.x());
    max_z = std::max(max_z, vertex.z());
  }

  tile.lookup_origin_x = min_x;
  tile.lookup_origin_z = min_z;
  tile.lookup_cell_size = std::max(target_cell_size, std::max(max_x - min_x, max_z - min_z) / max_cells_per_side);
  tile.lookup_cells_x = static_cast<std::int32_t>((max_x - min_x) / tile.lookup_cell_size) + 1;
  tile.lookup_cells_z = static_cast<std::int32_t>((max_z - min_z) / tile.lookup_cell_size) + 1;

  const auto cell_count = static_cast<std::size_t>(tile.lookup_cells_x) * static_cast<std::size_t>(tile.lookup_cells_z);

  const auto cell_range = [&](std::uint32_t poly, std::int32_t& first_x, std::int32_t& last_x, std::int32_t& first_z, std::int32_t& last_z) {
    auto poly_min_x = std::numeric_limits<std::float_t>::max();
    auto poly_min_z = std::numeric_limits<std::float_t>::max();
    auto poly_max_x = std::numeric_limits<std::float_t>::lowest();
    auto poly_max_z = std::numeric_limits<std::float_t>::lowest();

    const auto view = poly_view{tile, 0u, poly};

    for (auto edge = std::size_t{0}; edge < view.count(); ++edge) {
      const auto& vertex = view.vertex(edge);

      poly_min_x = std::min(poly_min_x, vertex.x());
      poly_min_z = std::min(poly_min_z, vertex.z());
      poly_max_x = std::max(poly_max_x, vertex.x());
      poly_max_z = std::max(poly_max_z, vertex.z());
    }

    first_x = std::clamp(static_cast<std::int32_t>(std::floor((poly_min_x - tile.lookup_origin_x) / tile.lookup_cell_size)), 0, tile.lookup_cells_x - 1);
    last_x = std::clamp(static_cast<std::int32_t>(std::floor((poly_max_x - tile.lookup_origin_x) / tile.lookup_cell_size)), 0, tile.lookup_cells_x - 1);
    first_z = std::clamp(static_cast<std::int32_t>(std::floor((poly_min_z - tile.lookup_origin_z) / tile.lookup_cell_size)), 0, tile.lookup_cells_z - 1);
    last_z = std::clamp(static_cast<std::int32_t>(std::floor((poly_max_z - tile.lookup_origin_z) / tile.lookup_cell_size)), 0, tile.lookup_cells_z - 1);
  };

  tile.lookup_cell_starts.assign(cell_count + 1u, 0u);

  auto first_x = std::int32_t{0};
  auto last_x = std::int32_t{0};
  auto first_z = std::int32_t{0};
  auto last_z = std::int32_t{0};

  for (auto poly = std::uint32_t{0}; poly < count; ++poly) {
    cell_range(poly, first_x, last_x, first_z, last_z);

    for (auto z = first_z; z <= last_z; ++z) {
      for (auto x = first_x; x <= last_x; ++x) {
        ++tile.lookup_cell_starts[static_cast<std::size_t>(z) * static_cast<std::size_t>(tile.lookup_cells_x) + static_cast<std::size_t>(x) + 1u];
      }
    }
  }

  for (auto cell = std::size_t{0}; cell < cell_count; ++cell) {
    tile.lookup_cell_starts[cell + 1u] += tile.lookup_cell_starts[cell];
  }

  tile.lookup_polys.resize(tile.lookup_cell_starts.back());

  auto cursor = std::vector<std::uint32_t>(tile.lookup_cell_starts.begin(), tile.lookup_cell_starts.end() - 1);

  for (auto poly = std::uint32_t{0}; poly < count; ++poly) {
    cell_range(poly, first_x, last_x, first_z, last_z);

    for (auto z = first_z; z <= last_z; ++z) {
      for (auto x = first_x; x <= last_x; ++x) {
        const auto cell = static_cast<std::size_t>(z) * static_cast<std::size_t>(tile.lookup_cells_x) + static_cast<std::size_t>(x);

        tile.lookup_polys[cursor[cell]++] = poly;
      }
    }
  }
}

[[nodiscard]] auto build_nav_tile(const poly_mesh& pmesh, const poly_mesh_detail& dmesh, std::int32_t tile_x, std::int32_t tile_z) -> nav_tile {
  auto tile = nav_tile{};
  tile.tile_x = tile_x;
  tile.tile_z = tile_z;
  tile.bounds = pmesh.bounds;

  const auto has_portals = pmesh.border_size > 0;
  const auto max_polys = has_portals ? std::uint32_t{0x7fffu} : neighbor_slot::max_poly_count;

  if (pmesh.num_polys <= 0 || static_cast<std::uint32_t>(pmesh.num_polys) > max_polys || pmesh.num_verts <= 0 || pmesh.num_verts >= static_cast<std::int32_t>(mesh_null_index)) {
    return tile;
  }

  const auto nvp = static_cast<std::size_t>(pmesh.max_verts_per_poly);
  const auto poly_count = static_cast<std::size_t>(pmesh.num_polys);

  tile.max_verts_per_poly = static_cast<std::uint32_t>(nvp);
  tile.verts.reserve(static_cast<std::size_t>(pmesh.num_verts));

  for (auto i = std::int32_t{0}; i < pmesh.num_verts; ++i) {
    const auto wx = pmesh.bounds.min().x() + static_cast<std::float_t>(pmesh.verts[static_cast<std::size_t>(i) * 3u + 0u]) * pmesh.cell_size;
    const auto wy = pmesh.bounds.min().y() + static_cast<std::float_t>(pmesh.verts[static_cast<std::size_t>(i) * 3u + 1u]) * pmesh.cell_height;
    const auto wz = pmesh.bounds.min().z() + static_cast<std::float_t>(pmesh.verts[static_cast<std::size_t>(i) * 3u + 2u]) * pmesh.cell_size;

    tile.verts.push_back(math::vector3{wx, wy, wz});
  }

  tile.detail_verts.reserve(dmesh.verts.size());

  for (const auto& v : dmesh.verts) {
    tile.detail_verts.push_back(math::vector3{v[0], v[1], v[2]});
  }

  tile.detail_tris.assign(dmesh.tris.begin(), dmesh.tris.end());

  tile.poly_verts.assign(poly_count * nvp, mesh_null_index);
  tile.poly_neighbors.assign(poly_count * nvp, neighbor_slot::none);
  tile.poly_vert_counts.assign(poly_count, std::uint8_t{0});
  tile.poly_areas.assign(poly_count, std::uint8_t{0});
  tile.poly_flags.assign(poly_count, std::uint16_t{0});
  tile.poly_details.assign(poly_count, std::array<std::uint32_t, 4>{0u, 0u, 0u, 0u});

  for (auto i = std::size_t{0}; i < poly_count; ++i) {
    const auto poly = &pmesh.polys[i * nvp * 2u];
    auto count = std::size_t{0};

    for (auto j = std::size_t{0}; j < nvp; ++j) {
      if (poly[j] == mesh_null_index) {
        break;
      }

      tile.poly_verts[i * nvp + j] = poly[j];

      const auto neighbor = poly[nvp + j];

      if (neighbor == mesh_null_index) {
        tile.poly_neighbors[i * nvp + j] = neighbor_slot::none;
      } else if (has_portals && (neighbor & 0x8000u) != 0u) {
        tile.poly_neighbors[i * nvp + j] = static_cast<std::uint16_t>(neighbor_slot::portal_base + (neighbor & 0x3u));
      } else {
        tile.poly_neighbors[i * nvp + j] = static_cast<std::uint16_t>(neighbor + 1u);
      }

      ++count;
    }

    tile.poly_vert_counts[i] = static_cast<std::uint8_t>(count);
    tile.poly_areas[i] = pmesh.areas[i];
    tile.poly_flags[i] = pmesh.flags[i];

    if (i < dmesh.meshes.size()) {
      tile.poly_details[i] = dmesh.meshes[i];
    }
  }

  build_tile_lookup(tile);

  return tile;
}

[[nodiscard]] auto build_runtime_navmesh(const poly_mesh& pmesh, const poly_mesh_detail& dmesh, std::float_t walkable_climb) -> navmesh {
  auto mesh = navmesh{};
  mesh.bounds = pmesh.bounds;
  mesh.walkable_climb = walkable_climb;

  auto tile = build_nav_tile(pmesh, dmesh, 0, 0);

  if (tile.poly_count() > 0u) {
    mesh.tiles.push_back(std::move(tile));
  }

  return mesh;
}

[[nodiscard]] auto measure_navmesh(const navmesh& mesh) -> navmesh_stats {
  auto stats = navmesh_stats{};
  stats.tiles = mesh.tiles.size();
  stats.bytes = mesh.tile_grid.capacity() * sizeof(std::uint32_t) + mesh.tiles.capacity() * sizeof(nav_tile);

  const auto bytes_of = [](const auto& values) {
    return values.capacity() * sizeof(typename std::decay_t<decltype(values)>::value_type);
  };

  for (const auto& tile : mesh.tiles) {
    stats.polys += tile.poly_count();
    stats.verts += tile.verts.size();
    stats.links += tile.links.size();
    stats.bytes += bytes_of(tile.verts) + bytes_of(tile.poly_verts) + bytes_of(tile.poly_neighbors) + bytes_of(tile.poly_vert_counts) + bytes_of(tile.poly_areas) + bytes_of(tile.poly_flags) + bytes_of(tile.poly_details) + bytes_of(tile.detail_verts) + bytes_of(tile.detail_tris) + bytes_of(tile.lookup_cell_starts) + bytes_of(tile.lookup_polys) + bytes_of(tile.links) + bytes_of(tile.poly_link_starts);
  }

  return stats;
}

[[nodiscard]] auto is_valid_reference(const navmesh& mesh, poly_reference reference) -> bool {
  if (reference == null_poly_reference) {
    return false;
  }

  const auto tile_index = poly_reference_tile(reference);

  if (tile_index >= mesh.tiles.size()) {
    return false;
  }

  const auto& tile = mesh.tiles[tile_index];

  return poly_reference_salt(reference) == tile.salt && poly_reference_poly(reference) < tile.poly_count();
}

[[nodiscard]] auto poly_of(const navmesh& mesh, poly_reference reference) -> poly_view {
  const auto tile_index = poly_reference_tile(reference);

  return poly_view{mesh.tiles[tile_index], tile_index, poly_reference_poly(reference)};
}

[[nodiscard]] auto edge_has_neighbor(const navmesh& mesh, const poly_view& poly, std::size_t edge) -> bool {
  if (poly.neighbor(edge) != null_poly_reference) {
    return true;
  }

  if (!poly.is_portal(edge)) {
    return false;
  }

  for (const auto& link : poly.links()) {
    if (static_cast<std::size_t>(link.edge) == edge && is_valid_reference(mesh, link.target)) {
      return true;
    }
  }

  return false;
}

// Coordinate along a tile border: z for the sides on the x axis (0 and 2), x for the others.
[[nodiscard]] auto border_coordinate(const math::vector3& point, std::uint32_t side) -> std::float_t {
  return (side & 1u) == 0u ? point.z() : point.x();
}

[[nodiscard]] auto neighbor_across_edge(const navmesh& mesh, const poly_view& poly, std::size_t edge, const math::vector3& point) -> poly_reference {
  if (const auto neighbor = poly.neighbor(edge); neighbor != null_poly_reference) {
    return neighbor;
  }

  if (!poly.is_portal(edge)) {
    return null_poly_reference;
  }

  const auto side = static_cast<std::uint32_t>(poly.slot(edge) - neighbor_slot::portal_base);
  const auto from = border_coordinate(poly.vertex(edge), side);
  const auto to = border_coordinate(poly.vertex((edge + 1u) % poly.count()), side);
  const auto span = to - from;

  const auto t = std::abs(span) > 1e-6f ? std::clamp((border_coordinate(point, side) - from) / span, 0.0f, 1.0f) : 0.0f;

  auto best = null_poly_reference;
  auto best_distance = std::numeric_limits<std::float_t>::max();

  for (const auto& link : poly.links()) {
    if (static_cast<std::size_t>(link.edge) != edge || !is_valid_reference(mesh, link.target)) {
      continue;
    }

    const auto distance = t < link.min ? link.min - t : (t > link.max ? t - link.max : 0.0f);

    if (distance < best_distance) {
      best_distance = distance;
      best = link.target;
    }
  }

  return best;
}

auto build_tile_grid(navmesh& mesh) -> void {
  mesh.grid_width = 0;
  mesh.grid_height = 0;

  for (const auto& tile : mesh.tiles) {
    mesh.grid_width = std::max(mesh.grid_width, tile.tile_x + 1);
    mesh.grid_height = std::max(mesh.grid_height, tile.tile_z + 1);
  }

  mesh.tile_grid.assign(static_cast<std::size_t>(mesh.grid_width) * static_cast<std::size_t>(mesh.grid_height), 0u);

  for (auto i = std::size_t{0}; i < mesh.tiles.size(); ++i) {
    const auto& tile = mesh.tiles[i];

    mesh.tile_grid[static_cast<std::size_t>(tile.tile_z) * static_cast<std::size_t>(mesh.grid_width) + static_cast<std::size_t>(tile.tile_x)] = static_cast<std::uint32_t>(i) + 1u;
  }
}

[[nodiscard]] auto compute_tile_links(const navmesh& mesh, std::uint32_t tile_index) -> std::pair<std::vector<nav_link>, std::vector<std::uint32_t>> {
  constexpr auto min_overlap = 0.01f;
  constexpr auto side_offset_x = std::array<std::int32_t, 4>{-1, 0, 1, 0};
  constexpr auto side_offset_z = std::array<std::int32_t, 4>{0, 1, 0, -1};

  const auto& tile = mesh.tiles[tile_index];
  const auto count = tile.poly_count();

  auto result = std::pair<std::vector<nav_link>, std::vector<std::uint32_t>>{};
  auto& links = result.first;

  for (auto i = std::uint32_t{0}; i < count; ++i) {
    const auto poly = poly_view{tile, tile_index, i};

    for (auto edge = std::size_t{0}; edge < poly.count(); ++edge) {
      if (!poly.is_portal(edge)) {
        continue;
      }

      const auto side = static_cast<std::uint32_t>(poly.slot(edge) - neighbor_slot::portal_base);
      const auto other_index = mesh.tile_at(tile.tile_x + side_offset_x[side], tile.tile_z + side_offset_z[side]);

      if (other_index == navmesh::none) {
        continue;
      }

      const auto& other = mesh.tiles[other_index];
      const auto opposite = (side + 2u) & 3u;

      const auto& va = poly.vertex(edge);
      const auto& vb = poly.vertex((edge + 1u) % poly.count());
      const auto a0 = border_coordinate(va, side);
      const auto a1 = border_coordinate(vb, side);

      if (std::abs(a1 - a0) < 1e-6f) {
        continue;
      }

      for (auto q = std::uint32_t{0}; q < other.poly_count(); ++q) {
        const auto other_poly = poly_view{other, other_index, q};

        for (auto k = std::size_t{0}; k < other_poly.count(); ++k) {
          if (other_poly.slot(k) != static_cast<std::uint16_t>(neighbor_slot::portal_base + opposite)) {
            continue;
          }

          const auto& wa = other_poly.vertex(k);
          const auto& wb = other_poly.vertex((k + 1u) % other_poly.count());
          const auto b0 = border_coordinate(wa, opposite);
          const auto b1 = border_coordinate(wb, opposite);

          const auto low = std::max(std::min(a0, a1), std::min(b0, b1));
          const auto high = std::min(std::max(a0, a1), std::max(b0, b1));

          if (high - low < min_overlap) {
            continue;
          }

          const auto height_at = [](std::float_t c, std::float_t c0, std::float_t c1, std::float_t y0, std::float_t y1) {
            const auto span = c1 - c0;

            return std::abs(span) < 1e-6f ? y0 : y0 + (y1 - y0) * ((c - c0) / span);
          };

          const auto low_difference = std::abs(height_at(low, a0, a1, va.y(), vb.y()) - height_at(low, b0, b1, wa.y(), wb.y()));
          const auto high_difference = std::abs(height_at(high, a0, a1, va.y(), vb.y()) - height_at(high, b0, b1, wa.y(), wb.y()));

          if (low_difference > mesh.walkable_climb && high_difference > mesh.walkable_climb) {
            continue;
          }

          const auto t_low = (low - a0) / (a1 - a0);
          const auto t_high = (high - a0) / (a1 - a0);

          auto link = nav_link{};
          link.target = make_poly_reference(other.salt, other_index, q);
          link.poly = i;
          link.edge = static_cast<std::uint8_t>(edge);
          link.side = static_cast<std::uint8_t>(side);
          link.min = std::clamp(std::min(t_low, t_high), 0.0f, 1.0f);
          link.max = std::clamp(std::max(t_low, t_high), 0.0f, 1.0f);

          links.push_back(link);
        }
      }
    }
  }

  std::sort(links.begin(), links.end(), [](const nav_link& a, const nav_link& b) {
    if (a.poly != b.poly) {
      return a.poly < b.poly;
    }

    if (a.edge != b.edge) {
      return a.edge < b.edge;
    }

    if (a.min != b.min) {
      return a.min < b.min;
    }

    return a.target < b.target;
  });

  auto& starts = result.second;

  if (!links.empty()) {
    starts.assign(count + 1u, 0u);

    for (const auto& link : links) {
      ++starts[link.poly + 1u];
    }

    for (auto i = std::size_t{0}; i < count; ++i) {
      starts[i + 1u] += starts[i];
    }
  }

  return result;
}

auto connect_tiles(navmesh& mesh) -> void {
  build_tile_grid(mesh);

  for (auto i = std::uint32_t{0}; i < mesh.tiles.size(); ++i) {
    auto [links, starts] = compute_tile_links(mesh, i);

    mesh.tiles[i].links = std::move(links);
    mesh.tiles[i].poly_link_starts = std::move(starts);
  }
}

auto replace_tile(navmesh& mesh, nav_tile tile) -> bool {
  constexpr auto side_offset_x = std::array<std::int32_t, 4>{-1, 0, 1, 0};
  constexpr auto side_offset_z = std::array<std::int32_t, 4>{0, 1, 0, -1};

  auto index = mesh.tile_at(tile.tile_x, tile.tile_z);

  if (index == navmesh::none) {
    if (tile.poly_count() == 0u) {
      return false;
    }

    tile.salt = 1u;
    mesh.tiles.push_back(std::move(tile));
    index = static_cast<std::uint32_t>(mesh.tiles.size() - 1u);

    build_tile_grid(mesh);
  } else {
    const auto next_salt = mesh.tiles[index].salt + 1u;

    tile.salt = next_salt > poly_reference_layout::salt_mask ? 1u : next_salt;
    mesh.tiles[index] = std::move(tile);
  }

  const auto relink = [&](std::uint32_t tile_index) {
    auto [links, starts] = compute_tile_links(mesh, tile_index);

    mesh.tiles[tile_index].links = std::move(links);
    mesh.tiles[tile_index].poly_link_starts = std::move(starts);
  };

  relink(index);

  const auto tile_x = mesh.tiles[index].tile_x;
  const auto tile_z = mesh.tiles[index].tile_z;

  for (auto side = std::size_t{0}; side < 4u; ++side) {
    const auto neighbor = mesh.tile_at(tile_x + side_offset_x[side], tile_z + side_offset_z[side]);

    if (neighbor != navmesh::none) {
      relink(neighbor);
    }
  }

  return true;
}

[[nodiscard]] auto poly_center(const poly_view& poly) -> math::vector3 {
  auto center = math::vector3::zero;
  const auto count = poly.count();

  for (auto i = std::size_t{0}; i < count; ++i) {
    center = center + poly.vertex(i);
  }

  return center / static_cast<std::float_t>(count);
}

[[nodiscard]] auto poly_center(const navmesh& mesh, poly_reference reference) -> math::vector3 {
  return poly_center(poly_of(mesh, reference));
}

[[nodiscard]] auto barycentric_xz(const math::vector3& point, const math::vector3& a, const math::vector3& b, const math::vector3& c, std::float_t& u, std::float_t& v, std::float_t& w) -> bool {
  const auto ab_x = b.x() - a.x();
  const auto ab_z = b.z() - a.z();
  const auto ac_x = c.x() - a.x();
  const auto ac_z = c.z() - a.z();
  const auto ap_x = point.x() - a.x();
  const auto ap_z = point.z() - a.z();

  const auto denom = ab_x * ac_z - ac_x * ab_z;

  if (std::abs(denom) < 1e-9f) {
    return false;
  }

  const auto inv_denom = 1.0f / denom;

  v = (ap_x * ac_z - ac_x * ap_z) * inv_denom;
  w = (ab_x * ap_z - ap_x * ab_z) * inv_denom;
  u = 1.0f - v - w;

  return true;
}

[[nodiscard]] auto interpolate_poly_height(const poly_view& poly, const math::vector3& point) -> std::float_t {
  const auto& tile = poly.tile();
  const auto& detail = poly.detail();

  for (auto i = std::uint32_t{0}; i < detail[3]; ++i) {
    const auto& tri = tile.detail_tris[detail[2] + i];
    const auto& a = tile.detail_verts[tri[0]];
    const auto& b = tile.detail_verts[tri[1]];
    const auto& c = tile.detail_verts[tri[2]];

    auto u = 0.0f;
    auto v = 0.0f;
    auto w = 0.0f;

    if (barycentric_xz(point, a, b, c, u, v, w) && u >= -0.001f && v >= -0.001f && w >= -0.001f) {
      return u * a.y() + v * b.y() + w * c.y();
    }
  }

  const auto count = poly.count();

  if (count >= 3) {
    const auto& v0 = poly.vertex(0);

    for (auto i = std::size_t{1}; i + 1 < count; ++i) {
      const auto& v1 = poly.vertex(i);
      const auto& v2 = poly.vertex(i + 1u);

      auto u = 0.0f;
      auto v = 0.0f;
      auto w = 0.0f;

      if (barycentric_xz(point, v0, v1, v2, u, v, w) && u >= -0.001f && v >= -0.001f && w >= -0.001f) {
        return u * v0.y() + v * v1.y() + w * v2.y();
      }
    }
  }

  return poly_center(poly).y();
}

[[nodiscard]] auto closest_point_on_poly(const poly_view& poly, const math::vector3& point) -> math::vector3 {
  const auto count = poly.count();

  auto all_non_negative = true;
  auto all_non_positive = true;

  auto best_distance = std::numeric_limits<std::float_t>::max();
  auto best_point = poly.vertex(0);

  for (auto i = std::size_t{0}; i < count; ++i) {
    const auto& a = poly.vertex(i);
    const auto& b = poly.vertex((i + 1u) % count);

    const auto edge_x = b.x() - a.x();
    const auto edge_z = b.z() - a.z();
    const auto to_point_x = point.x() - a.x();
    const auto to_point_z = point.z() - a.z();

    const auto cross = edge_x * to_point_z - edge_z * to_point_x;

    if (cross < 0.0f) {
      all_non_negative = false;
    }

    if (cross > 0.0f) {
      all_non_positive = false;
    }

    const auto edge_length_squared = edge_x * edge_x + edge_z * edge_z;
    auto t = edge_length_squared > 0.0f ? (to_point_x * edge_x + to_point_z * edge_z) / edge_length_squared : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);

    const auto closest_x = a.x() + edge_x * t;
    const auto closest_z = a.z() + edge_z * t;

    const auto dx = point.x() - closest_x;
    const auto dz = point.z() - closest_z;
    const auto distance = dx * dx + dz * dz;

    if (distance < best_distance) {
      best_distance = distance;
      best_point = math::vector3{closest_x, a.y(), closest_z};
    }
  }

  if (all_non_negative || all_non_positive) {
    return math::vector3{point.x(), interpolate_poly_height(poly, point), point.z()};
  }

  return best_point;
}

[[nodiscard]] auto closest_point_on_poly(const navmesh& mesh, poly_reference reference, const math::vector3& point) -> math::vector3 {
  return closest_point_on_poly(poly_of(mesh, reference), point);
}

[[nodiscard]] auto sample_height_on_poly(const navmesh& mesh, poly_reference reference, const math::vector3& point) -> std::float_t {
  return interpolate_poly_height(poly_of(mesh, reference), point);
}

[[nodiscard]] auto poly_edge_midpoint(const poly_view& poly, std::uint32_t edge_index) -> math::vector3 {
  const auto& a = poly.vertex(edge_index);
  const auto& b = poly.vertex((static_cast<std::size_t>(edge_index) + 1u) % poly.count());

  return (a + b) * 0.5f;
}

[[nodiscard]] auto poly_edge_midpoint(const navmesh& mesh, poly_reference reference, std::uint32_t edge_index) -> math::vector3 {
  return poly_edge_midpoint(poly_of(mesh, reference), edge_index);
}

[[nodiscard]] auto nearest_poly_distance(const navmesh& mesh, const poly_view& poly, const math::vector3& point) -> std::float_t {
  const auto closest = closest_point_on_poly(poly, point);

  const auto over_poly = closest.x() == point.x() && closest.z() == point.z();

  if (over_poly) {
    const auto vertical = std::abs(point.y() - closest.y()) - mesh.walkable_climb;

    return vertical > 0.0f ? vertical * vertical : 0.0f;
  }

  const auto dx = point.x() - closest.x();
  const auto dy = point.y() - closest.y();
  const auto dz = point.z() - closest.z();

  return dx * dx + dy * dy + dz * dz;
}

[[nodiscard]] auto is_lower_reference(poly_reference a, poly_reference b) -> bool {
  if (poly_reference_tile(a) != poly_reference_tile(b)) {
    return poly_reference_tile(a) < poly_reference_tile(b);
  }

  return poly_reference_poly(a) < poly_reference_poly(b);
}

auto search_tile_for_nearest_poly(const navmesh& mesh, const nav_tile& tile, std::uint32_t tile_index, const math::vector3& point, std::float_t& best_distance, poly_reference& best_reference) -> void {
  const auto cell_size = tile.lookup_cell_size;

  const auto center_x = std::clamp(static_cast<std::int32_t>(std::floor((point.x() - tile.lookup_origin_x) / cell_size)), 0, tile.lookup_cells_x - 1);
  const auto center_z = std::clamp(static_cast<std::int32_t>(std::floor((point.z() - tile.lookup_origin_z) / cell_size)), 0, tile.lookup_cells_z - 1);

  // Past this ring every cell of the tile has been visited, so a far point does not walk rings of empty cells outside the grid.
  const auto max_ring = std::max({center_x, tile.lookup_cells_x - 1 - center_x, center_z, tile.lookup_cells_z - 1 - center_z});

  const auto visit_cell = [&](std::int32_t x, std::int32_t z) {
    if (x < 0 || x >= tile.lookup_cells_x || z < 0 || z >= tile.lookup_cells_z) {
      return;
    }

    const auto cell = static_cast<std::size_t>(z) * static_cast<std::size_t>(tile.lookup_cells_x) + static_cast<std::size_t>(x);

    for (auto entry = tile.lookup_cell_starts[cell]; entry < tile.lookup_cell_starts[cell + 1u]; ++entry) {
      const auto poly_index = tile.lookup_polys[entry];
      const auto poly = poly_view{tile, tile_index, poly_index};
      const auto distance = nearest_poly_distance(mesh, poly, point);

      if (distance < best_distance || (distance == best_distance && best_reference != null_poly_reference && is_lower_reference(poly.reference(), best_reference))) {
        best_distance = distance;
        best_reference = poly.reference();
      }
    }
  };

  for (auto ring = std::int32_t{0}; ring <= max_ring; ++ring) {
    for (auto dz = -ring; dz <= ring; ++dz) {
      if (std::abs(dz) == ring) {
        const auto first_x = std::max(center_x - ring, 0);
        const auto last_x = std::min(center_x + ring, tile.lookup_cells_x - 1);

        for (auto x = first_x; x <= last_x; ++x) {
          visit_cell(x, center_z + dz);
        }
      } else {
        visit_cell(center_x - ring, center_z + dz);
        visit_cell(center_x + ring, center_z + dz);
      }
    }

    const auto bound = static_cast<std::float_t>(ring) * cell_size;

    if (best_distance <= bound * bound) {
      break;
    }
  }
}

[[nodiscard]] auto find_nearest_poly(const navmesh& mesh, const math::vector3& point) -> poly_reference {
  auto best_reference = null_poly_reference;
  auto best_distance = std::numeric_limits<std::float_t>::max();

  // Tiles under the point go first, so the distance they find prunes every other tile; a far tile searched first would scan its whole grid.
  // A tile exactly as far as the best polygon is still searched, so a tie goes to the lower reference whatever order the tiles come in.
  for (const auto under_point : {true, false}) {
    for (auto tile_index = std::uint32_t{0}; tile_index < mesh.tiles.size(); ++tile_index) {
      const auto& tile = mesh.tiles[tile_index];

      if (tile.lookup_cells_x == 0 || tile.lookup_cells_z == 0) {
        continue;
      }

      const auto min_x = tile.lookup_origin_x;
      const auto min_z = tile.lookup_origin_z;
      const auto max_x = min_x + static_cast<std::float_t>(tile.lookup_cells_x) * tile.lookup_cell_size;
      const auto max_z = min_z + static_cast<std::float_t>(tile.lookup_cells_z) * tile.lookup_cell_size;

      const auto dx = std::max({min_x - point.x(), 0.0f, point.x() - max_x});
      const auto dz = std::max({min_z - point.z(), 0.0f, point.z() - max_z});
      const auto tile_distance = dx * dx + dz * dz;

      if ((tile_distance == 0.0f) != under_point || tile_distance > best_distance) {
        continue;
      }

      search_tile_for_nearest_poly(mesh, tile, tile_index, point, best_distance, best_reference);
    }
  }

  return best_reference;
}

[[nodiscard]] auto poly_portal_points(const navmesh& mesh, poly_reference from, poly_reference to, math::vector3& left, math::vector3& right) -> bool {
  const auto poly = poly_of(mesh, from);
  const auto count = poly.count();

  for (auto i = std::size_t{0}; i < count; ++i) {
    if (poly.neighbor(i) == to) {
      left = poly.vertex(i);
      right = poly.vertex((i + 1u) % count);

      return true;
    }
  }

  for (const auto& link : poly.links()) {
    if (link.target == to) {
      const auto& a = poly.vertex(link.edge);
      const auto& b = poly.vertex((static_cast<std::size_t>(link.edge) + 1u) % count);

      left = a + (b - a) * link.min;
      right = a + (b - a) * link.max;

      return true;
    }
  }

  return false;
}

} // namespace sbx::physics
