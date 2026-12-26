// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TERRAIN_TERRAIN_MODULE_HPP_
#define LIBSBX_TERRAIN_TERRAIN_MODULE_HPP_

#include <cstdint>
#include <filesystem>
#include <memory>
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

#include <libsbx/physics/terrain/heightmap.hpp>
#include <libsbx/terrain/heightmap_generator.hpp>

namespace sbx::terrain {

/**
 * @brief Owns the active scene's terrain: one heightmap, drawn as a grid of chunk meshes and solid through a heightfield_collider.
 *
 * Height queries see an edit at once. The chunk meshes follow at the next render idle, however many edits came before it.
 */
class terrain_module final : public utility::noncopyable {

public:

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
   * @brief Sets the material every chunk draws with. Its uv0 runs from 0 to 1 across the whole terrain.
   *
   * Rebuilding the terrain goes back to the default material.
   *
   * @param material The material, or an invalid handle for the default one.
   */
  auto set_material(const assets::material_handle& material) -> void;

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

  struct terrain_chunk {
    std::uint32_t x{0u};
    std::uint32_t z{0u};
    scenes::node node{};
    assets::mesh_handle mesh{};
    bool is_dirty{true};
  }; // struct terrain_chunk

  auto _rebuild(std::shared_ptr<const physics::heightmap> map) -> void;

  auto _build_dirty_chunks() -> void;

  auto _default_material() -> const assets::material_handle&;

  std::shared_ptr<const physics::heightmap> _heightmap{};
  scenes::node _terrain_node{};
  std::vector<terrain_chunk> _chunks{};
  std::vector<assets::mesh_handle> _retired_meshes{}; // released at render idle, when no frame being recorded can still use them
  assets::material_handle _material{};
  assets::material_handle _fallback_material{};

}; // class terrain_module

} // namespace sbx::terrain

#endif // LIBSBX_TERRAIN_TERRAIN_MODULE_HPP_
