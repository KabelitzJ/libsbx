// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TERRAIN_TERRAIN_MODULE_HPP_
#define LIBSBX_TERRAIN_TERRAIN_MODULE_HPP_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/core/module.hpp>
#include <libsbx/core/engine.hpp>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/material.hpp>
#include <libsbx/assets/mesh.hpp>

#include <libsbx/scenes/scene.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/physics/physics_module.hpp>

#include <libsbx/render/presentation_module.hpp>
#include <libsbx/render/render_pass.hpp>

#include <libsbx/physics/terrain/heightmap.hpp>
#include <libsbx/terrain/heightmap_generator.hpp>
#include <libsbx/terrain/terrain_quadtree.hpp>

namespace sbx::terrain {

/**
 * @brief Owns the active scene's terrain: one heightmap, drawn as tiles and solid through a heightfield_collider.
 *
 * Tiles are small and detailed near the cameras, large and coarse far away, and only have a mesh while they are in use.
 *
 * Height queries see an edit at once. The tiles follow at the next render idle, however many edits came before it.
 */
class terrain_module final : public utility::noncopyable {

public:

  inline static constexpr auto min_pixel_error = std::float_t{0.1f};

  using dependencies = core::dependency_list<render::presentation_module, assets::assets_module, scenes::scenes_module, physics::physics_module>;

  terrain_module();

  /**
   * @brief (Re)generates the active scene's terrain, replacing any previous terrain.
   *
   * @param settings Size and noise of the terrain.
   */
  auto generate(const heightmap_generator_settings& settings = {}) -> void;

  /**
   * @brief (Re)builds the active scene's terrain from a grayscale heightmap image (8- or 16-bit), one sample per pixel. Replaces any previous terrain, like generate().
   *
   * @param path Image path, relative to the project's assets directory.
   * @param cell_size World-space distance between samples.
   * @param height_scale World-space height of a full-white pixel; black is 0.
   *
   * @return False, leaving the current terrain untouched, if the image can't be read.
   */
  auto load(const std::filesystem::path& path, std::float_t cell_size, std::float_t height_scale) -> bool;

  /**
   * @brief (Re)builds the active scene's terrain from height samples. Replaces any previous terrain, like generate().
   *
   * @param width Samples along X, at least 2.
   * @param depth Samples along Z, at least 2.
   * @param cell_size World-space distance between samples, above 0.
   * @param heights World-space heights, row by row along X, width * depth of them.
   *
   * @return False, leaving the current terrain untouched, if the sizes are invalid.
   */
  auto create(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::span<const std::float_t> heights) -> bool;

  /**
   * @brief Replaces a rectangle of height samples.
   *
   * A navmesh baked before the edit keeps the old ground.
   *
   * @param x First sample along X.
   * @param z First sample along Z.
   * @param width Samples along X.
   * @param depth Samples along Z.
   * @param heights World-space heights, row by row along X, width * depth of them.
   *
   * @return False, changing nothing, without terrain or if the rectangle doesn't fit the grid or the data.
   */
  auto set_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::span<const std::float_t> heights) -> bool;

  /**
   * @brief Sets the material every tile draws with. Its uv0 runs from 0 to 1 across the whole terrain.
   *
   * Rebuilding the terrain goes back to the default material.
   *
   * @param material The material, or an invalid handle for the default one.
   */
  auto set_material(const assets::material_handle& material) -> void;

  /**
   * @brief How far the drawn surface may be off the heightmap.
   *
   * @return Pixels on screen, before the project's LOD bias.
   */
  [[nodiscard]] auto pixel_error() const noexcept -> std::float_t {
    return _pixel_error;
  }

  /**
   * @brief Sets how far the drawn surface may be off the heightmap. Higher draws fewer triangles, but flattens small shapes far away. Height queries and collisions stay exact.
   *
   * Rebuilding the terrain goes back to the default.
   *
   * @param pixels Pixels on screen, before the project's LOD bias. Clamped to at least min_pixel_error.
   */
  auto set_pixel_error(std::float_t pixels) noexcept -> void {
    _pixel_error = std::max(min_pixel_error, pixels);
  }

  [[nodiscard]] auto has_terrain() const noexcept -> bool {
    return _heightmap != nullptr;
  }

  [[nodiscard]] auto heightmap() const noexcept -> std::shared_ptr<const physics::heightmap> {
    return _heightmap;
  }

  /** @brief 0 (and a warning) if generate() hasn't been called yet -- see heightmap::sample_bilinear's own empty-map fallback. */
  [[nodiscard]] auto sample_height(const math::vector2& world_xz) const -> std::float_t;

  /** @brief +Y (and a warning) if generate() hasn't been called yet -- see heightmap::sample_normal's own empty-map fallback. */
  [[nodiscard]] auto sample_normal(const math::vector2& world_xz) const -> math::vector3;

private:

  struct tile_mesh {
    assets::mesh_handle mesh{};
    std::float_t skirt_depth{0.0f};
    std::uint64_t last_shown{0u}; // the _change_count it was last drawn at
  }; // struct tile_mesh

  auto _rebuild(std::shared_ptr<physics::heightmap> map) -> void;

  // Chooses the tiles for this frame's cameras and builds the meshes they lack. Runs at render idle.
  auto _update_tiles() -> void;

  auto _show(const std::vector<terrain_tile_id>& tiles) -> void;

  // Releases the meshes that have been out of use the longest, beyond a few kept for a camera that turns back.
  auto _drop_unused_meshes() -> void;

  // The cameras the next frame draws with.
  [[nodiscard]] auto _collect_views() -> std::vector<terrain_view>;

  auto _default_material() -> const assets::material_handle&;

  std::shared_ptr<physics::heightmap> _heightmap{}; // the collider holds it too
  scenes::node _terrain_node{};
  std::optional<terrain_quadtree> _quadtree{};
  std::vector<tile_mesh> _tiles{}; // by terrain_quadtree::index_of
  std::vector<terrain_tile_id> _shown{};
  std::vector<scenes::node> _nodes{}; // all at the origin, so any of them can draw any tile; the spare ones have no mesh
  std::uint64_t _change_count{0u};
  std::vector<assets::mesh_handle> _retired_meshes{}; // released at render idle, when no frame being recorded can still use them
  assets::material_handle _material{};
  assets::material_handle _fallback_material{};
  std::float_t _pixel_error{render::lod_error_pixels};

}; // class terrain_module

} // namespace sbx::terrain

#endif // LIBSBX_TERRAIN_TERRAIN_MODULE_HPP_
