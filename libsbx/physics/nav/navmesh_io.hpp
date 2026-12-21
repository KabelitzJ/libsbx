// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAVMESH_IO_HPP_
#define LIBSBX_PHYSICS_NAV_NAVMESH_IO_HPP_

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <libsbx/physics/nav/nav_geometry.hpp>
#include <libsbx/physics/nav/nav_settings.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

/** @brief The navmeshes read from a `.sbxnav` file, one per agent profile, and the settings each was baked with. Both vectors have the same size. */
struct navmesh_file {
  std::vector<navmesh> meshes{};
  std::vector<nav_settings> settings{};

  /** @brief The triangles the navmeshes were baked from, empty unless a profile was baked with runtime_obstacles. */
  nav_geometry geometry{};
}; // struct navmesh_file

/**
 * @brief The file a scene's baked navmesh is stored in: the scene's path with the extension `.sbxnav`.
 *
 * @param scene_path The scene's path.
 *
 * @return The navmesh file path, in the same directory as the scene.
 */
[[nodiscard]] auto navmesh_path_for_scene(const std::filesystem::path& scene_path) -> std::filesystem::path;

/**
 * @brief Writes the navmeshes of all agent profiles in the `.sbxnav` format.
 *
 * The file holds the tile arrays and the settings of each profile.
 * A profile whose bake produced nothing is stored as a navmesh without tiles.
 * Lookup grids and tile links are not stored: parse_navmesh() rebuilds them.
 *
 * @param out The stream, opened in binary mode.
 * @param meshes The navmesh of each profile, indexed by profile id.
 * @param settings The settings each navmesh was baked with, the same size as meshes.
 * @param geometry The kept triangles, stored when not empty.
 */
auto write_navmesh(std::ostream& out, std::span<const navmesh> meshes, std::span<const nav_settings> settings, const nav_geometry& geometry = nav_geometry{}) -> void;

/**
 * @brief Writes the navmeshes to a file, replacing it only when the whole file was written.
 *
 * @param path The file. Missing directories are created.
 * @param meshes The navmesh of each profile, indexed by profile id.
 * @param settings The settings each navmesh was baked with, the same size as meshes.
 * @param geometry The kept triangles, stored when not empty.
 *
 * @return False if the file could not be written.
 */
[[nodiscard]] auto save_navmesh(const std::filesystem::path& path, std::span<const navmesh> meshes, std::span<const nav_settings> settings, const nav_geometry& geometry = nav_geometry{}) -> bool;

/**
 * @brief Parses the bytes of a `.sbxnav` file.
 *
 * Every count and index is checked against the data, so a damaged or truncated file is rejected and never read out of bounds.
 *
 * @param bytes The file contents.
 *
 * @return The navmeshes with lookup grids and tile links rebuilt, or nullopt if the bytes are not a valid file of this version.
 */
[[nodiscard]] auto parse_navmesh(std::string_view bytes) -> std::optional<navmesh_file>;

/**
 * @brief Reads a `.sbxnav` file, from a packaged game's packs if it is in them.
 *
 * @param path The file, absolute.
 *
 * @return The navmesh, or nullopt if the file is missing or not valid.
 */
[[nodiscard]] auto load_navmesh(const std::filesystem::path& path) -> std::optional<navmesh_file>;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAVMESH_IO_HPP_
