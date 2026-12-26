// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/terrain/terrain_module.hpp>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/math/color.hpp>

#include <libsbx/core/project.hpp>

#include <libsbx/async/async_module.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/resources/image.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/view.hpp>

#include <libsbx/physics/collider.hpp>

#include <libsbx/render/render_pass.hpp>

#include <libsbx/utility/logger.hpp>

#include <libsbx/terrain/terrain_chunking.hpp>

#include <stb_image.h>

namespace sbx::terrain {

// Meshes kept after their tiles went out of use, at about 0.4 MB each.
inline constexpr auto max_unused_meshes = std::size_t{128u};

terrain_module::terrain_module() {
  auto& presentation_module = core::engine::get_module<render::presentation_module>();

  presentation_module.on_render_idle().connect([this]() { _update_tiles(); });
}

auto terrain_module::generate(const heightmap_generator_settings& settings) -> void {
  _rebuild(std::make_shared<physics::heightmap>(generate_heightmap(settings)));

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

  _rebuild(std::make_shared<physics::heightmap>(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(depth), cell_size, std::move(heights)));

  utility::logger<"terrain">::info("Loaded terrain '{}': {}x{} @ {} units/cell", path.generic_string(), width, depth, cell_size);

  return true;
}

auto terrain_module::create(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::span<const std::float_t> heights) -> bool {
  if (width < 2u || depth < 2u || !(cell_size > 0.0f) || heights.size() != static_cast<std::size_t>(width) * depth) {
    utility::logger<"terrain">::error("Cannot create a {}x{} terrain @ {} units/cell from {} heights", width, depth, cell_size, heights.size());
    return false;
  }

  _rebuild(std::make_shared<physics::heightmap>(width, depth, cell_size, std::vector<std::float_t>{heights.begin(), heights.end()}));

  return true;
}

auto terrain_module::set_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::span<const std::float_t> heights) -> bool {
  if (!_heightmap || !_heightmap->contains_region(x, z, width, depth) || heights.size() != static_cast<std::size_t>(width) * depth) {
    utility::logger<"terrain">::error("Cannot set {} heights at ({}, {}) size {}x{}: no terrain, or outside it", heights.size(), x, z, width, depth);
    return false;
  }

  auto collider = _terrain_node.is_valid() ? _terrain_node.try_get_component<physics::heightfield_collider>() : memory::observer_ptr<physics::heightfield_collider>{};

  // A copy of a large terrain costs milliseconds, so it is only made for someone else who still reads the old heights.
  const auto own_references = collider && collider->data == _heightmap ? 2 : 1;

  if (_heightmap.use_count() > own_references) {
    _heightmap = std::make_shared<physics::heightmap>(*_heightmap);
  }

  _heightmap->set_region(x, z, width, depth, heights);

  if (collider) {
    collider->data = _heightmap;
  }

  // One sample further on every side: the normals there read the edited heights.
  const auto min_x = x == 0u ? 0u : x - 1u;
  const auto min_z = z == 0u ? 0u : z - 1u;
  const auto max_x = std::min(x + width, _heightmap->width() - 1u);
  const auto max_z = std::min(z + depth, _heightmap->depth() - 1u);

  if (_quadtree) {
    _quadtree->mark_dirty(min_x, min_z, max_x - min_x + 1u, max_z - min_z + 1u);
  }

  return true;
}

auto terrain_module::set_material(const assets::material_handle& material) -> void {
  _material = material.is_valid() ? material : _default_material();

  for (auto& node : _nodes) {
    if (node.is_valid()) {
      node.get_component<scenes::mesh_renderer>().materials = {_material};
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

auto terrain_module::_rebuild(std::shared_ptr<physics::heightmap> map) -> void {
  _heightmap = std::move(map);
  _material = _default_material();

  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  if (_terrain_node.is_valid()) {
    scene.destroy_node(_terrain_node);
  }

  for (auto& tile : _tiles) {
    _retired_meshes.push_back(std::move(tile.mesh));
  }

  _quadtree.reset();
  _tiles.clear();
  _shown.clear();
  _nodes.clear();

  // generate() takes any size, but there is nothing to draw without a cell.
  if (_heightmap->width() >= 2u && _heightmap->depth() >= 2u) {
    _quadtree.emplace(*_heightmap);
    _tiles.resize(_quadtree->tile_count());
  }

  _terrain_node = scene.create_node("Terrain");
  _terrain_node.add_component<physics::heightfield_collider>(physics::heightfield_collider{_heightmap});
}

auto terrain_module::_update_tiles() -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  for (const auto& mesh : _retired_meshes) {
    assets_module.release_mesh(mesh);
  }

  _retired_meshes.clear();

  if (!_quadtree) {
    return;
  }

  // The scene holding the terrain was unloaded, or a script destroyed the node.
  if (!_terrain_node.is_valid()) {
    for (const auto& tile : _tiles) {
      assets_module.release_mesh(tile.mesh);
    }

    _quadtree.reset();
    _tiles.clear();
    _shown.clear();
    _nodes.clear();
    _heightmap.reset();
    _material = {};

    return;
  }

  // The nodes may still hold these meshes, so everything shown is assigned again below.
  const auto updated = _quadtree->update(*_heightmap);

  for (const auto& id : updated) {
    auto& tile = _tiles[_quadtree->index_of(id)];

    assets_module.release_mesh(tile.mesh);
    tile.mesh = {};
  }

  const auto views = _collect_views();
  auto selected = _quadtree->select(views);

  auto missing = std::vector<terrain_tile_id>{};

  for (const auto& id : selected) {
    const auto& tile = _tiles[_quadtree->index_of(id)];

    // An edit next to a tile can make its neighbor coarser than its skirt was made for.
    if (!tile.mesh.is_valid() || tile.skirt_depth < _quadtree->skirt_depth_of(id)) {
      missing.push_back(id);
    }
  }

  if (updated.empty() && missing.empty() && selected == _shown) {
    return;
  }

  // The new tiles replace the old ones in the same frame, so there is never a hole.
  auto meshes = std::vector<terrain_mesh_data>(missing.size());

  core::engine::get_module<async::async_module>().pool().parallel_for(0u, missing.size(), 4u, [&](std::size_t index) {
    meshes[index] = build_terrain_tile(*_heightmap, missing[index], _quadtree->skirt_depth_of(missing[index]), _material);
  });

  for (auto index = std::size_t{0u}; index < missing.size(); ++index) {
    auto& tile = _tiles[_quadtree->index_of(missing[index])];
    auto& data = meshes[index];

    assets_module.release_mesh(tile.mesh);
    tile.mesh = assets_module.create_dynamic_mesh(data.vertices, data.indices, std::move(data.submeshes), data.bounds);
    tile.skirt_depth = _quadtree->skirt_depth_of(missing[index]);
  }

  _show(selected);
  _shown = std::move(selected);

  _drop_unused_meshes();
}

auto terrain_module::_show(const std::vector<terrain_tile_id>& tiles) -> void {
  auto& scene = core::engine::get_module<scenes::scenes_module>().active_scene();

  // A script may have destroyed some.
  std::erase_if(_nodes, [](const scenes::node& node) { return !node.is_valid(); });

  while (_nodes.size() < tiles.size()) {
    auto node = scene.create_node("Terrain Tile");
    node.set_parent(_terrain_node);
    node.add_component<scenes::mesh_renderer>(scenes::mesh_renderer{.materials = {_material}});

    _nodes.push_back(node);
  }

  ++_change_count;

  for (auto index = std::size_t{0u}; index < _nodes.size(); ++index) {
    auto& renderer = _nodes[index].get_component<scenes::mesh_renderer>();

    if (index >= tiles.size()) {
      renderer.mesh = {};
      continue;
    }

    auto& tile = _tiles[_quadtree->index_of(tiles[index])];

    tile.last_shown = _change_count;
    renderer.mesh = tile.mesh;
  }
}

auto terrain_module::_drop_unused_meshes() -> void {
  auto unused = std::vector<std::size_t>{};

  for (auto index = std::size_t{0u}; index < _tiles.size(); ++index) {
    if (_tiles[index].mesh.is_valid() && _tiles[index].last_shown != _change_count) {
      unused.push_back(index);
    }
  }

  if (unused.size() <= max_unused_meshes) {
    return;
  }

  std::ranges::sort(unused, {}, [this](std::size_t index) { return _tiles[index].last_shown; });
  unused.resize(unused.size() - max_unused_meshes);

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  for (const auto index : unused) {
    assets_module.release_mesh(_tiles[index].mesh);
    _tiles[index].mesh = {};
  }
}

auto terrain_module::_collect_views() -> std::vector<terrain_view> {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& scene = scenes_module.active_scene();
  auto& registry = graphics_module.resource_registry();

  const auto& scene_view = scenes_module.view();

  const auto lod_bias = core::engine::has_project() ? core::engine::project().lod_bias() : core::project::default_lod_bias;
  const auto accepted_pixels = render::lod_error_pixels / std::max(lod_bias, 0.01f);

  auto views = std::vector<terrain_view>{};

  const auto add_view = [&](const auto& camera, const math::vector3& position, std::uint32_t height) {
    if (height == 0u) {
      return;
    }

    views.push_back(terrain_view{
      .position = position,
      .tolerance = accepted_pixels * 2.0f * scenes::half_height_at(camera, 1.0f) / static_cast<std::float_t>(height),
      .is_orthographic = camera.projection == scenes::camera_projection::orthographic
    });
  };

  const auto add_node = [&](scenes::node node, std::uint32_t height) {
    const auto& world = node.get_component<scenes::world_transform>();

    add_view(node.get_component<scenes::camera>(), math::vector3{world.matrix[3]}, height);
  };

  if (scene_view.camera_override) {
    add_view(*scene_view.camera_override, scene_view.camera_override->position, scene_view.target_extent.y());

    if (auto inset = scene.find(scene_view.inset_camera); inset.is_valid() && inset.has_component<scenes::camera>()) {
      add_node(inset, scene_view.inset_extent.y());
    }
  } else {
    for (auto camera : scenes_module.screen_cameras()) {
      const auto rect = scenes::viewport_pixel_rect(camera.get_component<scenes::camera>().viewport, scene_view.target_extent);

      add_node(camera, rect.extent.y());
    }
  }

  for (auto camera : scenes_module.texture_cameras()) {
    const auto image = assets_module.image_handle_for(camera.get_component<scenes::camera>().target);

    if (image.is_valid()) {
      add_node(camera, registry.get<graphics::image>(image).extent().y());
    }
  }

  return views;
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
