// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/navmesh_io.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <ostream>
#include <span>
#include <string>
#include <system_error>
#include <type_traits>
#include <vector>

#include <libsbx/filesystem/packed_files.hpp>

#include <libsbx/physics/nav/nav_area.hpp>

namespace sbx::physics {

inline constexpr auto navmesh_file_magic = std::uint32_t{'S'} | (std::uint32_t{'B'} << 8u) | (std::uint32_t{'X'} << 16u) | (std::uint32_t{'N'} << 24u);
inline constexpr auto navmesh_file_version = std::uint32_t{4u};

// More profiles than any game needs; a larger count in a file means the file is damaged.
inline constexpr auto max_navmesh_profiles = std::uint32_t{16u};

static_assert(std::is_trivially_copyable_v<math::vector3>);
static_assert(std::is_trivially_copyable_v<nav_settings>);

template<typename Type>
auto write_raw(std::ostream& out, const Type& value) -> void {
  out.write(reinterpret_cast<const char*>(&value), static_cast<std::streamsize>(sizeof(Type)));
}

template<typename Container>
auto write_raw_array(std::ostream& out, const Container& values) -> void {
  using value_type = typename Container::value_type;

  write_raw(out, static_cast<std::uint64_t>(values.size()));
  out.write(reinterpret_cast<const char*>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(value_type)));
}

// Reads from a byte range and turns every overrun into a failed state instead of an out of bounds read.
class navmesh_reader {

public:

  explicit navmesh_reader(std::string_view bytes) noexcept
  : _bytes{bytes} {}

  [[nodiscard]] auto ok() const noexcept -> bool {
    return _ok;
  }

  [[nodiscard]] auto at_end() const noexcept -> bool {
    return _position == _bytes.size();
  }

  template<typename Type>
  auto read_value() -> Type {
    auto value = Type{};

    if (!_ok || _bytes.size() - _position < sizeof(Type)) {
      _ok = false;
      return value;
    }

    std::memcpy(&value, _bytes.data() + _position, sizeof(Type));
    _position += sizeof(Type);

    return value;
  }

  template<typename Container>
  auto read_array(Container& values) -> void {
    using Type = typename Container::value_type;

    values.clear();

    const auto count = read_value<std::uint64_t>();

    if (!_ok || count > (_bytes.size() - _position) / sizeof(Type)) {
      _ok = false;
      return;
    }

    values.resize(static_cast<std::size_t>(count));
    std::memcpy(values.data(), _bytes.data() + _position, static_cast<std::size_t>(count) * sizeof(Type));
    _position += static_cast<std::size_t>(count) * sizeof(Type);
  }

private:

  std::string_view _bytes;
  std::size_t _position{0u};
  bool _ok{true};

}; // class navmesh_reader

[[nodiscard]] auto navmesh_path_for_scene(const std::filesystem::path& scene_path) -> std::filesystem::path {
  auto path = scene_path;

  return path.replace_extension(".sbxnav");
}

auto write_profile(std::ostream& out, const navmesh& mesh, const nav_settings& settings) -> void {
  write_raw(out, settings);
  write_raw(out, mesh.walkable_climb);
  write_raw(out, mesh.bounds.min());
  write_raw(out, mesh.bounds.max());
  write_raw(out, static_cast<std::uint32_t>(std::count_if(mesh.tiles.begin(), mesh.tiles.end(), [](const nav_tile& tile) { return tile.poly_count() > 0u; })));

  for (const auto& tile : mesh.tiles) {
    if (tile.poly_count() == 0u) {
      continue;
    }

    write_raw(out, tile.tile_x);
    write_raw(out, tile.tile_z);
    write_raw(out, tile.max_verts_per_poly);
    write_raw(out, tile.bounds.min());
    write_raw(out, tile.bounds.max());
    write_raw_array(out, tile.verts);
    write_raw_array(out, tile.poly_verts);
    write_raw_array(out, tile.poly_neighbors);
    write_raw_array(out, tile.poly_vert_counts);
    write_raw_array(out, tile.poly_areas);
    write_raw_array(out, tile.poly_flags);
    write_raw_array(out, tile.poly_details);
    write_raw_array(out, tile.detail_verts);
    write_raw_array(out, tile.detail_tris);
  }
}

auto write_navmesh(std::ostream& out, std::span<const navmesh> meshes, std::span<const nav_settings> settings, const nav_geometry& geometry) -> void {
  write_raw(out, navmesh_file_magic);
  write_raw(out, navmesh_file_version);
  write_raw(out, static_cast<std::uint32_t>(meshes.size()));

  for (auto i = std::size_t{0}; i < meshes.size(); ++i) {
    write_profile(out, meshes[i], settings[i]);
  }

  write_raw(out, static_cast<std::uint8_t>(geometry.empty() ? 0u : 1u));

  if (!geometry.empty()) {
    write_raw_array(out, geometry.vertices);
    write_raw_array(out, geometry.indices);
    write_raw_array(out, geometry.areas);
    write_raw_array(out, geometry.regions);
  }
}

[[nodiscard]] auto save_navmesh(const std::filesystem::path& path, std::span<const navmesh> meshes, std::span<const nav_settings> settings, const nav_geometry& geometry) -> bool {
  auto error = std::error_code{};

  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path(), error);
  }

  auto temporary = path;
  temporary += ".tmp";

  {
    auto out = std::ofstream{temporary, std::ios::binary | std::ios::trunc};

    if (!out) {
      return false;
    }

    write_navmesh(out, meshes, settings, geometry);
    out.flush();

    if (!out) {
      out.close();
      std::filesystem::remove(temporary, error);

      return false;
    }
  }

  std::filesystem::rename(temporary, path, error);

  if (error) {
    std::filesystem::remove(temporary, error);

    return false;
  }

  return true;
}

// Whether the arrays of a tile agree with each other and every index in them stays inside them.
[[nodiscard]] auto is_valid_tile(const nav_tile& tile) -> bool {
  const auto poly_count = tile.poly_vert_counts.size();
  const auto nvp = static_cast<std::size_t>(tile.max_verts_per_poly);

  if (poly_count == 0u || poly_count > neighbor_slot::max_poly_count || nvp < 3u || nvp > 6u || tile.verts.size() >= std::size_t{0xffffu}) {
    return false;
  }

  if (tile.poly_verts.size() != poly_count * nvp || tile.poly_neighbors.size() != poly_count * nvp || tile.poly_areas.size() != poly_count || tile.poly_flags.size() != poly_count || tile.poly_details.size() != poly_count) {
    return false;
  }

  for (auto i = std::size_t{0}; i < poly_count; ++i) {
    const auto count = static_cast<std::size_t>(tile.poly_vert_counts[i]);

    if (count < 3u || count > nvp) {
      return false;
    }

    for (auto j = std::size_t{0}; j < count; ++j) {
      if (tile.poly_verts[i * nvp + j] >= tile.verts.size()) {
        return false;
      }

      const auto slot = tile.poly_neighbors[i * nvp + j];

      if (slot != neighbor_slot::none && slot < neighbor_slot::portal_base && slot > poly_count) {
        return false;
      }

      if (slot >= neighbor_slot::portal_base && slot - neighbor_slot::portal_base > 3u) {
        return false;
      }
    }

    const auto& detail = tile.poly_details[i];

    if (static_cast<std::size_t>(detail[0]) + detail[1] > tile.detail_verts.size() || static_cast<std::size_t>(detail[2]) + detail[3] > tile.detail_tris.size()) {
      return false;
    }
  }

  for (const auto& vertex : tile.verts) {
    if (!std::isfinite(vertex.x()) || !std::isfinite(vertex.y()) || !std::isfinite(vertex.z())) {
      return false;
    }
  }

  for (const auto& vertex : tile.detail_verts) {
    if (!std::isfinite(vertex.x()) || !std::isfinite(vertex.y()) || !std::isfinite(vertex.z())) {
      return false;
    }
  }

  for (const auto& triangle : tile.detail_tris) {
    if (triangle[0] >= tile.detail_verts.size() || triangle[1] >= tile.detail_verts.size() || triangle[2] >= tile.detail_verts.size()) {
      return false;
    }
  }

  return true;
}

// Whether the triangles agree with each other and every index stays inside the vertices.
[[nodiscard]] auto is_valid_geometry(const nav_geometry& geometry) -> bool {
  if (geometry.indices.size() < 3u || geometry.indices.size() % 3u != 0u || geometry.areas.size() != geometry.indices.size() / 3u) {
    return false;
  }

  for (const auto index : geometry.indices) {
    if (index >= geometry.vertices.size()) {
      return false;
    }
  }

  const auto regions_valid = std::all_of(geometry.regions.begin(), geometry.regions.end(), [](const nav_area_region& region) {
    return region.shape <= 1u && region.area < nav_areas::count && std::isfinite(region.center_x) && std::isfinite(region.center_y) && std::isfinite(region.center_z)
      && std::isfinite(region.half_x) && std::isfinite(region.half_y) && std::isfinite(region.half_z) && std::isfinite(region.yaw);
  });

  if (!regions_valid) {
    return false;
  }

  return std::all_of(geometry.vertices.begin(), geometry.vertices.end(), [](const math::vector3& vertex) {
    return std::isfinite(vertex.x()) && std::isfinite(vertex.y()) && std::isfinite(vertex.z());
  });
}

// Reads one profile block into a navmesh; false if the bytes are damaged.
[[nodiscard]] auto read_profile(navmesh_reader& reader, std::size_t byte_count, navmesh& mesh, nav_settings& settings) -> bool {
  settings = reader.read_value<nav_settings>();
  mesh.walkable_climb = reader.read_value<std::float_t>();

  const auto min = reader.read_value<math::vector3>();
  const auto max = reader.read_value<math::vector3>();
  mesh.bounds = math::volume{min, max};

  const auto tile_count = reader.read_value<std::uint32_t>();

  if (!reader.ok() || tile_count >= (std::uint32_t{1u} << poly_reference_layout::tile_bits) || tile_count > byte_count) {
    return false;
  }

  mesh.tiles.resize(tile_count);

  for (auto& tile : mesh.tiles) {
    tile.tile_x = reader.read_value<std::int32_t>();
    tile.tile_z = reader.read_value<std::int32_t>();
    tile.max_verts_per_poly = reader.read_value<std::uint32_t>();

    const auto tile_min = reader.read_value<math::vector3>();
    const auto tile_max = reader.read_value<math::vector3>();
    tile.bounds = math::volume{tile_min, tile_max};

    reader.read_array(tile.verts);
    reader.read_array(tile.poly_verts);
    reader.read_array(tile.poly_neighbors);
    reader.read_array(tile.poly_vert_counts);
    reader.read_array(tile.poly_areas);
    reader.read_array(tile.poly_flags);
    reader.read_array(tile.poly_details);
    reader.read_array(tile.detail_verts);
    reader.read_array(tile.detail_tris);

    if (!reader.ok() || tile.tile_x < 0 || tile.tile_z < 0 || tile.tile_x > 4095 || tile.tile_z > 4095 || !is_valid_tile(tile)) {
      return false;
    }

    build_tile_lookup(tile);
  }

  connect_tiles(mesh);

  return true;
}

[[nodiscard]] auto parse_navmesh(std::string_view bytes) -> std::optional<navmesh_file> {
  auto reader = navmesh_reader{bytes};

  if (reader.read_value<std::uint32_t>() != navmesh_file_magic || reader.read_value<std::uint32_t>() != navmesh_file_version) {
    return std::nullopt;
  }

  const auto profile_count = reader.read_value<std::uint32_t>();

  if (!reader.ok() || profile_count == 0u || profile_count > max_navmesh_profiles) {
    return std::nullopt;
  }

  auto file = navmesh_file{};
  file.meshes.resize(profile_count);
  file.settings.resize(profile_count);

  for (auto i = std::size_t{0}; i < profile_count; ++i) {
    if (!read_profile(reader, bytes.size(), file.meshes[i], file.settings[i])) {
      return std::nullopt;
    }
  }

  const auto has_geometry = reader.read_value<std::uint8_t>();

  if (!reader.ok() || has_geometry > 1u) {
    return std::nullopt;
  }

  if (has_geometry == 1u) {
    reader.read_array(file.geometry.vertices);
    reader.read_array(file.geometry.indices);
    reader.read_array(file.geometry.areas);
    reader.read_array(file.geometry.regions);

    if (!reader.ok() || !is_valid_geometry(file.geometry)) {
      return std::nullopt;
    }
  }

  if (!reader.at_end()) {
    return std::nullopt;
  }

  return file;
}

[[nodiscard]] auto load_navmesh(const std::filesystem::path& path) -> std::optional<navmesh_file> {
  const auto bytes = filesystem::read_file(path);

  if (!bytes) {
    return std::nullopt;
  }

  return parse_navmesh(*bytes);
}

} // namespace sbx::physics
