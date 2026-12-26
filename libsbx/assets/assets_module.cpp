// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/assets_module.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/math/angle.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/assets/primitive_meshes.hpp>
#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::assets {

assets_module::assets_module()
: _residency{_manifest, _ibl} { }

auto assets_module::import(const std::filesystem::path& path) -> math::uuid {
  return _manifest.import(path);
}

auto assets_module::import_directory(const std::filesystem::path& root) -> void {
  _manifest.import_directory(root);
}

auto assets_module::assets_of(asset_type type) const -> std::vector<std::pair<math::uuid, std::filesystem::path>> {
  return _manifest.entries_of(type);
}

auto assets_module::import_settings_of(const math::uuid& id) -> import_settings {
  return _manifest.import_settings_of(id);
}

auto assets_module::set_import_settings(const math::uuid& id, const import_settings& settings) -> void {
  auto merged = settings;

  // Events only change through set_clip_events.
  if (auto* mesh = std::get_if<mesh_import_options>(&merged)) {
    const auto current = _manifest.import_settings_of(id);

    if (const auto* existing = std::get_if<mesh_import_options>(&current)) {
      mesh->clip_events = existing->clip_events;
    }
  }

  _manifest.set_import_settings(id, merged);
}

auto assets_module::set_clip_events(const math::uuid& mesh_id, std::vector<animation_clip_events> events) -> void {
  auto settings = _manifest.import_settings_of(mesh_id);
  auto* mesh = std::get_if<mesh_import_options>(&settings);

  if (mesh == nullptr) {
    utility::logger<"assets">::warn("set_clip_events: {} is not a mesh", mesh_id);
    return;
  }

  // Clips without events aren't worth a .meta entry.
  std::erase_if(events, [](const animation_clip_events& clip) { return clip.events.empty(); });

  mesh->clip_events = std::move(events);

  _manifest.set_import_settings(mesh_id, settings);
  _residency.reapply_clip_events(mesh_id);
}

auto assets_module::reimport(const math::uuid& id) -> void {
  const auto source = _manifest.path_of(id);

  switch (asset_type_of(source)) {
    case asset_type::prefab: {
      if (auto entry = _prefabs.find(id); entry != _prefabs.end()) {
        try {
          const auto root = YAML::LoadFile(source.string());
          update_prefab(entry->second, root["snapshot"]);
        } catch (const YAML::Exception& exception) {
          utility::logger<"assets">::warn("Failed to reimport prefab '{}': {}", source.generic_string(), exception.what());
        }
      }

      break;
    }
    case asset_type::scene: {
      if (auto entry = _scenes.find(id); entry != _scenes.end()) {
        try {
          update_scene(entry->second, YAML::LoadFile(source.string()));
        } catch (const YAML::Exception& exception) {
          utility::logger<"assets">::warn("Failed to reimport scene '{}': {}", source.generic_string(), exception.what());
        }
      }

      break;
    }
    case asset_type::mesh: {
      _residency.reimport(id);

      // Settings such as flatten or the import rotation change which parts exist and where they sit.
      sync_model_prefab(id);

      break;
    }
    default: {
      _residency.reimport(id);
      break;
    }
  }
}

auto assets_module::find(const std::filesystem::path& path) const -> math::uuid {
  return _manifest.find(path);
}

auto assets_module::forget(const math::uuid& id) -> void {
  _manifest.forget(id);
}

auto assets_module::move_asset(const std::filesystem::path& old_path, const std::filesystem::path& new_path) -> bool {
  auto moved = std::vector<std::pair<std::filesystem::path, std::filesystem::path>>{};

  if (!_manifest.move(old_path, new_path, moved)) {
    return false;
  }

  for (const auto& [old_relative, new_relative] : moved) {
    // Materials reference only textures by path.
    if (asset_type_of(old_relative) == asset_type::texture) {
      _fixup_material_texture_references(old_relative, new_relative);
    }
  }

  return true;
}

auto assets_module::delete_asset(const std::filesystem::path& path) -> void {
  _manifest.remove(path);
}

auto assets_module::_fixup_material_texture_references(const std::filesystem::path& old_relative, const std::filesystem::path& new_relative) -> void {
  const auto& project = core::engine::project();
  const auto assets_directory = project.assets_directory();

  if (!std::filesystem::exists(assets_directory)) {
    return;
  }

  const auto old_slot = old_relative.generic_string();
  const auto new_slot = new_relative.generic_string();

  static constexpr auto texture_slot_keys = std::array{"albedo", "normal", "metallic_roughness", "occlusion", "emissive"};

  for (const auto& entry : std::filesystem::recursive_directory_iterator{assets_directory}) {
    if (!entry.is_regular_file() || entry.path().extension() != ".material") {
      continue;
    }

    auto node = YAML::Node{};

    try {
      node = YAML::LoadFile(entry.path().string());
    } catch (const std::exception&) {
      continue; // unreadable: leave it alone
    }

    auto changed = false;

    for (const auto* key : texture_slot_keys) {
      const auto slot = node[key];

      if (slot && slot.IsScalar() && slot.as<std::string>() == old_slot) {
        node[key] = new_slot;
        changed = true;
      }
    }

    if (changed) {
      auto out = std::ofstream{entry.path()};
      out << node;
    }
  }
}

auto assets_module::load_texture(const math::uuid& id, graphics::format format) -> texture2d_handle {
  return _residency.load_texture(id, format);
}

auto assets_module::load_texture(const std::filesystem::path& path, graphics::format format) -> texture2d_handle {
  return _residency.load_texture(path, format);
}

auto assets_module::create_storage_image(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle {
  return _residency.create_storage_image(width, height, format);
}

auto assets_module::create_render_texture(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle {
  return _residency.create_render_texture(width, height, format);
}

auto assets_module::resize_render_texture(const texture2d_handle& texture, std::uint32_t width, std::uint32_t height, graphics::format format) -> void {
  _residency.resize_render_texture(texture, width, height, format);
}

auto assets_module::image_handle_for(const texture2d_handle& texture) const -> graphics::image_handle {
  return _residency.image_handle_for(texture);
}

auto assets_module::find_texture(const math::uuid& id) const -> texture2d_handle {
  return _residency.find_texture(id);
}

auto assets_module::release_texture(const texture2d_handle& texture) -> void {
  _residency.release_texture(texture);
}

auto assets_module::load_font(const math::uuid& id) -> font_handle {
  return _residency.load_font(id);
}

auto assets_module::load_font(const std::filesystem::path& path) -> font_handle {
  return _residency.load_font(path);
}

auto assets_module::load_audio_clip(const math::uuid& id) -> audio_clip_handle {
  return _residency.load_audio_clip(id);
}

auto assets_module::load_audio_clip(const std::filesystem::path& path) -> audio_clip_handle {
  return _residency.load_audio_clip(path);
}

auto assets_module::load_mesh(const math::uuid& id) -> mesh_handle {
  return _residency.load_mesh(id);
}

auto assets_module::load_mesh(const std::filesystem::path& path) -> mesh_handle {
  return _residency.load_mesh(path);
}

auto assets_module::create_mesh(std::vector<vertex> vertices, std::vector<std::uint32_t> indices, std::vector<mesh::submesh> submeshes, const math::volume& bounds) -> mesh_handle {
  return _residency.create_mesh(std::move(vertices), std::move(indices), std::move(submeshes), bounds);
}

auto assets_module::create_dynamic_mesh(std::span<const vertex> vertices, std::span<const std::uint32_t> indices, std::vector<mesh::submesh> submeshes, const math::volume& bounds) -> mesh_handle {
  return _residency.create_dynamic_mesh(vertices, indices, std::move(submeshes), bounds);
}

auto assets_module::release_mesh(const mesh_handle& mesh) -> void {
  _residency.release_mesh(mesh);
}

template<typename Settings>
auto settings_or_default(const import_settings& settings) -> Settings {
  const auto* typed = std::get_if<Settings>(&settings);

  return typed != nullptr ? *typed : Settings{};
}

auto assets_module::cook(const math::uuid& id) -> bool {
  _manifest.ensure_loaded();

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    return false;
  }

  const auto settings = _manifest.import_settings_of(id);

  // Each resolve_* also reads the blob back; that's wasted work here, but it keeps one cook path for the loader and the build.
  const auto resolve = [&](std::string_view extension, std::uint32_t version, auto&& cook_with) -> bool {
    const auto cooked = _manifest.cooked_path(id, extension);

    auto did_cook = false;
    const auto succeeded = std::invoke(cook_with, cooked, _manifest.is_cooked_stale(id, source, cooked, version), did_cook);

    if (did_cook) {
      _manifest.record_cook(id, version, source);
    }

    return succeeded;
  };

  switch (asset_type_of(source)) {
    case asset_type::texture: {
      return resolve(".sbxtex", texture_cook_version, [&](const auto& cooked, bool needs_cook, bool& did_cook) {
        return asset_cooker::resolve_texture(source, cooked, settings_or_default<texture_import_settings>(settings), needs_cook, did_cook).has_value();
      });
    }
    case asset_type::mesh: {
      // Its geometry is read into the model it is a level of, so there is nothing of its own to pack.
      if (asset_cooker::is_lod_source(source, settings_or_default<mesh_import_options>(settings))) {
        return true;
      }

      if (asset_cooker::is_animation_library(source, settings_or_default<mesh_import_options>(settings))) {
        return _cook_animation_library(id, source);
      }

      if (!resolve(".sbxmsh", mesh_cooker_version, [&](const auto& cooked, bool needs_cook, bool& did_cook) {
        return asset_cooker::resolve_mesh(source, id, cooked, settings_or_default<mesh_import_options>(settings), needs_cook, did_cook).has_value();
      })) {
        return false;
      }

      // A model's part meshes are cooked together and judged stale by their own record, which only exists once the model was synced.
      const auto parts = asset_cooker::derive_model_parts_uuid(id);

      if (_manifest.parent_of(parts) == math::uuid::nil()) {
        return true;
      }

      const auto marker = _manifest.cooked_path(parts, ".sbxprt");

      if (!_manifest.is_cooked_stale(parts, source, marker, mesh_cooker_version)) {
        return true;
      }

      if (!asset_cooker::cook_model_parts(source, id, settings_or_default<mesh_import_options>(settings))) {
        return false;
      }

      _manifest.record_cook(parts, mesh_cooker_version, source);

      return true;
    }
    case asset_type::font: {
      return resolve(".sbxfnt", font_cook_version, [&](const auto& cooked, bool needs_cook, bool& did_cook) {
        return asset_cooker::resolve_font(source, cooked, settings_or_default<font_import_settings>(settings), needs_cook, did_cook).has_value();
      });
    }
    case asset_type::audio_clip: {
      return resolve(".sbxaud", audio_clip_cook_version, [&](const auto& cooked, bool needs_cook, bool& did_cook) {
        return asset_cooker::resolve_audio_clip(source, cooked, settings_or_default<audio_clip_import_settings>(settings), needs_cook, did_cook).has_value();
      });
    }
    case asset_type::environment_map: {
      return resolve(".sbxenv", environment_cook_version, [&](const auto& cooked, bool needs_cook, bool& did_cook) {
        return asset_cooker::resolve_environment(source, cooked, needs_cook, did_cook).has_value();
      });
    }
    default: {
      return true;
    }
  }
}

auto assets_module::resolve_mesh_collision_data(const math::uuid& id) -> std::optional<cooked_mesh_data> {
  // Built-in primitives have no source file in the manifest, only their generated cooked blob.
  if (const auto kind = primitive_mesh_kind_of(id); kind.has_value()) {
    ensure_primitive_mesh_cooked(*kind);

    auto did_cook = false;

    return asset_cooker::resolve_mesh(std::filesystem::path{}, id, asset_cooker::cooked_path(id, ".sbxmsh"), mesh_import_options{}, false, did_cook);
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    return std::nullopt;
  }

  const auto cooked = _manifest.cooked_path(id, ".sbxmsh");

  // A part mesh is cooked with its model's other parts and judged stale by their record, never by its own.
  const auto model = _manifest.parent_of(id);
  const auto record_id = model != math::uuid::nil() ? asset_cooker::derive_model_parts_uuid(model) : id;

  const auto needs_cook = model != math::uuid::nil()
    ? _manifest.is_cooked_stale(record_id, source, _manifest.cooked_path(record_id, ".sbxprt"), mesh_cooker_version) || (!core::engine::is_packaged() && !std::filesystem::exists(cooked))
    : _manifest.is_cooked_stale(id, source, cooked, mesh_cooker_version);

  auto did_cook = false;
  // The .meta's settings, not defaults: a cook here overwrites the same blob the renderer loads.
  const auto settings = _manifest.import_settings_of(id);
  const auto* options = std::get_if<mesh_import_options>(&settings);

  auto data = asset_cooker::resolve_mesh(source, id, cooked, options != nullptr ? *options : mesh_import_options{}, needs_cook, did_cook, model);

  if (did_cook) {
    _manifest.record_cook(record_id, mesh_cooker_version, source);
  }

  return data;
}

auto assets_module::load_material(const math::uuid& id) -> material_handle {
  return _residency.load_material(id);
}

auto assets_module::load_material(const std::filesystem::path& path) -> material_handle {
  return _residency.load_material(path);
}

auto assets_module::create_material(const material::create_info& create_info) -> material_handle {
  return _residency.create_material(create_info);
}

auto assets_module::update_material(material_handle& material, const material::create_info& create_info) -> void {
  _residency.update_material(material, create_info);
}

auto assets_module::duplicate_material(const material_handle& source) -> material_handle {
  return _residency.duplicate_material(source);
}

auto assets_module::release_material(const material_handle& material) -> void {
  _residency.release_material(material);
}

auto assets_module::impostor_material(const mesh_handle& mesh, const texture2d_handle& color, const texture2d_handle& normal) -> material_handle {
  return _residency.impostor_material(mesh, color, normal);
}

auto assets_module::save_material(material_handle& material, const std::filesystem::path& path) -> math::uuid {
  const auto id = _residency.save_material(material, path);
  _note_own_write(path);

  return id;
}

auto assets_module::load_environment_map(const math::uuid& id) -> environment_map_handle {
  return _residency.load_environment_map(id);
}

auto assets_module::load_environment_map(const std::filesystem::path& path) -> environment_map_handle {
  return _residency.load_environment_map(path);
}

auto assets_module::load_particle_effect(const math::uuid& id) -> particle_effect_handle {
  return _residency.load_particle_effect(id);
}

auto assets_module::load_particle_effect(const std::filesystem::path& path) -> particle_effect_handle {
  return _residency.load_particle_effect(path);
}

auto assets_module::create_particle_effect(const particle_effect::create_info& create_info) -> particle_effect_handle {
  return _residency.create_particle_effect(create_info);
}

auto assets_module::update_particle_effect(particle_effect_handle& effect, const particle_effect::create_info& create_info) -> void {
  _residency.update_particle_effect(effect, create_info);
}

auto assets_module::save_particle_effect(particle_effect_handle& effect, const std::filesystem::path& path) -> math::uuid {
  const auto id = _residency.save_particle_effect(effect, path);
  _note_own_write(path);

  return id;
}

auto assets_module::is_animation_library(const math::uuid& id) -> bool {
  _manifest.ensure_loaded();

  const auto source = _manifest.path_of(id);

  // A packaged build has no sources to look into, but it carries the record a library's cook left.
  if (core::engine::is_packaged()) {
    return filesystem::file_exists(asset_cooker::library_record_path(id));
  }

  if (source.empty() || asset_type_of(source) != asset_type::mesh) {
    return false;
  }

  const auto options = settings_or_default<mesh_import_options>(_manifest.import_settings_of(id));

  // What a cook left behind says what the file is, which saves parsing every mesh when the picker lists them.
  if (options.role == model_role::automatic) {
    if (std::filesystem::exists(asset_cooker::library_record_path(id))) {
      return true;
    }

    if (std::filesystem::exists(_manifest.cooked_path(id, ".sbxmsh"))) {
      return false;
    }
  }

  return asset_cooker::is_animation_library(source, options);
}

auto assets_module::load_animation_library(const math::uuid& library) -> animation_library {
  _manifest.ensure_loaded();

  const auto source = _manifest.path_of(library);

  if (source.empty() || !is_animation_library(library) || !_cook_animation_library(library, source)) {
    return animation_library{};
  }

  return animation_library{_residency.load_model_clips(library), _residency.load_skeleton(asset_cooker::derive_skeleton_uuid(library))};
}

auto assets_module::_cook_animation_library(const math::uuid& id, const std::filesystem::path& source) -> bool {
  if (!_manifest.is_cooked_stale(id, source, asset_cooker::library_record_path(id), mesh_cooker_version)) {
    return true;
  }

  if (!asset_cooker::cook_animation_library(source, id, settings_or_default<mesh_import_options>(_manifest.import_settings_of(id)))) {
    return false;
  }

  _manifest.record_cook(id, mesh_cooker_version, source);

  return true;
}

auto assets_module::model_clips_of(const math::uuid& model) const -> std::vector<model_clip> {
  return asset_cooker::resolve_model_clips(model);
}

auto assets_module::load_model_clips(const math::uuid& model) -> std::vector<animation_clip_handle> {
  return _residency.load_model_clips(model);
}

auto assets_module::load_animation_graph(const math::uuid& id) -> animation_graph_handle {
  return _residency.load_animation_graph(id);
}

auto assets_module::load_animation_graph(const std::filesystem::path& path) -> animation_graph_handle {
  return _residency.load_animation_graph(path);
}

auto assets_module::create_animation_graph(const animation_graph::create_info& create_info) -> animation_graph_handle {
  return _residency.create_animation_graph(create_info);
}

auto assets_module::update_animation_graph(animation_graph_handle& graph, const animation_graph::create_info& create_info) -> void {
  _residency.update_animation_graph(graph, create_info);
}

auto assets_module::save_animation_graph(animation_graph_handle& graph, const std::filesystem::path& path) -> math::uuid {
  const auto id = _residency.save_animation_graph(graph, path);
  _note_own_write(path);

  return id;
}

auto assets_module::load_shader(const math::uuid& id, bool wait) -> shader_handle {
  return _residency.load_shader(id, wait);
}

auto assets_module::load_shader(const std::filesystem::path& path, bool wait) -> shader_handle {
  return _residency.load_shader(path, wait);
}

auto assets_module::load_shader_graph(const math::uuid& id) -> shader_graph_handle {
  return _residency.load_shader_graph(id);
}

auto assets_module::load_shader_graph(const std::filesystem::path& path) -> shader_graph_handle {
  return _residency.load_shader_graph(path);
}

auto assets_module::create_shader_graph(const shader_graph::create_info& create_info) -> shader_graph_handle {
  return _residency.create_shader_graph(create_info);
}

auto assets_module::update_shader_graph(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void {
  _residency.update_shader_graph(graph, create_info);
}

auto assets_module::update_shader_graph_data(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void {
  _residency.update_shader_graph_data(graph, create_info);
}

auto assets_module::update_shader_graph_node_position(shader_graph_handle& graph, std::uint32_t node_id, math::vector2 position) -> void {
  _residency.update_shader_graph_node_position(graph, node_id, position);
}

auto assets_module::save_shader_graph(shader_graph_handle& graph, const std::filesystem::path& path) -> math::uuid {
  const auto id = _residency.save_shader_graph(graph, path);
  _note_own_write(path);

  return id;
}

auto assets_module::is_own_write(const std::filesystem::path& path, std::filesystem::file_time_type write_time) const -> bool {
  const auto entry = _own_writes.find(path.lexically_normal().generic_string());

  return entry != _own_writes.end() && entry->second == write_time;
}

auto assets_module::_note_own_write(const std::filesystem::path& path) -> void {
  const auto absolute = (core::engine::project().assets_directory() / path).lexically_normal();

  auto error = std::error_code{};
  const auto write_time = std::filesystem::last_write_time(absolute, error);

  if (!error) {
    _own_writes[absolute.generic_string()] = write_time;
  }
}

auto assets_module::drain_loader_results() -> void {
  _residency.drain_loader_results();
}

auto assets_module::process_uploads(std::uint64_t frame_index) -> void {
  _residency.process_uploads(frame_index);
}

auto assets_module::is_resident(const texture2d_handle& texture) const -> bool {
  return _residency.is_resident(texture);
}

auto assets_module::is_resident(const mesh_handle& mesh) const -> bool {
  return _residency.is_resident(mesh);
}

auto assets_module::is_resident(const material_handle& material) const -> bool {
  return _residency.is_resident(material);
}

auto assets_module::is_resident(const environment_map_handle& environment) const -> bool {
  return _residency.is_resident(environment);
}

auto assets_module::is_resident(const font_handle& font) const -> bool {
  return _residency.is_resident(font);
}

auto assets_module::is_resident(const texture2d_array_handle& array) const -> bool {
  return _residency.is_resident(array);
}

auto assets_module::create_texture2d_array(std::span<const texture2d_handle> layers, const math::vector2u& size) -> texture2d_array_handle {
  return _residency.create_texture2d_array(layers, size);
}

auto assets_module::find_texture2d_array(const math::uuid& id) const -> texture2d_array_handle {
  return _residency.find_texture2d_array(id);
}

auto assets_module::release_texture2d_array(const texture2d_array_handle& array) -> void {
  _residency.release_texture2d_array(array);
}

auto assets_module::path_of(const math::uuid& id) const -> std::filesystem::path {
  return _manifest.path_of(id);
}

// The uuid a generated prefab's Nth node gets: stable per (model, index), so instances of the prefab keep matching their nodes when it is regenerated.
auto generated_node_id(const math::uuid& model, std::size_t index) -> math::uuid {
  auto x = model.value() ^ (0xe7037ed1a0b428dbull * (static_cast<std::uint64_t>(index) + 1ull));
  x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull;
  x ^= x >> 27; x *= 0x94d049bb133111ebull;
  x ^= x >> 31;

  return math::uuid::from_value(x == 0ull ? 1ull : x);
}

// Part of the name of a model's parts-group id; a model synced under an older value is synced again, so a change to what sync writes reaches existing projects.
inline constexpr auto model_sync_version = std::string_view{"3"};

/**
 * @brief The record a synced model is stored under: the sync version and the write time of the model file.
 *
 * A model replaced while the editor was closed has a newer write time than its record, so the next start syncs its prefab again.
 *
 * @param source The model file.
 *
 * @return The sync version followed by the write time, or the sync version alone when the write time cannot be read.
 */
auto model_sync_key(const std::filesystem::path& source) -> std::string {
  auto error = std::error_code{};
  const auto written = std::filesystem::last_write_time(source, error);

  if (error) {
    return std::string{model_sync_version};
  }

  return std::string{model_sync_version} + "@" + std::to_string(written.time_since_epoch().count());
}

auto is_gltf_file(const std::filesystem::path& path) -> bool {
  auto extension = path.extension().string();

  std::ranges::transform(extension, extension.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });

  return extension == ".glb" || extension == ".gltf";
}

// The model a prefab file was generated from, or nil for a hand-made or unreadable one.
auto generated_prefab_source(const std::filesystem::path& path) -> math::uuid {
  try {
    const auto node = YAML::LoadFile(path.string());

    if (const auto from = node["generated_from"]) {
      return from.as<math::uuid>();
    }
  } catch (const std::exception&) {
    // Not readable as a prefab: not ours either.
  }

  return math::uuid::nil();
}

auto assets_module::sync_model_prefab(const math::uuid& model) -> math::uuid {
  if (core::engine::is_packaged()) {
    return math::uuid::nil();
  }

  const auto source = _manifest.path_of(model);

  if (source.empty() || !is_gltf_file(source)) {
    return math::uuid::nil();
  }

  const auto settings = _manifest.import_settings_of(model);
  const auto* options = std::get_if<mesh_import_options>(&settings);

  if (options == nullptr) {
    return math::uuid::nil();
  }

  // Registered even for a model that turns out to be one mesh: that is what records it as synced.
  _manifest.register_derived(asset_cooker::derive_model_parts_uuid(model), model, model_sync_key(source));

  // A coarser level of another model has no prefab of its own.
  if (asset_cooker::is_lod_source(source, *options)) {
    return math::uuid::nil();
  }

  auto prefab_path = source;
  prefab_path.replace_extension(".prefab");

  const auto existing = std::filesystem::exists(prefab_path) ? generated_prefab_source(prefab_path) : math::uuid::nil();
  const auto hierarchy = asset_cooker::describe_model_hierarchy(source, model, *options);

  if (!hierarchy.has_value()) {
    if (existing == model) {
      if (const auto id = _manifest.find(prefab_path); id != math::uuid::nil()) {
        _prefabs.erase(id);
      }

      _manifest.remove(prefab_path);
    }

    return math::uuid::nil();
  }

  if (std::filesystem::exists(prefab_path) && existing != model) {
    utility::logger<"assets">::warn("Not generating a prefab for '{}': '{}' already exists and was not generated from it", source.generic_string(), prefab_path.generic_string());
    return math::uuid::nil();
  }

  const auto name = source.stem().string();

  // One mesh asset per distinct part; keys must be unique within the document, and nodes sharing a part share its key.
  auto keys = std::unordered_map<math::uuid, std::string>{};
  auto used_keys = std::unordered_set<std::string>{};
  auto static_meshes = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& node : hierarchy->nodes) {
    if (node.mesh == math::uuid::nil() || keys.contains(node.mesh)) {
      continue;
    }

    _manifest.register_derived(node.mesh, model, node.mesh_name);

    auto key = node.mesh_name;

    for (auto suffix = std::size_t{2u}; used_keys.contains(key); ++suffix) {
      key = fmt::format("{} {}", node.mesh_name, suffix);
    }

    used_keys.insert(key);
    keys.emplace(node.mesh, key);

    auto entry = YAML::Node{};
    entry["key"] = key;
    entry["name"] = key;
    entry["uuid"] = node.mesh;
    static_meshes.push_back(entry);
  }

  const auto make_transform = [](const math::vector3& position, const math::quaternion& rotation, const math::vector3& scale) {
    auto transform = YAML::Node{};
    transform["type"] = "transform";
    transform["position"] = position;
    transform["rotation"] = rotation;
    transform["scale"] = scale;

    return transform;
  };

  auto nodes = YAML::Node{YAML::NodeType::Sequence};
  auto animation_graphs = YAML::Node{YAML::NodeType::Sequence};

  // The import's rotation turns the whole model, so it sits on a root node every glTF root hangs from.
  const auto root_id = generated_node_id(model, 0u);

  {
    auto root = YAML::Node{};
    root["tag"] = name;
    root["id"] = root_id;

    auto components = YAML::Node{YAML::NodeType::Sequence};
    components.push_back(make_transform(math::vector3::zero, math::quaternion{math::vector3::up, math::angle{math::degree{options->rotation_y}}}, math::vector3{1.0f, 1.0f, 1.0f}));

    // Clips that animate the model's nodes are played by an animator on the root, which finds the nodes through their member ids.
    if (!hierarchy->clips.empty()) {
      auto animator = YAML::Node{};
      animator["type"] = "animator";
      animator["clip_model"] = model;

      if (options->animation_graph != math::uuid::nil()) {
        const auto graph_path = _manifest.path_of(options->animation_graph);

        if (graph_path.empty()) {
          utility::logger<"assets">::warn("The animation graph of '{}' is not in the project", source.generic_string());
        } else {
          const auto graph_key = graph_path.stem().string();

          auto graph_entry = YAML::Node{};
          graph_entry["key"] = graph_key;
          graph_entry["name"] = graph_key;
          graph_entry["uuid"] = options->animation_graph;
          animation_graphs.push_back(graph_entry);

          animator["graph"] = graph_key;
        }
      }

      components.push_back(animator);
    }

    root["components"] = components;

    nodes.push_back(root);
  }

  for (auto index = std::size_t{0u}; index < hierarchy->nodes.size(); ++index) {
    const auto& node = hierarchy->nodes[index];

    auto entry = YAML::Node{};
    entry["tag"] = node.name;
    entry["id"] = generated_node_id(model, index + 1u);
    entry["parent"] = node.parent < 0 ? root_id : generated_node_id(model, static_cast<std::size_t>(node.parent) + 1u);

    auto components = YAML::Node{YAML::NodeType::Sequence};
    components.push_back(make_transform(node.translation, node.rotation, node.scale));

    if (node.mesh != math::uuid::nil()) {
      auto mesh = YAML::Node{};
      mesh["type"] = "static_mesh";
      mesh["mesh"] = keys.at(node.mesh);
      components.push_back(mesh);
    }

    entry["components"] = components;
    nodes.push_back(entry);
  }

  auto snapshot = YAML::Node{};
  snapshot["assets"]["static_meshes"] = static_meshes;

  if (animation_graphs.size() > 0u) {
    snapshot["assets"]["animation_graphs"] = animation_graphs;
  }

  snapshot["nodes"] = nodes;

  auto document = YAML::Node{};
  document["name"] = name;
  document["generated_from"] = model;
  document["snapshot"] = snapshot;

  auto emitter = YAML::Emitter{};
  emitter << document;

  // An unchanged file is left alone: rewriting it would wake the asset watcher for nothing.
  auto current = std::string{};

  if (auto in = std::ifstream{prefab_path}; in) {
    current.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
  }

  if (current != emitter.c_str()) {
    auto out = std::ofstream{prefab_path};
    out << emitter.c_str();
    out.close();

    _note_own_write(asset_manifest::relative(prefab_path));
  }

  const auto prefab_id = _manifest.import(prefab_path);

  if (const auto cached = _prefabs.find(prefab_id); cached != _prefabs.end()) {
    cached->second->_generated_from = model;
    update_prefab(cached->second, snapshot);
  }

  return prefab_id;
}

auto assets_module::sync_model_prefabs() -> void {
  for (const auto& [id, relative] : _manifest.entries_of(asset_type::mesh)) {
    if (_manifest.derived_name_of(asset_cooker::derive_model_parts_uuid(id)) != model_sync_key(_manifest.path_of(id))) {
      sync_model_prefab(id);
    }
  }
}

auto assets_module::derived_assets_of(const math::uuid& model) const -> std::vector<math::uuid> {
  return _manifest.derived_of(model);
}

auto assets_module::derived_name_of(const math::uuid& id) const -> std::string {
  return _manifest.derived_name_of(id);
}

auto assets_module::is_generated_prefab(const math::uuid& prefab) const -> bool {
  if (const auto loaded = _prefabs.find(prefab); loaded != _prefabs.end() && loaded->second.is_valid()) {
    return loaded->second->generated_from() != math::uuid::nil();
  }

  const auto path = _manifest.path_of(prefab);

  return !path.empty() && asset_type_of(path) == asset_type::prefab && generated_prefab_source(path) != math::uuid::nil();
}

auto assets_module::create_prefab(YAML::Node snapshot, std::string name) -> prefab_handle {
  auto record = std::make_shared<prefab>();

  record->_snapshot = std::move(snapshot);
  record->_name = std::move(name);
  record->_bump_generation();

  return prefab_handle{record};
}

auto assets_module::load_prefab(const math::uuid& id) -> prefab_handle {
  _manifest.ensure_loaded();

  if (const auto entry = _prefabs.find(id); entry != _prefabs.end()) {
    return entry->second;
  }

  const auto source_path = _manifest.path_of(id);

  if (source_path.empty() || source_path.extension() != ".prefab") {
    utility::logger<"assets">::warn("Unknown prefab uuid {}", id);
    return prefab_handle{};
  }

  auto root = YAML::Node{};

  try {
    root = filesystem::load_yaml(source_path);
  } catch (const YAML::Exception& exception) {
    utility::logger<"assets">::warn("Failed to parse prefab '{}': {}", source_path.generic_string(), exception.what());
    return prefab_handle{};
  }

  auto record = std::make_shared<prefab>();

  record->_id = id;
  record->_name = root["name"] ? root["name"].as<std::string>() : source_path.stem().string();
  record->_snapshot = root["snapshot"];
  record->_generated_from = root["generated_from"] ? root["generated_from"].as<math::uuid>() : math::uuid::nil();
  record->_bump_generation();

  auto handle = prefab_handle{record};
  _prefabs.emplace(id, handle);

  return handle;
}

auto assets_module::load_prefab(const std::filesystem::path& path) -> prefab_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_prefab(_manifest.import(assets_directory / path));
}

auto assets_module::update_prefab(prefab_handle& prefab, YAML::Node snapshot) -> void {
  if (!prefab.is_valid()) {
    return;
  }

  prefab->_snapshot = std::move(snapshot);
  prefab->_bump_generation();
}

auto assets_module::save_prefab(prefab_handle& prefab, const std::filesystem::path& path) -> math::uuid {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  const auto resolved_path = assets_directory / path;

  if (!prefab.is_valid()) {
    utility::logger<"assets">::warn("Cannot save an invalid prefab to '{}'", resolved_path.generic_string());
    return math::uuid::nil();
  }

  // A generated prefab is rewritten from its model on reimport; saving over it would also drop the marker that says so.
  if (std::filesystem::exists(resolved_path) && generated_prefab_source(resolved_path) != math::uuid::nil()) {
    utility::logger<"assets">::warn("Not saving '{}': it is generated from a model and read-only", resolved_path.generic_string());
    return math::uuid::nil();
  }

  auto node = YAML::Node{};

  node["name"] = prefab->name();
  node["snapshot"] = prefab->snapshot();

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << node;

  const auto id = _manifest.import(resolved_path);

  prefab->_id = id;

  // Cache it, or a later load_prefab(id) creates a second handle that never sees this one's edits.
  _prefabs[id] = prefab;

  utility::logger<"assets">::info("Saved prefab '{}'", resolved_path.generic_string());

  return id;
}

auto assets_module::create_scene(YAML::Node snapshot, std::string name) -> scene_handle {
  auto record = std::make_shared<scene>();

  record->_snapshot = std::move(snapshot);
  record->_name = std::move(name);
  record->_bump_generation();

  return scene_handle{record};
}

auto assets_module::load_scene(const math::uuid& id) -> scene_handle {
  _manifest.ensure_loaded();

  if (const auto entry = _scenes.find(id); entry != _scenes.end()) {
    return entry->second;
  }

  const auto source_path = _manifest.path_of(id);

  if (source_path.empty() || source_path.extension() != ".scene") {
    utility::logger<"assets">::warn("Unknown scene uuid {}", id);
    return scene_handle{};
  }

  auto root = YAML::Node{};

  try {
    root = filesystem::load_yaml(source_path);
  } catch (const YAML::Exception& exception) {
    utility::logger<"assets">::warn("Failed to parse scene '{}': {}", source_path.generic_string(), exception.what());
    return scene_handle{};
  }

  auto record = std::make_shared<scene>();

  record->_id = id;
  record->_name = (root["metadata"] && root["metadata"]["name"]) ? root["metadata"]["name"].as<std::string>() : source_path.stem().string();
  record->_snapshot = root; // the whole file is the snapshot
  record->_bump_generation();

  auto handle = scene_handle{record};
  _scenes.emplace(id, handle);

  return handle;
}

auto assets_module::load_scene(const std::filesystem::path& path) -> scene_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_scene(_manifest.import(assets_directory / path));
}

auto assets_module::update_scene(scene_handle& scene, YAML::Node snapshot) -> void {
  if (!scene.is_valid()) {
    return;
  }

  scene->_snapshot = std::move(snapshot);
  scene->_bump_generation();
}

auto assets_module::save_scene(scene_handle& scene, const std::filesystem::path& path) -> math::uuid {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  const auto resolved_path = assets_directory / path;

  if (!scene.is_valid()) {
    utility::logger<"assets">::warn("Cannot save an invalid scene to '{}'", resolved_path.generic_string());
    return math::uuid::nil();
  }

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << scene->snapshot(); // the snapshot is the file root, unlike save_prefab's envelope

  const auto id = _manifest.import(resolved_path);

  scene->_id = id;

  // Cache it, or a later load_scene(id) creates a second handle that never sees this one's edits.
  _scenes[id] = scene;

  utility::logger<"assets">::info("Saved scene '{}'", resolved_path.generic_string());

  return id;
}

} // namespace sbx::assets
