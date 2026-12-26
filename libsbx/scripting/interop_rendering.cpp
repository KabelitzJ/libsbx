// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scripting/interop.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <libsbx/utility/logger.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/matrix_cast.hpp>

#include <libsbx/assets/asset_cooker.hpp>
#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/primitive_meshes.hpp>
#include <libsbx/assets/render_texture.hpp>
#include <libsbx/assets/asset_type.hpp>

#include <vulkan/vulkan.h>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>

#include <libsbx/render/scene_renderer_module.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/scripting/scripting_module.hpp>

namespace sbx::scripting {

auto build_script_mesh(math::vector3* positions, math::vector3* normals, math::vector2* uvs, math::vector2* uv1s, math::color* colors, std::uint32_t vertex_count, std::uint32_t* indices, std::uint32_t index_count) -> pending_geometry {
  auto geometry = pending_geometry{};
  geometry.vertices.reserve(vertex_count);

  for (auto index = std::uint32_t{0}; index < vertex_count; ++index) {
    auto vertex = assets::vertex{positions[index], normals[index], uvs[index], math::vector4{1.0f, 0.0f, 0.0f, 1.0f}};

    if (colors) {
      vertex.color = colors[index];
    }

    if (uv1s) {
      vertex.uv1 = uv1s[index];
    }

    geometry.vertices.push_back(vertex);
    geometry.bounds.include(positions[index]);
  }

  geometry.indices = std::vector<std::uint32_t>{indices, indices + index_count};
  assets::asset_cooker::generate_tangents(geometry.vertices, geometry.indices, 0u, vertex_count, 0u, index_count);

  return geometry;
}

auto interop::apply_pending_geometry() -> void {
  auto& pending = core::engine::get_module<scripting_module>().resources().pending_geometries;

  if (pending.empty()) {
    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto& scene = scenes_module.active_scene();

  for (auto& [uuid, geometry] : pending) {
    auto node = scene.find(math::uuid::from_value(uuid));

    if (!node.is_valid()) {
      continue;
    }

    if (geometry.instanced) {
      if (auto instanced = node.try_get_component<scenes::instanced_mesh_renderer>()) {
        // An asset mesh is shared with every other user; only a mesh built for this component is released.
        if (instanced->owns_mesh) {
          assets_module.release_mesh(instanced->mesh);
        }

        instanced->mesh = assets_module.create_dynamic_mesh(geometry.vertices, geometry.indices, std::move(geometry.submeshes), geometry.bounds);
        instanced->owns_mesh = true;
      }

      continue;
    }

    auto renderer = node.try_get_component<scenes::mesh_renderer>();

    if (!renderer) {
      continue;
    }

    // Meshes are never reused in place, so the replaced one must be released or its buffers leak.
    assets_module.release_mesh(renderer->mesh);

    // create_dynamic_mesh is resident immediately, so there is no frame without a mesh.
    renderer->mesh = assets_module.create_dynamic_mesh(geometry.vertices, geometry.indices, std::move(geometry.submeshes), geometry.bounds);
  }

  pending.clear();
}

auto interop::mesh_renderer_set_geometry(std::uint64_t uuid, math::vector3* positions, math::vector3* normals, math::vector2* uvs, math::vector2* uv1s, math::color* colors, std::uint32_t vertex_count, std::uint32_t* indices, std::uint32_t index_count, math::color* tint) -> void {
  if (!positions || !normals || !uvs || !indices || vertex_count == 0u || index_count == 0u) {
    utility::logger<"scripting">::error("Attempting to call mesh_renderer_set_geometry with invalid geometry");

    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("Attempting to call mesh_renderer_set_geometry on an invalid node");

    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto geometry = build_script_mesh(positions, normals, uvs, uv1s, colors, vertex_count, indices, index_count);

  auto& renderer = node.get_or_add_component<scenes::mesh_renderer>();

  // Reused across calls: create_material has a fixed capacity that per-frame calls would exhaust.
  auto material = assets::material_handle{};

  if (!renderer.materials.empty() && renderer.materials.front().is_valid()) {
    material = renderer.materials.front();

    if (tint) {
      assets_module.update_material(material, assets::material::create_info{
        .base_color_factor = *tint,
        .metallic_factor = 0.0f,
        .roughness_factor = 0.8f
      });
    }
  } else {
    material = assets_module.create_material(assets::material::create_info{
      .name = "Script Mesh",
      .base_color_factor = tint ? *tint : math::color::white(),
      .metallic_factor = 0.0f,
      .roughness_factor = 0.8f
    });
  }

  geometry.submeshes = std::vector<assets::mesh::submesh>{assets::mesh::submesh{0u, index_count, geometry.bounds, material}};

  // Swapped in by apply_pending_geometry once the render thread is done with the current mesh.
  core::engine::get_module<scripting_module>().resources().pending_geometries[uuid] = std::move(geometry);

  renderer.materials = std::vector<assets::material_handle>{material};
}

auto interop::instanced_mesh_renderer_set_geometry(std::uint64_t uuid, math::vector3* positions, math::vector3* normals, math::vector2* uvs, math::color* colors, std::uint32_t vertex_count, std::uint32_t* indices, std::uint32_t index_count) -> void {
  if (!positions || !normals || !uvs || !indices || vertex_count == 0u || index_count == 0u) {
    utility::logger<"scripting">::error("instanced_mesh_renderer_set_geometry: invalid geometry");
    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("instanced_mesh_renderer_set_geometry: invalid node");
    return;
  }

  auto& renderer = node.get_or_add_component<scenes::instanced_mesh_renderer>();

  // The default goes on the built mesh's submesh, not into the override, so a later SetMesh still draws the asset's own materials; reused while the previous built mesh has one.
  auto material = (renderer.owns_mesh && renderer.mesh.is_valid() && !renderer.mesh->submeshes().empty()) ? renderer.mesh->submeshes().front().material : assets::material_handle{};

  if (!material.is_valid()) {
    material = core::engine::get_module<assets::assets_module>().create_material(assets::material::create_info{
      .name = "Script Instanced Mesh",
      .metallic_factor = 0.0f,
      .roughness_factor = 0.8f
    });
  }

  auto geometry = build_script_mesh(positions, normals, uvs, nullptr, colors, vertex_count, indices, index_count);
  geometry.submeshes = std::vector<assets::mesh::submesh>{assets::mesh::submesh{0u, index_count, geometry.bounds, material}};
  geometry.instanced = true;
  core::engine::get_module<scripting_module>().resources().pending_geometries[uuid] = std::move(geometry);
}

auto interop::instanced_mesh_renderer_set_material(std::uint64_t uuid, std::uint64_t material_uuid) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("instanced_mesh_renderer_set_material: invalid node");
    return;
  }

  // 0 (C# null) clears the override, so each submesh draws with its own material again.
  auto& renderer = node.get_or_add_component<scenes::instanced_mesh_renderer>();
  renderer.material = material_uuid != 0u ? core::engine::get_module<assets::assets_module>().load_material(math::uuid::from_value(material_uuid)) : assets::material_handle{};
}

// The texture behind a script's handle in the format needed here, whichever format the script loaded it in. Invalid for 0 and for a handle nothing belongs to.
static auto texture_in_format(std::uint64_t handle, graphics::format format) -> assets::texture2d_handle {
  if (handle == 0u) {
    return assets::texture2d_handle{};
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto texture = assets_module.find_texture(math::uuid::from_value(handle));

  // A texture made at runtime has no file to load again.
  if (!texture.is_valid() || assets_module.path_of(texture->id()).empty()) {
    return texture;
  }

  return assets_module.load_texture(texture->id(), format);
}

auto interop::instanced_mesh_renderer_set_impostor(std::uint64_t uuid, std::uint64_t color_uuid, std::uint64_t normal_uuid) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("instanced_mesh_renderer_set_impostor: invalid node");
    return;
  }

  auto& renderer = node.get_or_add_component<scenes::instanced_mesh_renderer>();

  // The script may have loaded the normal atlas as sRGB, which would bend every normal.
  renderer.impostor_color = texture_in_format(color_uuid, graphics::format::r8g8b8a8_srgb);
  renderer.impostor_normal = texture_in_format(normal_uuid, graphics::format::r8g8b8a8_unorm);
}

auto interop::instanced_mesh_renderer_set_mesh(std::uint64_t uuid, std::uint64_t mesh_uuid) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("instanced_mesh_renderer_set_mesh: invalid node");
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto& renderer = node.get_or_add_component<scenes::instanced_mesh_renderer>();

  // A SetGeometry still waiting would replace this mesh at render idle; the map is shared with MeshRenderer.SetGeometry, so only an instanced entry is dropped.
  auto& pending = core::engine::get_module<scripting_module>().resources().pending_geometries;

  if (const auto entry = pending.find(uuid); entry != pending.end() && entry->second.instanced) {
    pending.erase(entry);
  }

  // The render thread may still draw a built mesh this frame, so it's retired, never freed on the spot.
  if (renderer.owns_mesh) {
    assets_module.release_mesh(renderer.mesh);
  }

  renderer.mesh = mesh_uuid != 0u ? assets_module.load_mesh(math::uuid::from_value(mesh_uuid)) : assets::mesh_handle{};
  renderer.owns_mesh = false;
}

auto interop::mesh_load(managed::utf8_view path) -> std::uint64_t {
  const auto mesh = core::engine::get_module<assets::assets_module>().load_mesh(std::filesystem::path{path.view()});

  return mesh.is_valid() ? mesh->id().value() : 0u;
}

auto interop::mesh_primitive(std::uint32_t kind) -> std::uint64_t {
  if (kind > static_cast<std::uint32_t>(assets::primitive_mesh_kind::cylinder)) {
    utility::logger<"scripting">::error("Mesh.Primitive: unknown primitive {}", kind);
    return 0u;
  }

  const auto mesh = core::engine::get_module<assets::assets_module>().load_mesh(assets::primitive_mesh_uuid(static_cast<assets::primitive_mesh_kind>(kind)));

  return mesh.is_valid() ? mesh->id().value() : 0u;
}

auto interop::mesh_is_loaded(std::uint64_t mesh_uuid) -> managed::bool32 {
  if (mesh_uuid == 0u) {
    return false;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto mesh = assets_module.load_mesh(math::uuid::from_value(mesh_uuid));

  return mesh.is_loaded();
}

auto interop::instanced_mesh_renderer_set_instances(std::uint64_t uuid, scenes::instance_data* instances, std::uint32_t count) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || (!instances && count > 0u)) {
    utility::logger<"scripting">::error("instanced_mesh_renderer_set_instances: invalid node or data");
    return;
  }

  // The GPU copy is rebuilt from this by scene_renderer_module at render idle.
  auto& renderer = node.get_or_add_component<scenes::instanced_mesh_renderer>();
  renderer.data = count > 0u ? std::make_shared<const std::vector<scenes::instance_data>>(instances, instances + count) : nullptr;
}

auto interop::mesh_renderer_set_material(std::uint64_t uuid, std::uint32_t submesh_index, std::uint64_t material_uuid) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("Attempting to call mesh_renderer_set_material on an invalid node");

    return;
  }

  auto& renderer = node.get_or_add_component<scenes::mesh_renderer>();

  if (renderer.materials.size() <= submesh_index) {
    renderer.materials.resize(submesh_index + 1u);
  }

  if (material_uuid == 0u) {
    renderer.materials[submesh_index] = assets::material_handle{};

    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  renderer.materials[submesh_index] = assets_module.load_material(math::uuid::from_value(material_uuid));
}

auto interop::material_load(managed::utf8_view path) -> std::uint64_t {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(std::filesystem::path{path.view()});

  return material.is_valid() ? material->id().value() : 0u;
}

auto interop::texture_load(managed::utf8_view path, std::uint32_t format) -> std::uint64_t {
  const auto native_format = [format]() -> graphics::format {
    switch (format) {
      case 0u: return graphics::format::r8g8b8a8_unorm;
      case 1u: return graphics::format::r32_sfloat;
      case 2u: return graphics::format::r8_unorm;
      case 3u: return graphics::format::r8g8b8a8_srgb;
      default: {
        utility::logger<"scripting">::error("texture_load: invalid format {}", format);
        return graphics::format::r8g8b8a8_srgb;
      }
    }
  }();

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto texture = assets_module.load_texture(std::filesystem::path{path.view()}, native_format);

  // The record's handle, not the asset id: the same file loaded in another format is a separate record with the same id.
  return texture.is_valid() ? texture->handle().value() : 0u;
}

auto storage_image_format(std::uint32_t format) -> std::optional<graphics::format> {
  switch (format) {
    case 0u: return graphics::format::r8g8b8a8_unorm;
    case 1u: return graphics::format::r32_sfloat;
    case 2u: return graphics::format::r8_unorm;
    default: return std::nullopt;
  }
}

auto interop::texture_create_storage_image(std::uint32_t width, std::uint32_t height, std::uint32_t format) -> std::uint64_t {
  auto native_format = storage_image_format(format);

  if (!native_format) {
    utility::logger<"scripting">::error("texture_create_storage_image: invalid format {}", format);
    native_format = graphics::format::r8g8b8a8_unorm;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto texture = assets_module.create_storage_image(width, height, *native_format);

  return texture.is_valid() ? texture->id().value() : 0u;
}

auto interop::texture_read_pixels(std::uint64_t texture_uuid, std::uint32_t width, std::uint32_t height, std::uint32_t format, math::color* out_pixels) -> void {
  if (!out_pixels) {
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto texture = assets_module.find_texture(math::uuid::from_value(texture_uuid));

  const auto source_image_handle = assets_module.image_handle_for(texture);

  if (!source_image_handle.is_valid()) {
    utility::logger<"scripting">::error("texture_read_pixels: no resident image for texture {}", texture_uuid);
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  auto& source_image = registry.get<graphics::image>(source_image_handle);

  // Only storage images live in `general`, the layout the copy below reads from.
  if ((source_image.usage() & graphics::image_usage::storage) != graphics::image_usage::storage) {
    utility::logger<"scripting">::error("texture_read_pixels: texture {} is not a storage image (only CreateStorageImage textures can be read back)", texture_uuid);
    return;
  }

  const auto& extent = source_image.extent();

  if (width != extent.x() || height != extent.y()) {
    utility::logger<"scripting">::error("texture_read_pixels: requested {}x{} but texture {} is {}x{}", width, height, texture_uuid, extent.x(), extent.y());
    return;
  }

  if (storage_image_format(format) != source_image.format()) {
    utility::logger<"scripting">::error("texture_read_pixels: format {} does not match texture {}'s format", format, texture_uuid);
    return;
  }

  const auto bytes_per_pixel = std::size_t{format == 2u ? 1u : 4u}; // R8 is 1 byte; RGBA8 and R32 float are 4

  const auto byte_size = static_cast<graphics::buffer::size_type>(width) * static_cast<graphics::buffer::size_type>(height) * bytes_per_pixel;

  const auto staging_handle = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = byte_size,
    .usage = graphics::buffer_usage::transfer_destination,
    .memory = graphics::memory_usage::host_read,
    .name = "Texture Readback Staging"
  });

  auto& staging = registry.get<graphics::buffer>(staging_handle);

  auto command_buffer = graphics::command_buffer{graphics::queue::type::compute, true};

  auto region = VkBufferImageCopy{};
  region.bufferOffset = 0u;
  region.bufferRowLength = 0u;
  region.bufferImageHeight = 0u;
  region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  region.imageSubresource.mipLevel = 0u;
  region.imageSubresource.baseArrayLayer = 0u;
  region.imageSubresource.layerCount = 1u;
  region.imageOffset = VkOffset3D{0, 0, 0};
  region.imageExtent = VkExtent3D{width, height, 1u};

  vkCmdCopyImageToBuffer(command_buffer.handle(), source_image.handle(), VK_IMAGE_LAYOUT_GENERAL, staging.handle(), 1u, &region);

  command_buffer.submit_idle();

  const auto* source = static_cast<const std::byte*>(staging.mapped());

  for (auto y = std::uint32_t{0u}; y < height; ++y) {
    for (auto x = std::uint32_t{0u}; x < width; ++x) {
      const auto pixel_index = static_cast<std::size_t>(y) * width + x;
      const auto* pixel = source + pixel_index * bytes_per_pixel;

      switch (format) {
        case 2u: { // R8 unorm
          const auto value = static_cast<std::float_t>(*reinterpret_cast<const std::uint8_t*>(pixel)) / 255.0f;
          out_pixels[pixel_index] = math::color{value, 0.0f, 0.0f, 1.0f};
          break;
        }
        case 1u: { // R32 float
          auto value = std::float_t{};
          std::memcpy(&value, pixel, sizeof(value));
          out_pixels[pixel_index] = math::color{value, 0.0f, 0.0f, 1.0f};
          break;
        }
        default: { // RGBA8 unorm
          const auto* rgba = reinterpret_cast<const std::uint8_t*>(pixel);
          out_pixels[pixel_index] = math::color{rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, rgba[3] / 255.0f};
          break;
        }
      }
    }
  }

  // retire() requires a non-decreasing timeline across the whole pool, so use the real frame index even though the buffer is already idle.
  registry.retire(staging_handle, graphics_module.frame_context().frame_index());
}

auto interop::debug_write_png(managed::utf8_view path, std::uint32_t width, std::uint32_t height, const std::uint8_t* rgba_pixels) -> managed::bool32 {
  if (!rgba_pixels || width == 0u || height == 0u) {
    return false;
  }

  const auto path_string = path.str();

  if (const auto parent = std::filesystem::path{path_string}.parent_path(); !parent.empty()) {
    std::filesystem::create_directories(parent);
  }

  const auto result = stbi_write_png(path_string.c_str(), static_cast<int>(width), static_cast<int>(height), 4, rgba_pixels, static_cast<int>(width) * 4);

  if (result == 0) {
    utility::logger<"scripting">::error("debug_write_png: failed to write '{}'", path_string);
    return false;
  }

  return true;
}

auto interop::texture_release(std::uint64_t texture_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto texture = assets_module.find_texture(math::uuid::from_value(texture_uuid));

  assets_module.release_texture(texture);
}

auto render_texture_graphics_format(std::uint32_t format) -> graphics::format {
  return assets::to_graphics_format(format == 1u ? assets::render_texture_format::rgba16f : assets::render_texture_format::rgba8);
}

auto interop::render_texture_create(std::uint32_t width, std::uint32_t height, std::uint32_t format) -> std::uint64_t {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto texture = assets_module.create_render_texture(std::max(width, 1u), std::max(height, 1u), render_texture_graphics_format(format));

  return texture.is_valid() ? texture->handle().value() : 0u;
}

auto interop::render_texture_load(managed::utf8_view path) -> std::uint64_t {
  const auto file = std::filesystem::path{path.view()};

  if (assets::asset_type_of(file) != assets::asset_type::render_texture) {
    utility::logger<"scripting">::error("RenderTexture.Load: '{}' is not a .rendertexture", file.string());
    return 0u;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto texture = assets_module.load_texture(file);

  return texture.is_valid() ? texture->handle().value() : 0u;
}

auto interop::texture2d_array_create(std::uint64_t* layer_uuids, std::uint32_t layer_count, std::uint32_t width, std::uint32_t height) -> std::uint64_t {
  if (!layer_uuids) {
    return 0u;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto layers = std::vector<assets::texture2d_handle>{};
  layers.reserve(layer_count);

  for (auto i = std::uint32_t{0u}; i < layer_count; ++i) {
    layers.push_back(assets_module.find_texture(math::uuid::from_value(layer_uuids[i])));
  }

  auto array = assets_module.create_texture2d_array(layers, math::vector2u{width, height});

  return array.is_valid() ? array->id().value() : 0u;
}

auto interop::texture2d_array_is_resident(std::uint64_t array_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  return assets_module.is_resident(assets_module.find_texture2d_array(math::uuid::from_value(array_uuid)));
}

auto interop::texture2d_array_release(std::uint64_t array_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  assets_module.release_texture2d_array(assets_module.find_texture2d_array(math::uuid::from_value(array_uuid)));
}

auto interop::material_release(std::uint64_t material_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  assets_module.release_material(material);
}

auto interop::texture_is_resident(std::uint64_t texture_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto texture = assets_module.find_texture(math::uuid::from_value(texture_uuid));

  return assets_module.is_resident(texture);
}

auto interop::font_load(managed::utf8_view path) -> std::uint64_t {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto font = assets_module.load_font(std::filesystem::path{path.view()});

  return font.is_valid() ? font->id().value() : 0u;
}

auto interop::font_is_resident(std::uint64_t font_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto font = assets_module.load_font(math::uuid::from_value(font_uuid));

  return font.is_valid() && assets_module.is_resident(font);
}

auto interop::font_get_glyph(std::uint64_t font_uuid, std::uint32_t codepoint, font_glyph_data* out) -> managed::bool32 {
  if (!out) {
    return false;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto font = assets_module.load_font(math::uuid::from_value(font_uuid));

  if (!font.is_valid()) {
    return false;
  }

  const auto glyph = font->glyph_for(codepoint);

  // The uv rect is only meaningful in the atlas a material samples: glyphs rasterized at runtime and fallback glyphs live in other pages.
  if (!glyph || glyph->texture.get() != font->atlas().get()) {
    return false;
  }

  *out = font_glyph_data{
    glyph->uv_rect.x(), glyph->uv_rect.y(), glyph->uv_rect.z(), glyph->uv_rect.w(),
    glyph->width, glyph->height, glyph->bearing_x, glyph->bearing_y, glyph->advance
  };

  return true;
}

auto interop::font_get_metrics(std::uint64_t font_uuid, math::vector3* out) -> void {
  if (!out) {
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto font = assets_module.load_font(math::uuid::from_value(font_uuid));

  *out = font.is_valid() ? math::vector3{font->line_height(), font->ascent(), font->descent()} : math::vector3{0.0f, 0.0f, 0.0f};
}

auto interop::material_set_generic_texture_font(std::uint64_t material_uuid, std::uint32_t index, std::uint64_t font_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));
  auto font = assets_module.load_font(math::uuid::from_value(font_uuid));

  if (!material.is_valid() || !font.is_valid()) {
    return;
  }

  if (index >= assets::material_max_textures) {
    utility::logger<"scripting">::error("material_set_generic_texture_font: index {} out of range (max {})", index, assets::material_max_textures);
    return;
  }

  auto create_info = material->to_create_info();
  create_info.generic_textures[index] = font->atlas();

  assets_module.update_material(material, create_info);
}

auto interop::material_is_loaded(std::uint64_t material_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  return material.is_loaded();
}

auto interop::material_create_instance(std::uint64_t source_uuid) -> std::uint64_t {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto source = assets_module.load_material(math::uuid::from_value(source_uuid));
  auto duplicated = assets_module.duplicate_material(source);

  return duplicated.is_valid() ? duplicated->id().value() : 0u;
}

auto interop::material_set_texture(std::uint64_t material_uuid, std::uint32_t slot, std::uint64_t texture_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  if (!material.is_valid()) {
    return;
  }

  auto texture = assets_module.find_texture(math::uuid::from_value(texture_uuid));

  auto create_info = material->to_create_info();

  switch (slot) {
    case 0u: create_info.albedo = texture; break;
    case 1u: create_info.normal = texture; break;
    case 2u: create_info.metallic_roughness = texture; break;
    case 3u: create_info.occlusion = texture; break;
    case 4u: create_info.emissive = texture; break;
    default: {
      utility::logger<"scripting">::error("material_set_texture: invalid slot {}", slot);
      return;
    }
  }

  assets_module.update_material(material, create_info);
}

auto interop::material_set_generic_param(std::uint64_t material_uuid, std::uint32_t index, std::float_t x, std::float_t y, std::float_t z, std::float_t w) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  if (!material.is_valid()) {
    return;
  }

  if (index >= assets::material_max_params) {
    utility::logger<"scripting">::error("material_set_generic_param: index {} out of range (max {})", index, assets::material_max_params);
    return;
  }

  // Shader properties pack several small values into one float4; writing all of it would clobber the others.
  if (const auto properties = assets::material_properties(*material); !properties.empty()) {
    const auto float4_mask = std::uint64_t{0xFu} << (index * 4u);
    const auto sharing = std::ranges::count_if(properties, [float4_mask](const auto& property) {
      return (assets::shader_property_component_mask(property.type, property.slot) & float4_mask) != 0u;
    });

    if (sharing > 1) {
      utility::logger<"scripting">::error("material_set_generic_param: generic param {} holds {} packed shader properties; set them by reference with SetFloat/SetVector/SetColor instead", index, sharing);
      return;
    }
  }

  auto create_info = material->to_create_info();
  create_info.generic_params[index] = math::vector4{x, y, z, w};

  assets_module.update_material(material, create_info);
}

auto interop::material_set_generic_texture_array(std::uint64_t material_uuid, std::uint32_t index, std::uint64_t array_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  if (!material.is_valid()) {
    return;
  }

  if (index >= assets::material_max_textures) {
    utility::logger<"scripting">::error("material_set_generic_texture_array: index {} out of range (max {})", index, assets::material_max_textures);
    return;
  }

  auto create_info = material->to_create_info();
  create_info.generic_texture_arrays[index] = assets_module.find_texture2d_array(math::uuid::from_value(array_uuid));

  assets_module.update_material(material, create_info);
}

auto interop::material_set_generic_texture(std::uint64_t material_uuid, std::uint32_t index, std::uint64_t texture_uuid) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  if (!material.is_valid()) {
    return;
  }

  if (index >= assets::material_max_textures) {
    utility::logger<"scripting">::error("material_set_generic_texture: index {} out of range (max {})", index, assets::material_max_textures);
    return;
  }

  auto create_info = material->to_create_info();
  create_info.generic_textures[index] = assets_module.find_texture(math::uuid::from_value(texture_uuid));
  create_info.generic_texture_arrays[index] = assets::texture2d_array_handle{};

  assets_module.update_material(material, create_info);
}

// The material shader's property named @p reference, or null.
static auto find_material_property(const assets::material_handle& material, const std::string& reference) -> memory::observer_ptr<const assets::shader_property> {
  if (!material.is_valid()) {
    return {};
  }

  const auto properties = assets::material_properties(*material);
  const auto entry = std::ranges::find(properties, reference, &assets::shader_property::reference);

  return entry != properties.end() ? memory::make_observer(*entry) : memory::observer_ptr<const assets::shader_property>{};
}

auto interop::material_has_property(std::uint64_t material_uuid, managed::utf8_view reference) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  const auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  return find_material_property(material, reference.str()).is_valid();
}

auto interop::material_set_property(std::uint64_t material_uuid, managed::utf8_view reference, std::float_t x, std::float_t y, std::float_t z, std::float_t w) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  const auto property = find_material_property(material, reference.str());

  if (!property || property->type == assets::shader_property_type::texture_value) {
    return false;
  }

  auto create_info = material->to_create_info();
  assets::shader_property_write(create_info.generic_params, property->type, property->slot, math::vector4{x, y, z, w});

  assets_module.update_material(material, create_info);

  return true;
}

// The generic texture slot of the material's texture property named @p reference, or nullopt.
static auto find_texture_slot(const assets::material_handle& material, const std::string& reference) -> std::optional<std::uint32_t> {
  const auto property = find_material_property(material, reference);

  if (!property || property->type != assets::shader_property_type::texture_value || property->slot >= assets::material_max_textures) {
    return std::nullopt;
  }

  return property->slot;
}

auto interop::material_set_property_texture(std::uint64_t material_uuid, managed::utf8_view reference, std::uint64_t texture_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  const auto slot = find_texture_slot(material, reference.str());

  if (!slot) {
    return false;
  }

  auto create_info = material->to_create_info();
  create_info.generic_textures[*slot] = assets_module.find_texture(math::uuid::from_value(texture_uuid));
  create_info.generic_texture_arrays[*slot] = assets::texture2d_array_handle{};

  assets_module.update_material(material, create_info);

  return true;
}

auto interop::material_set_property_texture_array(std::uint64_t material_uuid, managed::utf8_view reference, std::uint64_t array_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));

  const auto slot = find_texture_slot(material, reference.str());

  if (!slot) {
    return false;
  }

  auto create_info = material->to_create_info();
  create_info.generic_texture_arrays[*slot] = assets_module.find_texture2d_array(math::uuid::from_value(array_uuid));

  assets_module.update_material(material, create_info);

  return true;
}

auto interop::material_set_property_font(std::uint64_t material_uuid, managed::utf8_view reference, std::uint64_t font_uuid) -> managed::bool32 {
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto material = assets_module.load_material(math::uuid::from_value(material_uuid));
  auto font = assets_module.load_font(math::uuid::from_value(font_uuid));

  const auto slot = font.is_valid() ? find_texture_slot(material, reference.str()) : std::nullopt;

  if (!slot) {
    return false;
  }

  auto create_info = material->to_create_info();
  create_info.generic_textures[*slot] = font->atlas();
  create_info.generic_texture_arrays[*slot] = assets::texture2d_array_handle{};

  assets_module.update_material(material, create_info);

  return true;
}

auto interop::debug_draw_line(math::vector3* start, math::vector3* end, math::color* color) -> void {
  if (!start || !end || !color) {
    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& debug_draw = scenes_module.debug_draw();

  debug_draw.add_line(*start, *end, *color);
}

auto interop::debug_draw_wire_sphere(math::vector3* center, std::float_t radius, math::color* color) -> void {
  if (!center || !color) {
    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& debug_draw = scenes_module.debug_draw();

  debug_draw.add_wire_sphere(*center, radius, *color);
}

auto interop::debug_draw_wire_box(math::vector3* center, math::quaternion* rotation, math::vector3* half_extents, math::color* color) -> void {
  if (!center || !rotation || !half_extents || !color) {
    return;
  }

  const auto matrix = math::matrix4x4::translated(math::matrix4x4::identity, *center) * math::matrix_cast<math::matrix4x4>(*rotation);

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& debug_draw = scenes_module.debug_draw();

  debug_draw.add_wire_box(matrix, *half_extents, *color);
}

auto interop::debug_draw_wire_circle(math::vector3* center, math::vector3* normal, std::float_t radius, math::color* color) -> void {
  if (!center || !normal || !color) {
    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& debug_draw = scenes_module.debug_draw();

  debug_draw.add_wire_circle(*center, *normal, radius, *color);
}

auto interop::world_environment_get(std::uint64_t uuid, world_environment_data* out_value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !out_value || !node.has_component<scenes::world_environment>()) {
    utility::logger<"scripting">::error("WorldEnvironment: node {} has no world environment", uuid);
    return;
  }

  const auto& environment = node.get_component<scenes::world_environment>();
  const auto& fog = environment.fog;

  *out_value = world_environment_data{
    .background = static_cast<std::uint32_t>(environment.background),
    .background_color = environment.background_color,
    .sky_intensity = environment.sky.intensity,
    .ambient_source = static_cast<std::uint32_t>(environment.ambient_source),
    .ambient_color = environment.ambient_color,
    .ambient_intensity = environment.ambient_intensity,
    .reflection_source = static_cast<std::uint32_t>(environment.reflection_source),
    .fog_enabled = fog.enabled ? 1u : 0u,
    .fog_color = fog.color,
    .fog_density = fog.density,
    .fog_start = fog.start,
    .fog_height_falloff = fog.height_falloff,
    .fog_base_height = fog.base_height,
    .fog_max_opacity = fog.max_opacity,
    .fog_affects_sky = fog.affects_sky ? 1u : 0u,
    .sky_mode = static_cast<std::uint32_t>(environment.sky.mode)
  };
}

auto interop::world_environment_set(std::uint64_t uuid, const world_environment_data* value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !value || !node.has_component<scenes::world_environment>()) {
    utility::logger<"scripting">::error("WorldEnvironment: node {} has no world environment", uuid);
    return;
  }

  auto& environment = node.get_component<scenes::world_environment>();
  auto& fog = environment.fog;

  environment.background = value->background == 1u ? scenes::environment_background::color : scenes::environment_background::sky;
  environment.background_color = value->background_color;
  environment.sky.intensity = std::max(value->sky_intensity, 0.0f);
  environment.ambient_source = static_cast<scenes::environment_ambient_source>(std::min(value->ambient_source, 2u));
  environment.ambient_color = value->ambient_color;
  environment.ambient_intensity = std::max(value->ambient_intensity, 0.0f);
  environment.reflection_source = value->reflection_source == 1u ? scenes::environment_reflection_source::disabled : scenes::environment_reflection_source::sky;
  fog.enabled = value->fog_enabled != 0u;
  fog.color = value->fog_color;
  fog.density = std::max(value->fog_density, 0.0f);
  fog.start = value->fog_start;
  fog.height_falloff = std::max(value->fog_height_falloff, 0.0f);
  fog.base_height = value->fog_base_height;
  fog.max_opacity = std::clamp(value->fog_max_opacity, 0.0f, 1.0f);
  fog.affects_sky = value->fog_affects_sky != 0u;
  environment.sky.mode = value->sky_mode == 1u ? scenes::sky_mode::physical : scenes::sky_mode::panorama;
}

/**
 * @brief The world environment on the active scene's node @p uuid, logging an error when there is none.
 *
 * @param uuid The node.
 *
 * @return The component, or null.
 */
auto find_world_environment(std::uint64_t uuid) -> memory::observer_ptr<scenes::world_environment> {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !node.has_component<scenes::world_environment>()) {
    utility::logger<"scripting">::error("WorldEnvironment: node {} has no world environment", uuid);
    return memory::observer_ptr<scenes::world_environment>{};
  }

  return memory::make_observer(node.get_component<scenes::world_environment>());
}

auto interop::world_environment_get_atmosphere(std::uint64_t uuid, atmosphere_component_data* out_value) -> void {
  const auto environment = find_world_environment(uuid);

  if (!environment || !out_value) {
    return;
  }

  const auto& atmosphere = environment->sky.atmosphere;

  *out_value = atmosphere_component_data{
    .night_sky = atmosphere.night_sky.is_valid() ? atmosphere.night_sky->id().value() : 0u,
    .ground_color = atmosphere.ground_color,
    .mie_eccentricity = atmosphere.mie_eccentricity,
    .sun_disk_scale = atmosphere.sun_disk_scale,
    .energy_multiplier = atmosphere.energy_multiplier,
    .use_debanding = atmosphere.use_debanding ? 1u : 0u,
    .tint_sun = atmosphere.tint_sun ? 1u : 0u,
    .planet_radius = atmosphere.planet_radius,
    .atmosphere_height = atmosphere.atmosphere_height,
    .rayleigh_scattering = atmosphere.rayleigh_scattering,
    .rayleigh_scale_height = atmosphere.rayleigh_scale_height,
    .mie_scattering = atmosphere.mie_scattering,
    .mie_absorption = atmosphere.mie_absorption,
    .mie_scale_height = atmosphere.mie_scale_height,
    .ozone_absorption = atmosphere.ozone_absorption
  };
}

auto interop::world_environment_set_atmosphere(std::uint64_t uuid, const atmosphere_component_data* value) -> void {
  auto environment = find_world_environment(uuid);

  if (!environment || !value) {
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto& atmosphere = environment->sky.atmosphere;

  atmosphere.night_sky = value->night_sky != 0u ? assets_module.find_texture(math::uuid::from_value(value->night_sky)) : assets::texture2d_handle{};
  atmosphere.ground_color = value->ground_color;
  atmosphere.mie_eccentricity = value->mie_eccentricity;
  atmosphere.sun_disk_scale = value->sun_disk_scale;
  atmosphere.energy_multiplier = value->energy_multiplier;
  atmosphere.use_debanding = value->use_debanding != 0u;
  atmosphere.tint_sun = value->tint_sun != 0u;
  atmosphere.planet_radius = value->planet_radius;
  atmosphere.atmosphere_height = value->atmosphere_height;
  atmosphere.rayleigh_scattering = value->rayleigh_scattering;
  atmosphere.rayleigh_scale_height = value->rayleigh_scale_height;
  atmosphere.mie_scattering = value->mie_scattering;
  atmosphere.mie_absorption = value->mie_absorption;
  atmosphere.mie_scale_height = value->mie_scale_height;
  atmosphere.ozone_absorption = value->ozone_absorption;
}

auto interop::world_environment_get_volumetric_fog(std::uint64_t uuid, volumetric_fog_component_data* out_value) -> void {
  const auto environment = find_world_environment(uuid);

  if (!environment || !out_value) {
    return;
  }

  const auto& fog = environment->volumetric_fog;

  *out_value = volumetric_fog_component_data{
    .enabled = fog.enabled ? 1u : 0u,
    .density = fog.density,
    .albedo = fog.albedo,
    .emission = fog.emission,
    .emission_energy = fog.emission_energy,
    .anisotropy = fog.anisotropy,
    .length = fog.length,
    .detail_spread = fog.detail_spread,
    .ambient_inject = fog.ambient_inject,
    .sky_affect = fog.sky_affect,
    .temporal_reprojection_enabled = fog.temporal_reprojection_enabled ? 1u : 0u,
    .temporal_reprojection_amount = fog.temporal_reprojection_amount
  };
}

auto interop::world_environment_set_volumetric_fog(std::uint64_t uuid, const volumetric_fog_component_data* value) -> void {
  auto environment = find_world_environment(uuid);

  if (!environment || !value) {
    return;
  }

  auto& fog = environment->volumetric_fog;

  fog.enabled = value->enabled != 0u;
  fog.density = value->density;
  fog.albedo = value->albedo;
  fog.emission = value->emission;
  fog.emission_energy = value->emission_energy;
  fog.anisotropy = value->anisotropy;
  fog.length = value->length;
  fog.detail_spread = value->detail_spread;
  fog.ambient_inject = value->ambient_inject;
  fog.sky_affect = value->sky_affect;
  fog.temporal_reprojection_enabled = value->temporal_reprojection_enabled != 0u;
  fog.temporal_reprojection_amount = value->temporal_reprojection_amount;
}

auto interop::fog_volume_get(std::uint64_t uuid, fog_volume_component_data* out_value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !out_value || !node.has_component<scenes::fog_volume>()) {
    utility::logger<"scripting">::error("FogVolume: node {} has no fog volume", uuid);
    return;
  }

  const auto& volume = node.get_component<scenes::fog_volume>();

  *out_value = fog_volume_component_data{
    .shape = static_cast<std::uint32_t>(volume.shape),
    .size = volume.size,
    .density = volume.density,
    .albedo = volume.albedo,
    .emission = volume.emission,
    .height_falloff = volume.height_falloff,
    .edge_fade = volume.edge_fade
  };
}

auto interop::spot_light_get(std::uint64_t uuid, spot_light_component_data* out_value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !out_value || !node.has_component<scenes::spot_light>()) {
    utility::logger<"scripting">::error("SpotLight: node {} has no spot light", uuid);
    return;
  }

  const auto& light = node.get_component<scenes::spot_light>();

  *out_value = spot_light_component_data{
    .color = light.color,
    .intensity = light.intensity,
    .range = light.range,
    .inner_angle = light.inner_angle,
    .outer_angle = light.outer_angle,
    .casts_shadows = light.casts_shadows ? 1u : 0u
  };
}

auto interop::spot_light_set(std::uint64_t uuid, const spot_light_component_data* value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !value || !node.has_component<scenes::spot_light>()) {
    utility::logger<"scripting">::error("SpotLight: node {} has no spot light", uuid);
    return;
  }

  auto& light = node.get_component<scenes::spot_light>();

  light.color = value->color;
  light.intensity = std::max(value->intensity, 0.0f);
  light.range = std::max(value->range, 0.0f);
  light.inner_angle = std::max(value->inner_angle, 0.0f);
  light.outer_angle = std::max(value->outer_angle, light.inner_angle);
  light.casts_shadows = value->casts_shadows != 0u;
}

auto interop::point_light_get(std::uint64_t uuid, point_light_component_data* out_value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !out_value || !node.has_component<scenes::point_light>()) {
    utility::logger<"scripting">::error("PointLight: node {} has no point light", uuid);
    return;
  }

  const auto& light = node.get_component<scenes::point_light>();

  *out_value = point_light_component_data{
    .color = light.color,
    .intensity = light.intensity,
    .range = light.range,
    .casts_shadows = light.casts_shadows ? 1u : 0u
  };
}

auto interop::point_light_set(std::uint64_t uuid, const point_light_component_data* value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !value || !node.has_component<scenes::point_light>()) {
    utility::logger<"scripting">::error("PointLight: node {} has no point light", uuid);
    return;
  }

  auto& light = node.get_component<scenes::point_light>();

  light.color = value->color;
  light.intensity = std::max(value->intensity, 0.0f);
  light.range = std::max(value->range, 0.0f);
  light.casts_shadows = value->casts_shadows != 0u;
}

auto interop::fog_volume_set(std::uint64_t uuid, const fog_volume_component_data* value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !value || !node.has_component<scenes::fog_volume>()) {
    utility::logger<"scripting">::error("FogVolume: node {} has no fog volume", uuid);
    return;
  }

  auto& volume = node.get_component<scenes::fog_volume>();

  volume.shape = static_cast<scenes::fog_volume_shape>(std::min(value->shape, static_cast<std::uint32_t>(scenes::fog_volume_shape::world)));
  volume.size = value->size;
  volume.density = value->density;
  volume.albedo = value->albedo;
  volume.emission = value->emission;
  volume.height_falloff = value->height_falloff;
  volume.edge_fade = value->edge_fade;
}

auto interop::camera_get_environment(std::uint64_t uuid) -> std::uint64_t {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !node.has_component<scenes::camera>()) {
    utility::logger<"scripting">::error("Camera: node {} has no camera", uuid);
    return 0u;
  }

  return node.get_component<scenes::camera>().environment.value();
}

auto interop::camera_set_environment(std::uint64_t uuid, std::uint64_t environment) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !node.has_component<scenes::camera>()) {
    utility::logger<"scripting">::error("Camera: node {} has no camera", uuid);
    return;
  }

  node.get_component<scenes::camera>().environment = math::uuid::from_value(environment);
}

auto interop::decal_get(std::uint64_t uuid, decal_component_data* out_value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !out_value || !node.has_component<scenes::decal>()) {
    utility::logger<"scripting">::error("Decal: node {} has no decal", uuid);
    return;
  }

  const auto& decal = node.get_component<scenes::decal>();

  *out_value = decal_component_data{
    .albedo = decal.albedo.is_valid() ? decal.albedo->id().value() : 0u,
    .normal = decal.normal.is_valid() ? decal.normal->id().value() : 0u,
    .color = decal.color,
    .opacity = decal.opacity,
    .normal_strength = decal.normal_strength,
    .angle_fade_start = decal.angle_fade_start,
    .angle_fade_end = decal.angle_fade_end,
    .edge_fade = decal.edge_fade,
    .sort_order = decal.sort_order
  };
}

auto interop::decal_set(std::uint64_t uuid, const decal_component_data* value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !value || !node.has_component<scenes::decal>()) {
    utility::logger<"scripting">::error("Decal: node {} has no decal", uuid);
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();
  auto& decal = node.get_component<scenes::decal>();

  decal.albedo = value->albedo != 0u ? assets_module.find_texture(math::uuid::from_value(value->albedo)) : assets::texture2d_handle{};
  decal.normal = value->normal != 0u ? assets_module.find_texture(math::uuid::from_value(value->normal)) : assets::texture2d_handle{};
  decal.color = value->color;
  decal.opacity = std::clamp(value->opacity, 0.0f, 1.0f);
  decal.normal_strength = std::max(value->normal_strength, 0.0f);
  decal.angle_fade_start = value->angle_fade_start;
  decal.angle_fade_end = value->angle_fade_end;
  decal.edge_fade = std::clamp(value->edge_fade, 0.0f, 1.0f);
  decal.sort_order = value->sort_order;
}

auto interop::reflection_probe_get(std::uint64_t uuid, reflection_probe_component_data* out_value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !out_value || !node.has_component<scenes::reflection_probe>()) {
    utility::logger<"scripting">::error("ReflectionProbe: node {} has no reflection_probe", uuid);
    return;
  }

  const auto& probe = node.get_component<scenes::reflection_probe>();

  *out_value = reflection_probe_component_data{
    .box_extents = probe.box_extents,
    .blend_distance = probe.blend_distance,
    .intensity = probe.intensity,
    .importance = probe.importance,
    .box_projection = probe.box_projection ? 1u : 0u
  };
}

auto interop::reflection_probe_set(std::uint64_t uuid, const reflection_probe_component_data* value) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid() || !value || !node.has_component<scenes::reflection_probe>()) {
    utility::logger<"scripting">::error("ReflectionProbe: node {} has no reflection_probe", uuid);
    return;
  }

  auto& probe = node.get_component<scenes::reflection_probe>();

  probe.box_extents = math::vector3{std::max(value->box_extents.x(), 0.001f), std::max(value->box_extents.y(), 0.001f), std::max(value->box_extents.z(), 0.001f)};
  probe.blend_distance = std::max(value->blend_distance, 0.0f);
  probe.intensity = std::max(value->intensity, 0.0f);
  probe.importance = value->importance;
  probe.box_projection = value->box_projection != 0u;
}

auto interop::mesh_renderer_get_lod_bias(std::uint64_t uuid) -> std::float_t {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  const auto node = scene.find(math::uuid::from_value(uuid));
  const auto renderer = node.is_valid() ? node.try_get_component<scenes::mesh_renderer>() : nullptr;

  return renderer != nullptr ? renderer->lod_bias : 1.0f;
}

auto interop::mesh_renderer_set_lod_bias(std::uint64_t uuid, std::float_t bias) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (auto renderer = node.is_valid() ? node.try_get_component<scenes::mesh_renderer>() : nullptr) {
    renderer->lod_bias = std::max(bias, 0.01f);
  }
}

auto interop::mesh_renderer_set_material_overlay(std::uint64_t uuid, std::uint64_t material_uuid) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (auto renderer = node.is_valid() ? node.try_get_component<scenes::mesh_renderer>() : nullptr) {
    renderer->material_overlay = material_uuid != 0u ? core::engine::get_module<assets::assets_module>().load_material(math::uuid::from_value(material_uuid)) : assets::material_handle{};
  }
}

auto interop::instanced_mesh_renderer_get_lod_bias(std::uint64_t uuid) -> std::float_t {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  const auto node = scene.find(math::uuid::from_value(uuid));
  const auto renderer = node.is_valid() ? node.try_get_component<scenes::instanced_mesh_renderer>() : nullptr;

  return renderer != nullptr ? renderer->lod_bias : 1.0f;
}

auto interop::instanced_mesh_renderer_set_lod_bias(std::uint64_t uuid, std::float_t bias) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (auto renderer = node.is_valid() ? node.try_get_component<scenes::instanced_mesh_renderer>() : nullptr) {
    renderer->lod_bias = std::max(bias, 0.01f);
  }
}

} // namespace sbx::scripting
