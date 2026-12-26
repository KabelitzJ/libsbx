// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/terrain/terrain_module.hpp>

#include <memory>
#include <utility>
#include <vector>

#include <libsbx/math/color.hpp>

#include <libsbx/scenes/components.hpp>

#include <libsbx/physics/collider.hpp>

#include <libsbx/utility/logger.hpp>

#include <libsbx/terrain/terrain_chunking.hpp>

#include <stb_image.h>

namespace sbx::terrain {

terrain_module::terrain_module() {
  auto& presentation_module = core::engine::get_module<render::presentation_module>();

  presentation_module.on_render_idle().connect([this]() { _build_dirty_chunks(); });
}

auto terrain_module::generate(const heightmap_generator_settings& settings) -> void {
  _rebuild(std::make_shared<const physics::heightmap>(generate_heightmap(settings)));

  utility::logger<"terrain">::info("Generated terrain: {}x{} @ {} units/cell", settings.width, settings.depth, settings.cell_size);
}

auto terrain_module::load(const std::filesystem::path& path, std::float_t cell_size, std::float_t height_scale) -> bool {
  const auto resolved = core::engine::project().assets_directory() / path;

  auto width = 0;
  auto depth = 0;
  auto channels = 0;

  const auto pixels = std::unique_ptr<stbi_us, decltype(&stbi_image_free)>{stbi_load_16(resolved.string().c_str(), &width, &depth, &channels, 1), &stbi_image_free};

  if (!pixels || width < 2 || depth < 2) {
    utility::logger<"terrain">::error("Could not load heightmap '{}': {}", resolved.generic_string(), stbi_failure_reason() ? stbi_failure_reason() : "too small");
    return false;
  }

  auto heights = std::vector<std::float_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(depth));

  for (auto i = std::size_t{0u}; i < heights.size(); ++i) {
    heights[i] = static_cast<std::float_t>(pixels.get()[i]) / 65535.0f * height_scale;
  }

  _rebuild(std::make_shared<const physics::heightmap>(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(depth), cell_size, std::move(heights)));

  utility::logger<"terrain">::info("Loaded terrain '{}': {}x{} @ {} units/cell", path.generic_string(), width, depth, cell_size);

  return true;
}

auto terrain_module::create(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::span<const std::float_t> heights) -> bool {
  if (width < 2u || depth < 2u || !(cell_size > 0.0f) || heights.size() != static_cast<std::size_t>(width) * depth) {
    utility::logger<"terrain">::error("Cannot create a {}x{} terrain @ {} units/cell from {} heights", width, depth, cell_size, heights.size());
    return false;
  }

  _rebuild(std::make_shared<const physics::heightmap>(width, depth, cell_size, std::vector<std::float_t>{heights.begin(), heights.end()}));

  return true;
}

auto terrain_module::set_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::span<const std::float_t> heights) -> bool {
  if (!_heightmap || !_heightmap->contains_region(x, z, width, depth) || heights.size() != static_cast<std::size_t>(width) * depth) {
    utility::logger<"terrain">::error("Cannot set {} heights at ({}, {}) size {}x{}: no terrain, or outside it", heights.size(), x, z, width, depth);
    return false;
  }

  _heightmap = std::make_shared<const physics::heightmap>(_heightmap->with_region(x, z, width, depth, heights));

  if (_terrain_node.is_valid()) {
    _terrain_node.get_component<physics::heightfield_collider>().data = _heightmap;
  }

  // One sample further on every side: the normals there read the edited heights.
  const auto min_x = x == 0u ? 0u : x - 1u;
  const auto min_z = z == 0u ? 0u : z - 1u;
  const auto max_x = x + width;
  const auto max_z = z + depth;

  for (auto& chunk : _chunks) {
    const auto first_x = chunk.x * terrain_chunk_cells;
    const auto first_z = chunk.z * terrain_chunk_cells;

    if (first_x <= max_x && first_x + terrain_chunk_cells >= min_x && first_z <= max_z && first_z + terrain_chunk_cells >= min_z) {
      chunk.is_dirty = true;
    }
  }

  return true;
}

auto terrain_module::set_material(const assets::material_handle& material) -> void {
  _material = material.is_valid() ? material : _default_material();

  for (auto& chunk : _chunks) {
    if (chunk.node.is_valid()) {
      chunk.node.get_component<scenes::mesh_renderer>().materials = {_material};
    }
  }
}

auto terrain_module::_default_material() -> const assets::material_handle& {
  if (!_fallback_material.is_valid()) {
    _fallback_material = core::engine::get_module<assets::assets_module>().create_material(assets::material::create_info{
      .name = "Terrain",
      .base_color_factor = math::color{0.35f, 0.5f, 0.25f, 1.0f},
      .metallic_factor = 0.0f,
      .roughness_factor = 0.9f
    });
  }

  return _fallback_material;
}

auto terrain_module::_rebuild(std::shared_ptr<const physics::heightmap> map) -> void {
  _heightmap = std::move(map);
  _material = _default_material();

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  if (_terrain_node.is_valid()) {
    scene.destroy_node(_terrain_node);
  }

  for (auto& chunk : _chunks) {
    _retired_meshes.push_back(std::move(chunk.mesh));
  }

  _chunks.clear();

  _terrain_node = scene.create_node("Terrain");
  _terrain_node.add_component<physics::heightfield_collider>(physics::heightfield_collider{_heightmap});

  for (auto z = std::uint32_t{0u}; z < terrain_chunk_count(_heightmap->depth()); ++z) {
    for (auto x = std::uint32_t{0u}; x < terrain_chunk_count(_heightmap->width()); ++x) {
      auto node = scene.create_node("Terrain Chunk");
      node.set_parent(_terrain_node);
      node.add_component<scenes::mesh_renderer>(scenes::mesh_renderer{.materials = {_material}});

      _chunks.push_back(terrain_chunk{.x = x, .z = z, .node = node});
    }
  }
}

auto terrain_module::_build_dirty_chunks() -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  for (const auto& mesh : _retired_meshes) {
    assets_module.release_mesh(mesh);
  }

  _retired_meshes.clear();

  // The scene holding the terrain was unloaded, or a script destroyed the node.
  if (!_chunks.empty() && !_terrain_node.is_valid()) {
    for (const auto& chunk : _chunks) {
      assets_module.release_mesh(chunk.mesh);
    }

    _chunks.clear();
    _heightmap.reset();
    _material = {};

    return;
  }

  for (auto& chunk : _chunks) {
    if (!chunk.is_dirty) {
      continue;
    }

    chunk.is_dirty = false;

    if (!chunk.node.is_valid()) {
      continue;
    }

    auto data = build_terrain_chunk(*_heightmap, chunk.x, chunk.z, _material);

    assets_module.release_mesh(chunk.mesh);
    chunk.mesh = assets_module.create_dynamic_mesh(data.vertices, data.indices, std::move(data.submeshes), data.bounds);

    chunk.node.get_component<scenes::mesh_renderer>().mesh = chunk.mesh;
  }
}

auto terrain_module::sample_height(const math::vector2& world_xz) const -> std::float_t {
  if (!_heightmap) {
    utility::logger<"terrain">::warn("sample_height called before generate() -- returning 0");
    return 0.0f;
  }

  return _heightmap->sample_bilinear(world_xz);
}

auto terrain_module::sample_normal(const math::vector2& world_xz) const -> math::vector3 {
  if (!_heightmap) {
    utility::logger<"terrain">::warn("sample_normal called before generate() -- returning +Y");
    return math::vector3{0.0f, 1.0f, 0.0f};
  }

  return _heightmap->sample_normal(world_xz);
}

} // namespace sbx::terrain
