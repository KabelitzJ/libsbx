// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_ASSETS_MODULE_HPP_
#define LIBSBX_ASSETS_ASSETS_MODULE_HPP_

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector2.hpp>

#include <libsbx/core/module.hpp>

#include <libsbx/filesystem/filesystem_module.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/types.hpp>
#include <libsbx/graphics/resources/buffer.hpp>

#include <libsbx/assets/asset_handle.hpp>
#include <libsbx/assets/texture2d.hpp>
#include <libsbx/assets/texture2d_array.hpp>
#include <libsbx/assets/font.hpp>
#include <libsbx/assets/audio_clip.hpp>
#include <libsbx/assets/mesh.hpp>
#include <libsbx/assets/material.hpp>
#include <libsbx/assets/environment_map.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/animation_graph.hpp>
#include <libsbx/assets/shader_graph.hpp>
#include <libsbx/assets/shader.hpp>
#include <libsbx/assets/prefab.hpp>
#include <libsbx/assets/scene.hpp>
#include <libsbx/assets/asset_cooker.hpp>
#include <libsbx/assets/asset_manifest.hpp>
#include <libsbx/assets/asset_type.hpp>
#include <libsbx/assets/import_settings.hpp>
#include <libsbx/assets/asset_residency.hpp>
#include <libsbx/assets/ibl_baker.hpp>

namespace sbx::assets {

/**
 * @brief The uuid the Nth node of a model's generated prefab gets; 0 is the root that carries the import rotation, the glTF nodes follow in model_hierarchy order.
 *
 * Stable per model and index, so prefab instances keep matching their nodes when the prefab is regenerated, and node animation finds the nodes it drives through them.
 *
 * @param model The model's uuid.
 * @param index The node's position, with 0 for the root.
 *
 * @return The node's id.
 */
[[nodiscard]] auto generated_node_id(const math::uuid& model, std::size_t index) -> math::uuid;

/** @brief The clips of an animation library and the skeleton their channels address. */
struct animation_library {
  /** @brief One handle per clip; a clip's channels index the joints of skeleton. */
  std::vector<animation_clip_handle> clips{};

  /** @brief The library's own skeleton, whose joint names say which joint of another skeleton each channel drives. */
  skeleton_handle skeleton{};
}; // struct animation_library

/**
 * @brief Owns the asset database and GPU residency: a facade over asset_manifest, asset_residency and ibl_baker.
 *
 * `load_*` path overloads resolve relative to the assets directory; import, import_directory, move_asset and delete_asset take cwd-resolvable paths instead.
 * Passing a bare assets-relative path to those mints a second, broken uuid. A project must be set.
 */
class assets_module final : public utility::noncopyable {

public:

  using dependencies = core::dependency_list<filesystem::filesystem_module, graphics::graphics_module>;

  assets_module();

  ~assets_module() = default;

  /**
   * @brief Registers an asset by path.
   *
   * @param path A cwd-resolvable path, not assets-relative. Prefer a `load_*(path)` overload where possible.
   *
   * @return The asset's stable uuid.
   */
  auto import(const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Imports every supported asset under a directory.
   *
   * @param root A cwd-resolvable directory. Empty does not mean the whole assets tree; pass `project.assets_directory()` for that.
   */
  auto import_directory(const std::filesystem::path& root = {}) -> void;

  /**
   * @brief Every known asset of a type whose source still exists, as (uuid, assets-relative path); for pickers.
   *
   * @param type The asset type.
   *
   * @return The entries, unsorted.
   */
  [[nodiscard]] auto assets_of(asset_type type) const -> std::vector<std::pair<math::uuid, std::filesystem::path>>;

  /**
   * @brief The importer settings stored in the asset's `.meta`, or the type's defaults.
   *
   * @param id The asset's uuid.
   *
   * @return The settings; monostate for types without an importer.
   */
  [[nodiscard]] auto import_settings_of(const math::uuid& id) -> import_settings;

  /**
   * @brief Writes new importer settings into the asset's `.meta`; call reimport() to apply them to loaded handles.
   *
   * @param id The asset's uuid.
   * @param settings The new settings.
   */
  auto set_import_settings(const math::uuid& id, const import_settings& settings) -> void;

  /**
   * @brief Replaces a mesh's animation events, saving them to its `.meta` and applying them to its loaded clips at once; no recook.
   *
   * set_import_settings leaves a mesh's events as they are, so a stale copy of the settings can't drop them.
   *
   * @param mesh_id The mesh's uuid.
   * @param events The events, per clip name.
   */
  auto set_clip_events(const math::uuid& mesh_id, std::vector<animation_clip_events> events) -> void;

  /**
   * @brief Re-cooks or re-parses an asset from its source and current import settings, updating loaded records in place so every live handle sees the new data.
   *
   * @param id The asset's uuid. No-op if nothing of it is loaded.
   */
  auto reimport(const math::uuid& id) -> void;

  /**
   * @brief The uuid already registered for a path, without importing it.
   *
   * @param path A cwd-resolvable path.
   *
   * @return The uuid, or nil if never imported.
   */
  [[nodiscard]] auto find(const std::filesystem::path& path) const -> math::uuid;

  /**
   * @brief Drops an asset whose source was already deleted outside the editor.
   *
   * @param id The asset's uuid.
   */
  auto forget(const math::uuid& id) -> void;

  /**
   * @brief Moves or renames a file or directory, keeping its uuid (the `.meta` moves along) and rewriting `.material` files that referenced a moved texture.
   *
   * @param old_path The cwd-resolvable source path.
   * @param new_path The cwd-resolvable destination path.
   *
   * @return False if the filesystem rename failed, e.g. because `new_path` exists.
   */
  auto move_asset(const std::filesystem::path& old_path, const std::filesystem::path& new_path) -> bool;

  /**
   * @brief Deletes a file or directory with its `.meta` sidecars and drops it from the manifest.
   *
   * @param path The cwd-resolvable path to delete.
   */
  auto delete_asset(const std::filesystem::path& path) -> void;

  /**
   * @brief Loads a texture by uuid or project-relative path, or returns the existing handle.
   *
   * @param id The texture's uuid.
   * @param format The pixel format to load as.
   *
   * @return The texture handle.
   */
  auto load_texture(const math::uuid& id, graphics::format format = graphics::format::r8g8b8a8_srgb) -> texture2d_handle;

  auto load_texture(const std::filesystem::path& path, graphics::format format = graphics::format::r8g8b8a8_srgb) -> texture2d_handle;

  /**
   * @brief Allocates an empty compute-writable texture.
   *
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format The image format.
   *
   * @return The texture handle.
   */
  auto create_storage_image(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle;

  /**
   * @brief Allocates a texture a camera renders into, cleared to black.
   *
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format The image format.
   *
   * @return The texture handle; free it with release_texture.
   */
  auto create_render_texture(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle;

  /**
   * @brief Gives a render texture a new size or format; it keeps showing the old image until the new one takes over.
   *
   * @param texture The render texture.
   * @param width The new width in pixels.
   * @param height The new height in pixels.
   * @param format The new image format.
   */
  auto resize_render_texture(const texture2d_handle& texture, std::uint32_t width, std::uint32_t height, graphics::format format) -> void;

  /**
   * @brief The GPU image behind a texture's sampled bindless index.
   *
   * @param texture The texture.
   *
   * @return The image, or an empty handle if not resident.
   */
  [[nodiscard]] auto image_handle_for(const texture2d_handle& texture) const -> graphics::image_handle;

  /**
   * @brief Finds a resident texture by uuid under any format.
   *
   * @param id The asset uuid or record handle.
   *
   * @return The texture, or an empty handle.
   */
  [[nodiscard]] auto find_texture(const math::uuid& id) const -> texture2d_handle;

  /**
   * @brief Frees a texture's bindless indices and GPU image.
   *
   * @param texture The texture to free.
   */
  auto release_texture(const texture2d_handle& texture) -> void;

  /**
   * @brief A 2D texture array from resident layers of exactly @p size.
   *
   * @param layers The source textures.
   * @param size The size every layer must have.
   *
   * @return The array, or an invalid handle on failure.
   */
  auto create_texture2d_array(std::span<const texture2d_handle> layers, const math::vector2u& size) -> texture2d_array_handle;

  [[nodiscard]] auto find_texture2d_array(const math::uuid& id) const -> texture2d_array_handle;

  auto release_texture2d_array(const texture2d_array_handle& array) -> void;

  /**
   * @brief Loads a TTF as an SDF glyph atlas font by uuid or project-relative path, or returns the existing handle.
   *
   * @param id The font's uuid.
   *
   * @return The font handle.
   */
  auto load_font(const math::uuid& id) -> font_handle;

  auto load_font(const std::filesystem::path& path) -> font_handle;

  /**
   * @brief Loads a WAV/MP3/FLAC/OGG clip by uuid or project-relative path, or returns the existing handle.
   *
   * @param id The clip's uuid.
   *
   * @return The clip handle; is_loaded() once decoded.
   */
  auto load_audio_clip(const math::uuid& id) -> audio_clip_handle;

  auto load_audio_clip(const std::filesystem::path& path) -> audio_clip_handle;

  /**
   * @brief Loads a mesh by uuid or project-relative path, or returns the existing handle. Cooks with the import settings in its `.meta`.
   *
   * @param id The mesh's uuid.
   *
   * @return The mesh handle.
   */
  auto load_mesh(const math::uuid& id) -> mesh_handle;

  auto load_mesh(const std::filesystem::path& path) -> mesh_handle;

  /**
   * @brief Builds a mesh from in-memory data, uploaded through the next process_uploads().
   *
   * @param vertices The vertices.
   * @param indices The indices.
   * @param submeshes The submesh ranges and materials.
   * @param bounds The mesh bounds.
   *
   * @return The new mesh.
   */
  auto create_mesh(std::vector<vertex> vertices, std::vector<std::uint32_t> indices, std::vector<mesh::submesh> submeshes, const math::volume& bounds) -> mesh_handle;

  /**
   * @brief Builds a mesh that is resident immediately, for frequently replaced content. Render thread idle only.
   *
   * @param vertices The vertices.
   * @param indices The indices.
   * @param submeshes The submesh ranges and materials.
   * @param bounds The mesh bounds.
   *
   * @return The new mesh.
   */
  auto create_dynamic_mesh(std::span<const vertex> vertices, std::span<const std::uint32_t> indices, std::vector<mesh::submesh> submeshes, const math::volume& bounds) -> mesh_handle;

  /**
   * @brief Retires a mesh's GPU buffers; handles going out of scope never do.
   *
   * @param mesh The mesh to release.
   */
  auto release_mesh(const mesh_handle& mesh) -> void;

  /**
   * @brief Synchronously reads a mesh's cooked vertex/index data without loading it, for collision BVHs. Main thread only.
   *
   * @param id The mesh's uuid.
   *
   * @return The cooked data, or nullopt if it can't be resolved.
   */
  auto resolve_mesh_collision_data(const math::uuid& id) -> std::optional<cooked_mesh_data>;

  /**
   * @brief Synchronously brings an asset's cooked blob up to date, without loading it; for the build step. Main thread only.
   *
   * Types without a cooked form (scenes, prefabs, materials, scripts, ...) need nothing and succeed.
   *
   * @param id The asset's uuid.
   *
   * @return False if the asset is unknown or its cook failed.
   */
  auto cook(const math::uuid& id) -> bool;

  auto load_material(const math::uuid& id) -> material_handle;

  auto load_material(const std::filesystem::path& path) -> material_handle;

  auto create_material(const material::create_info& create_info) -> material_handle;

  /**
   * @brief Overwrites a material's fields in place; every handle sees the change. Pair with save_material to persist.
   *
   * @param material The material to update.
   * @param create_info The new fields.
   */
  auto update_material(material_handle& material, const material::create_info& create_info) -> void;

  /**
   * @brief Copies @p source into a new, independently registered material.
   *
   * @param source The material to copy.
   *
   * @return The new material.
   */
  auto duplicate_material(const material_handle& source) -> material_handle;

  /**
   * @brief Frees a material instance's slot for reuse.
   *
   * @param material The material to release.
   */
  auto release_material(const material_handle& material) -> void;

  /**
   * @brief The material that draws a mesh's impostor with other atlases, shared by every caller asking for the same ones. Main thread only.
   *
   * @param mesh The mesh.
   * @param color The color atlas, or an invalid handle for the mesh's own.
   * @param normal The normal atlas, loaded as r8g8b8a8_unorm, or an invalid handle for the mesh's own.
   *
   * @return The material, or an invalid handle for a mesh without an impostor.
   */
  auto impostor_material(const mesh_handle& mesh, const texture2d_handle& color, const texture2d_handle& normal) -> material_handle;

  /**
   * @brief Writes a material to a `.material` file and registers it as an asset.
   *
   * @param material The material to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The material's canonical uuid.
   */
  auto save_material(material_handle& material, const std::filesystem::path& path) -> math::uuid;

  auto load_environment_map(const math::uuid& id) -> environment_map_handle;

  auto load_environment_map(const std::filesystem::path& path) -> environment_map_handle;

  auto load_particle_effect(const math::uuid& id) -> particle_effect_handle;

  auto load_particle_effect(const std::filesystem::path& path) -> particle_effect_handle;

  auto create_particle_effect(const particle_effect::create_info& create_info) -> particle_effect_handle;

  auto update_particle_effect(particle_effect_handle& effect, const particle_effect::create_info& create_info) -> void;

  auto save_particle_effect(particle_effect_handle& effect, const std::filesystem::path& path) -> math::uuid;

  auto load_animation_graph(const math::uuid& id) -> animation_graph_handle;

  /**
   * @brief The node clips of an unskinned model: its animations that drive the nodes of its hierarchy.
   *
   * @param model The model's uuid.
   *
   * @return The clips with their names, empty when the model has none or its parts have not been cooked yet.
   */
  [[nodiscard]] auto model_clips_of(const math::uuid& model) const -> std::vector<model_clip>;

  /**
   * @brief Whether an asset is a glTF file that imports as an animation library: its role says so, or it has a skin and clips but nothing to draw.
   *
   * @param id The asset's uuid.
   *
   * @return False for an unknown asset or any other type.
   */
  [[nodiscard]] auto is_animation_library(const math::uuid& id) -> bool;

  /**
   * @brief Loads an animation library: its clips, and the skeleton they address.
   *
   * Cooks the library first when it was never cooked or its source or settings changed, which holds the main thread for as long as the cook takes.
   *
   * @param library The library's uuid.
   *
   * @return The clips and skeleton as handles that fill in as they load; empty when the asset is not an animation library or its cook failed.
   */
  [[nodiscard]] auto load_animation_library(const math::uuid& library) -> animation_library;

  /**
   * @brief Loads the node clips of an unskinned model.
   *
   * @param model The model's uuid.
   *
   * @return One handle per clip, valid immediately and filled in as each loads; empty until the model's parts have been cooked.
   */
  [[nodiscard]] auto load_model_clips(const math::uuid& model) -> std::vector<animation_clip_handle>;

  auto load_animation_graph(const std::filesystem::path& path) -> animation_graph_handle;

  auto create_animation_graph(const animation_graph::create_info& create_info) -> animation_graph_handle;

  auto update_animation_graph(animation_graph_handle& graph, const animation_graph::create_info& create_info) -> void;

  auto save_animation_graph(animation_graph_handle& graph, const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Loads a hand-written `.slang` shader by uuid or project-relative path, or returns the existing handle.
   *
   * Reflects it on the asset loader thread, or on the calling thread when @p wait is set.
   *
   * @param id The shader's uuid.
   * @param wait Whether the shader must be loaded on return, e.g. to check its kind right away.
   *
   * @return The shader handle; invalid for an unknown uuid.
   */
  auto load_shader(const math::uuid& id, bool wait = false) -> shader_handle;

  auto load_shader(const std::filesystem::path& path, bool wait = false) -> shader_handle;

  auto load_shader_graph(const math::uuid& id) -> shader_graph_handle;

  auto load_shader_graph(const std::filesystem::path& path) -> shader_graph_handle;

  auto create_shader_graph(const shader_graph::create_info& create_info) -> shader_graph_handle;

  auto update_shader_graph(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void;

  // Cheap update without re-cooking, for live graph editor edits.
  auto update_shader_graph_data(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void;

  // Cheap node move without re-cooking, for node drags.
  auto update_shader_graph_node_position(shader_graph_handle& graph, std::uint32_t node_id, math::vector2 position) -> void;

  auto save_shader_graph(shader_graph_handle& graph, const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Wraps a serialized subtree as a new, unsaved prefab. Editor code uses scenes::scene_serializer::create_prefab_from_node instead.
   *
   * @param snapshot The serialized subtree.
   * @param name The prefab's name.
   *
   * @return The new prefab.
   */
  auto create_prefab(YAML::Node snapshot, std::string name) -> prefab_handle;

  /**
   * @brief Brings a model's part meshes and generated prefab in line with its source and import options.
   *
   * An unskinned model without `flatten` gets one part mesh per glTF mesh, registered so their uuids resolve, and a read-only `<name>.prefab` next to it that keeps the node hierarchy (empties and sockets included). Node ids derive from the model, so scene instances of the prefab survive regeneration. Any other model loses a prefab it generated earlier; a prefab of the same name that was not generated is never touched. Call after importing a model and after changing its import options or source.
   *
   * @param model The model's uuid.
   *
   * @return The prefab's uuid, or nil when the model has no hierarchy to import.
   */
  auto sync_model_prefab(const math::uuid& model) -> math::uuid;

  /** @brief Runs sync_model_prefab for every glTF model never synced before, e.g. after the project's first import. Models already synced at the current version are skipped, so call sync_model_prefab to refresh one. */
  auto sync_model_prefabs() -> void;

  /**
   * @brief The part meshes and bookkeeping ids a model's import registered, so a build can ship their cooked blobs.
   *
   * @param model The model's uuid.
   *
   * @return The derived uuids, unsorted; empty for a model without parts.
   */
  [[nodiscard]] auto derived_assets_of(const math::uuid& model) const -> std::vector<math::uuid>;

  /**
   * @brief The name a model's part mesh was registered with, such as the glTF mesh's name.
   *
   * @param id The derived uuid.
   *
   * @return The name, or empty when @p id is not a named derived asset.
   */
  [[nodiscard]] auto derived_name_of(const math::uuid& id) const -> std::string;

  /**
   * @brief Whether a prefab file was generated from a model by sync_model_prefab, and so is rewritten on reimport.
   *
   * @param prefab The prefab's uuid.
   *
   * @return True for a generated prefab.
   */
  [[nodiscard]] auto is_generated_prefab(const math::uuid& prefab) const -> bool;

  auto load_prefab(const math::uuid& id) -> prefab_handle;

  auto load_prefab(const std::filesystem::path& path) -> prefab_handle;

  /**
   * @brief Overwrites a prefab's snapshot in place; every handle sees the change. Pair with save_prefab to persist.
   *
   * @param prefab The prefab to update.
   * @param snapshot The new snapshot.
   */
  auto update_prefab(prefab_handle& prefab, YAML::Node snapshot) -> void;

  /**
   * @brief Writes a prefab to a `.prefab` file and registers it as an asset.
   *
   * @param prefab The prefab to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The prefab's canonical uuid.
   */
  auto save_prefab(prefab_handle& prefab, const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Wraps a scene snapshot built by scenes::scene_serializer as a new, unsaved scene asset.
   *
   * @param snapshot The scene snapshot.
   * @param name The scene's name.
   *
   * @return The new scene.
   */
  auto create_scene(YAML::Node snapshot, std::string name) -> scene_handle;

  auto load_scene(const math::uuid& id) -> scene_handle;

  auto load_scene(const std::filesystem::path& path) -> scene_handle;

  /**
   * @brief Overwrites a scene's snapshot in place; every handle sees the change. Pair with save_scene to persist.
   *
   * @param scene The scene to update.
   * @param snapshot The new snapshot.
   */
  auto update_scene(scene_handle& scene, YAML::Node snapshot) -> void;

  /**
   * @brief Writes a scene to a `.scene` file and registers it as an asset.
   *
   * @param scene The scene to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The scene's canonical uuid.
   */
  auto save_scene(scene_handle& scene, const std::filesystem::path& path) -> math::uuid;

  /** @brief Finalizes finished background loads (budgeted) and queues their GPU uploads. Main thread, while the render thread is idle. */
  auto drain_loader_results() -> void;

  /**
   * @brief Turns queued uploads into GPU resources and bindless writes. Render thread.
   *
   * @param frame_index The frame the copies are recorded for.
   */
  auto process_uploads(std::uint64_t frame_index) -> void;

  [[nodiscard]] auto is_resident(const texture2d_handle& texture) const -> bool;

  [[nodiscard]] auto is_resident(const mesh_handle& mesh) const -> bool;

  [[nodiscard]] auto is_resident(const material_handle& material) const -> bool;

  [[nodiscard]] auto is_resident(const environment_map_handle& environment) const -> bool;

  [[nodiscard]] auto is_resident(const font_handle& font) const -> bool;

  [[nodiscard]] auto is_resident(const texture2d_array_handle& array) const -> bool;

  /**
   * @brief Live counts across every asset cache.
   *
   * @return The counts.
   */
  [[nodiscard]] auto resident_asset_counts() const -> assets::resident_asset_counts {
    return _residency.resident_asset_counts();
  }

  /**
   * @brief The image view behind a resident texture, for ImGui previews.
   *
   * @param texture The texture.
   *
   * @return The view, or VK_NULL_HANDLE if not uploaded yet.
   */
  [[nodiscard]] auto image_view_of(const texture2d_handle& texture) const -> VkImageView {
    return _residency.image_view_of(texture);
  }

  [[nodiscard]] auto white_texture() const noexcept -> texture2d_handle {
    return _residency.white_texture();
  }

  [[nodiscard]] auto normal_texture() const noexcept -> texture2d_handle {
    return _residency.normal_texture();
  }

  [[nodiscard]] auto black_texture() const noexcept -> texture2d_handle {
    return _residency.black_texture();
  }

  [[nodiscard]] auto magenta_texture() const noexcept -> texture2d_handle {
    return _residency.magenta_texture();
  }

  [[nodiscard]] auto material_buffer_address() const noexcept -> graphics::buffer::address_type {
    return _residency.material_buffer_address();
  }

  /**
   * @brief The bindless index of the global BRDF LUT, baked on the first environment map load and shared by all.
   *
   * @return The index, or `environment_map::invalid_index` before any environment map loaded.
   */
  [[nodiscard]] auto brdf_lut_index() const noexcept -> std::uint32_t {
    return _ibl.brdf_lut_index();
  }

  /**
   * @brief The project-relative path an asset was imported from.
   *
   * @param id The asset's uuid.
   *
   * @return The path, or empty if unknown.
   */
  [[nodiscard]] auto path_of(const math::uuid& id) const -> std::filesystem::path;

  /**
   * @brief Whether the last change to @p path was a save_* call of this module, so a file watcher can tell its own saves from outside edits.
   *
   * @param path The file, absolute.
   * @param write_time Its current last write time.
   *
   * @return True if this module wrote the file and nothing has touched it since.
   */
  [[nodiscard]] auto is_own_write(const std::filesystem::path& path, std::filesystem::file_time_type write_time) const -> bool;

private:

  /**
   * @brief Records @p path's write time after a save, for is_own_write().
   *
   * @param path The saved file, assets-relative or absolute.
   */
  /**
   * @brief Cooks an animation library unless its record is current, and records the cook.
   *
   * @param id The library's uuid.
   * @param source The library's `.gltf`/`.glb` file.
   *
   * @return False if the cook failed.
   */
  auto _cook_animation_library(const math::uuid& id, const std::filesystem::path& source) -> bool;

  auto _note_own_write(const std::filesystem::path& path) -> void;

  /**
   * @brief Rewrites `.material` files whose texture slots point at `old_relative` to `new_relative`, after move_asset moved a texture. Materials are the only assets referencing others by path.
   *
   * @param old_relative The texture's previous assets-relative path.
   * @param new_relative The texture's new assets-relative path.
   */
  auto _fixup_material_texture_references(const std::filesystem::path& old_relative, const std::filesystem::path& new_relative) -> void;

  asset_manifest _manifest{};
  ibl_baker _ibl{};
  asset_residency _residency;

  // Prefabs and scenes have no GPU state, so they bypass asset_residency and are cached here.
  std::unordered_map<math::uuid, prefab_handle> _prefabs{};

  std::unordered_map<math::uuid, scene_handle> _scenes{};

  // Absolute, normalized path -> write time of this module's last save of it.
  std::unordered_map<std::string, std::filesystem::file_time_type> _own_writes{};

}; // class assets_module

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_ASSETS_MODULE_HPP_
