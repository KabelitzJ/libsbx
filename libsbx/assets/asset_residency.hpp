// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_ASSET_RESIDENCY_HPP_
#define LIBSBX_ASSETS_ASSET_RESIDENCY_HPP_

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <unordered_set>
#include <vector>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/types.hpp>
#include <libsbx/graphics/resources/image.hpp>

#include <libsbx/assets/asset_handle.hpp>
#include <libsbx/assets/texture2d.hpp>
#include <libsbx/assets/texture2d_array.hpp>
#include <libsbx/assets/font.hpp>
#include <libsbx/assets/audio_clip.hpp>
#include <libsbx/assets/mesh.hpp>
#include <libsbx/assets/skeleton.hpp>
#include <libsbx/assets/animation_clip.hpp>
#include <libsbx/assets/material.hpp>
#include <libsbx/assets/environment_map.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/animation_graph.hpp>
#include <libsbx/assets/shader_graph.hpp>
#include <libsbx/assets/shader.hpp>
#include <libsbx/assets/asset_cooker.hpp>
#include <libsbx/assets/asset_manifest.hpp>
#include <libsbx/assets/asset_loader.hpp>
#include <libsbx/assets/ibl_baker.hpp>

namespace sbx::assets {

/** @brief Live counts of every asset type asset_residency caches. */
struct resident_asset_counts {
  std::size_t textures{0u};
  std::size_t meshes{0u};
  std::size_t fonts{0u};
  std::size_t audio_clips{0u};
  std::size_t materials{0u};
  std::size_t environment_maps{0u};
  std::size_t particle_effects{0u};
  std::size_t animation_graphs{0u};
  std::size_t shader_graphs{0u};
  std::size_t shaders{0u};
  std::size_t skeletons{0u};
  std::size_t animation_clips{0u};
}; // struct resident_asset_counts

/**
 * @brief Turns cooked asset data into GPU-resident assets: upload queues, bindless registration, the material buffer and the default fallback textures.
 *
 * Every `load_*` except load_environment_map creates and caches a placeholder record synchronously and hands disk I/O and decoding to asset_loader's thread.
 * The returned handle is valid immediately; drain_loader_results finalizes it (resolving nested references) and process_uploads uploads it.
 */
class asset_residency final : public utility::noncopyable {

public:

  asset_residency(asset_manifest& manifest, ibl_baker& baker);

  ~asset_residency();

  /**
   * @brief Loads a texture by uuid or project-relative path, or returns the existing handle if already loaded in @p format.
   *
   * @param id The texture's uuid.
   * @param format The format to load it as.
   *
   * @return The texture handle, valid immediately.
   */
  auto load_texture(const math::uuid& id, graphics::format format = graphics::format::r8g8b8a8_srgb) -> texture2d_handle;

  auto load_texture(const std::filesystem::path& path, graphics::format format = graphics::format::r8g8b8a8_srgb) -> texture2d_handle;

  /**
   * @brief Allocates an empty texture registered as both a bindless sampled and storage image, cleared and transitioned to `general` before returning.
   *
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format The image format.
   *
   * @return The texture handle.
   */
  auto create_storage_image(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle;

  /**
   * @brief Allocates a texture a camera renders into, cleared to black and sampleable before returning.
   *
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format The image format.
   *
   * @return The texture handle; release it with release_texture.
   */
  auto create_render_texture(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle;

  /**
   * @brief Gives a render texture a new image of another size or format; frames keep sampling the old one until the new one takes over.
   *
   * @param texture A texture from create_render_texture or a `.rendertexture` asset.
   * @param width The new width in pixels.
   * @param height The new height in pixels.
   * @param format The new image format.
   */
  auto resize_render_texture(const texture2d_handle& texture, std::uint32_t width, std::uint32_t height, graphics::format format) -> void;

  /**
   * @brief Finds a resident texture by uuid under any format, unlike load_texture which keys on (uuid, format).
   *
   * @p id may also be a record's own texture2d::handle(), matched first and exactly, since that's what scripts hold.
   *
   * @param id The asset uuid or record handle.
   *
   * @return The texture, or an empty handle if none is resident.
   */
  [[nodiscard]] auto find_texture(const math::uuid& id) const -> texture2d_handle;

  /**
   * @brief A 2D texture array where layer i is layers[i].
   *
   * Every layer must be valid, resident, exactly @p size and share the first layer's format and mip count; otherwise this logs the offending layer and creates nothing.
   * Layers are copied on the GPU at the next upload flush, so keep them alive until the array is resident. Free it with release_texture2d_array.
   *
   * @param layers The source textures.
   * @param size The size every layer must have.
   *
   * @return The array, or an invalid handle on failure.
   */
  auto create_texture2d_array(std::span<const texture2d_handle> layers, const math::vector2u& size) -> texture2d_array_handle;

  [[nodiscard]] auto find_texture2d_array(const math::uuid& id) const -> texture2d_array_handle;

  /**
   * @brief Frees the array's image and bindless slot, not its layers.
   *
   * @param array The array to free.
   */
  auto release_texture2d_array(const texture2d_array_handle& array) -> void;

  /**
   * @brief Frees a texture's bindless indices, retires its image and drops it from the cache.
   *
   * Nothing frees created textures automatically. Never call this on a texture still referenced elsewhere or loaded through load_texture's cache.
   *
   * @param texture The texture to free.
   */
  auto release_texture(const texture2d_handle& texture) -> void;

  /**
   * @brief The GPU image behind a texture's sampled bindless index, e.g. for readback.
   *
   * @param texture The texture.
   *
   * @return The image, or an empty handle if the texture is invalid or not resident yet.
   */
  [[nodiscard]] auto image_handle_for(const texture2d_handle& texture) const -> graphics::image_handle;

  /**
   * @brief Loads a TTF as an SDF glyph atlas font by uuid or project-relative path, or returns the existing handle.
   *
   * @param id The font's uuid.
   *
   * @return The font handle, valid immediately.
   */
  auto load_font(const math::uuid& id) -> font_handle;

  auto load_font(const std::filesystem::path& path) -> font_handle;

  /**
   * @brief Loads a WAV/MP3/FLAC/OGG clip by uuid or project-relative path, or returns the existing handle. CPU-only; the audio module uploads it.
   *
   * @param id The clip's uuid.
   *
   * @return The clip handle, valid immediately; is_loaded() once decoded.
   */
  auto load_audio_clip(const math::uuid& id) -> audio_clip_handle;

  auto load_audio_clip(const std::filesystem::path& path) -> audio_clip_handle;

  /**
   * @brief Loads a mesh by uuid or project-relative path, or returns the existing handle if already loaded. Cooks with the import settings in its `.meta`.
   *
   * @param id The mesh's uuid.
   *
   * @return The mesh handle, valid immediately.
   */
  auto load_mesh(const math::uuid& id) -> mesh_handle;

  auto load_mesh(const std::filesystem::path& path) -> mesh_handle;

  /**
   * @brief Re-cooks or re-parses an already-loaded asset from its source and current import settings, updating its records in place so live handles see the new data. No-op if nothing of that uuid is loaded.
   *
   * @param id The asset's uuid.
   */
  auto reimport(const math::uuid& id) -> void;

  /**
   * @brief Re-reads a mesh's clip events from its import settings into its loaded clips, without a recook.
   *
   * @param mesh_id The mesh's uuid.
   */
  auto reapply_clip_events(const math::uuid& mesh_id) -> void;

  /**
   * @brief Builds a mesh from in-memory data, uploaded through the next process_uploads(). Every call creates a new, uncached record.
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
   * @brief Builds a mesh for frequently replaced content, writing host-visible buffers directly so it is resident when this returns.
   *
   * Call only while the render thread is idle. Every call creates new buffers; release_mesh the mesh being replaced or its buffers leak.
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
   * @brief Retires a mesh's GPU buffers (vertex, index and skin).
   *
   * A mesh_handle going out of scope never frees them, so call this before dropping a mesh from create_mesh or create_dynamic_mesh. No-op if the mesh is invalid or was never uploaded.
   *
   * @param mesh The mesh to release.
   */
  auto release_mesh(const mesh_handle& mesh) -> void;

  /**
   * @brief Loads a skeleton cooked from a mesh import, or returns the existing handle. CPU data only.
   *
   * @param id The skeleton's uuid.
   *
   * @return The skeleton handle, valid immediately.
   */
  auto load_skeleton(const math::uuid& id) -> skeleton_handle;

  /**
   * @brief Loads an animation clip cooked from a mesh import, or returns the existing handle. CPU data only.
   *
   * @param id The clip's uuid.
   *
   * @return The clip handle, valid immediately.
   */
  auto load_animation_clip(const math::uuid& id) -> animation_clip_handle;

  /**
   * @brief Loads the node clips of an unskinned model, the animations that drive its hierarchy's nodes.
   *
   * @param model The model's uuid.
   *
   * @return One handle per clip, valid immediately and filled in as each loads; empty until the model's parts have been cooked, which happens when any of its parts first loads.
   */
  [[nodiscard]] auto load_model_clips(const math::uuid& model) -> std::vector<animation_clip_handle>;

  auto load_material(const math::uuid& id) -> material_handle;

  auto load_material(const std::filesystem::path& path) -> material_handle;

  auto create_material(const material::create_info& create_info) -> material_handle;

  /**
   * @brief Overwrites a material's fields in place; every handle to it sees the change. Doesn't change its identity or save it.
   *
   * @param material The material to update.
   * @param create_info The new fields.
   */
  auto update_material(material_handle& material, const material::create_info& create_info) -> void;

  /**
   * @brief Copies @p source into a new, registered material with its own uuid, for per-instance materials that must not affect the source.
   *
   * @param source The material to copy.
   *
   * @return The new material.
   */
  auto duplicate_material(const material_handle& source) -> material_handle;

  /**
   * @brief Frees a material's slot in the fixed-size material buffer and drops it from the cache.
   *
   * Handles going out of scope never free slots, so release instances you're done with or they consume material_capacity for good.
   * There is no reference count: never release a material still in use, such as a duplicate_material template.
   *
   * @param material The material to release.
   */
  auto release_material(const material_handle& material) -> void;

  /**
   * @brief The material that draws a mesh's impostor with other atlases, made on first use and shared by every caller asking for the same ones.
   *
   * Everything but the atlases comes from the mesh's import settings, and follows them when they change.
   * Main thread only.
   *
   * @param mesh The mesh.
   * @param color The color atlas, or an invalid handle for the mesh's own.
   * @param normal The normal atlas, loaded as r8g8b8a8_unorm, or an invalid handle for the mesh's own.
   *
   * @return The material, or an invalid handle for a mesh without an impostor.
   */
  auto impostor_material(mesh_handle mesh, const texture2d_handle& color, const texture2d_handle& normal) -> material_handle;

  /**
   * @brief Writes a material to a `.material` file and registers it as an asset.
   *
   * @param material The material to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The material's canonical uuid.
   */
  auto save_material(material_handle& material, const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Loads and bakes an environment map synchronously on the main thread; the IBL bake is a blocking GPU dispatch.
   *
   * @param id The environment map's uuid.
   *
   * @return The environment map handle, fully baked.
   */
  auto load_environment_map(const math::uuid& id) -> environment_map_handle;

  auto load_environment_map(const std::filesystem::path& path) -> environment_map_handle;

  auto load_particle_effect(const math::uuid& id) -> particle_effect_handle;

  auto load_particle_effect(const std::filesystem::path& path) -> particle_effect_handle;

  auto create_particle_effect(const particle_effect::create_info& create_info) -> particle_effect_handle;

  /**
   * @brief Overwrites a particle effect's emitters in place; every handle to it sees the change. Doesn't change its identity or save it.
   *
   * @param effect The effect to update.
   * @param create_info The new emitters.
   */
  auto update_particle_effect(particle_effect_handle& effect, const particle_effect::create_info& create_info) -> void;

  /**
   * @brief Writes a particle effect to a `.particle_effect` file and registers it as an asset.
   *
   * @param effect The effect to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The effect's canonical uuid.
   */
  auto save_particle_effect(particle_effect_handle& effect, const std::filesystem::path& path) -> math::uuid;

  auto load_animation_graph(const math::uuid& id) -> animation_graph_handle;

  auto load_animation_graph(const std::filesystem::path& path) -> animation_graph_handle;

  auto create_animation_graph(const animation_graph::create_info& create_info) -> animation_graph_handle;

  /**
   * @brief Overwrites an animation graph's states, transitions and parameters in place; every handle to it sees the change. Doesn't change its identity or save it.
   *
   * @param graph The graph to update.
   * @param create_info The new contents.
   */
  auto update_animation_graph(animation_graph_handle& graph, const animation_graph::create_info& create_info) -> void;

  /**
   * @brief Writes an animation graph to a `.animation_graph` file and registers it as an asset.
   *
   * @param graph The graph to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The graph's canonical uuid.
   */
  auto save_animation_graph(animation_graph_handle& graph, const std::filesystem::path& path) -> math::uuid;

  auto load_shader_graph(const math::uuid& id) -> shader_graph_handle;

  auto load_shader_graph(const std::filesystem::path& path) -> shader_graph_handle;

  auto create_shader_graph(const shader_graph::create_info& create_info) -> shader_graph_handle;

  /**
   * @brief Overwrites a shader graph in place, bumps its generation and re-cooks it so the render passes pick up the change.
   *
   * Only used on save and on async-load finalize; live editor edits use update_shader_graph_data, since re-cooking on every edit stalls on a Slang compile.
   *
   * @param graph The graph to update.
   * @param create_info The new nodes and edges.
   */
  auto update_shader_graph(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void;

  /**
   * @brief Overwrites a shader graph's nodes and edges in place without bumping its generation or re-cooking; cheap enough for every editor edit.
   *
   * @param graph The graph to update.
   * @param create_info The new nodes and edges.
   */
  auto update_shader_graph_data(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void;

  /**
   * @brief Moves one node without re-cooking, since editor positions never affect codegen. No-op if @p node_id doesn't exist.
   *
   * @param graph The graph containing the node.
   * @param node_id The node to move.
   * @param position The new editor position.
   */
  auto update_shader_graph_node_position(shader_graph_handle& graph, std::uint32_t node_id, math::vector2 position) -> void;

  /**
   * @brief Writes a shader graph to a `.shadergraph` file, registers it as an asset and re-cooks it; this is where editor changes take effect.
   *
   * @param graph The graph to save; receives the canonical uuid.
   * @param path Destination path relative to the active project's assets directory.
   *
   * @return The graph's canonical uuid.
   */
  auto save_shader_graph(shader_graph_handle& graph, const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Loads a hand-written `.slang` shader by uuid, or returns the existing handle.
   *
   * Reflects its entry points on the asset loader thread, or right away when @p wait is set; the render passes compile it on first use.
   *
   * @param id The shader's uuid.
   * @param wait Whether to reflect on the calling thread, so the shader is loaded on return (for callers that need its kind immediately).
   *
   * @return The shader handle; invalid for an unknown uuid.
   */
  auto load_shader(const math::uuid& id, bool wait = false) -> shader_handle;

  auto load_shader(const std::filesystem::path& path, bool wait = false) -> shader_handle;

  /**
   * @brief Finalizes up to max_uploads_per_frame loader results: resolves nested asset references and queues GPU uploads.
   *
   * Main thread only, while the render thread is idle: finalizing writes records that packet building reads and fires on_loaded callbacks.
   */
  auto drain_loader_results() -> void;

  /**
   * @brief Turns queued texture, mesh and material uploads into GPU resources and bindless writes, within the per-frame budget. Render thread.
   *
   * @param frame_index The frame the copies are recorded for; the caller's upload_context::flush records them.
   */
  auto process_uploads(std::uint64_t frame_index) -> void;

  [[nodiscard]] auto is_resident(const texture2d_handle& texture) const -> bool;

  [[nodiscard]] auto is_resident(const mesh_handle& mesh) const -> bool;

  [[nodiscard]] auto is_resident(const material_handle& material) const -> bool;

  [[nodiscard]] auto is_resident(const environment_map_handle& environment) const -> bool;

  [[nodiscard]] auto is_resident(const font_handle& font) const -> bool;

  [[nodiscard]] auto is_resident(const texture2d_array_handle& array) const -> bool;

  /**
   * @brief Live counts across every cache, for the editor's Statistics panel.
   *
   * @return The counts.
   */
  [[nodiscard]] auto resident_asset_counts() const -> assets::resident_asset_counts;

  /**
   * @brief The image view behind a resident texture's bindless slot, for ImGui previews.
   *
   * @param texture The texture.
   *
   * @return The image view, or VK_NULL_HANDLE if the texture is invalid or not uploaded yet.
   */
  [[nodiscard]] auto image_view_of(const texture2d_handle& texture) const -> VkImageView;

  [[nodiscard]] auto white_texture() const noexcept -> texture2d_handle {
    return _white;
  }

  [[nodiscard]] auto normal_texture() const noexcept -> texture2d_handle {
    return _normal;
  }

  [[nodiscard]] auto black_texture() const noexcept -> texture2d_handle {
    return _black;
  }

  [[nodiscard]] auto magenta_texture() const noexcept -> texture2d_handle {
    return _magenta;
  }

  [[nodiscard]] auto material_buffer_address() const noexcept -> graphics::buffer::address_type {
    return _material_address;
  }

private:

  using mutex_type = SBX_PROFILE_LOCKABLE_BASE(std::mutex);
  using lock_type = std::lock_guard<mutex_type>;

  inline static constexpr auto material_capacity = std::uint32_t{1024u};

  // Shared budget across every category drained per frame, spreading load bursts over several frames.
  inline static constexpr auto max_uploads_per_frame = std::size_t{32u};

  struct pending_texture_upload {
    std::shared_ptr<texture2d> record;
    std::vector<std::byte> pixels;
    std::uint32_t width;
    std::uint32_t height;
    graphics::format format;
    // False for data mips would corrupt, like SDF font atlases where averaging drops thin strokes.
    bool mipmapped{true};
    // Block-compressed data carries its whole mip chain; format is then the block format.
    texture_codec codec{texture_codec::rgba8};
    std::uint32_t level_count{1u};
  }; // struct pending_texture_upload

  // A reimported texture's new image, uploaded into its own index while frames keep sampling the old one.
  struct pending_texture_swap {
    std::shared_ptr<texture2d> record;
    std::uint32_t old_index;
    std::uint32_t new_index;
    std::uint64_t ready_value; // the frame that uploaded the new image
  }; // struct pending_texture_swap

  struct pending_array_upload {
    std::shared_ptr<texture2d_array> record;
    graphics::image_handle image;
    std::vector<graphics::image_handle> layers;
  }; // struct pending_array_upload

  struct pending_mesh_upload {
    std::shared_ptr<mesh> record;
    std::vector<vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<skin_vertex> skin_vertices{}; // empty without skin data
  }; // struct pending_mesh_upload

  // Must stay byte-identical to material_data in frame_data.slang.
  struct material_data {
    math::vector4 base_color_factor;
    math::vector4 emissive_factor;
    std::uint32_t albedo_index;
    std::uint32_t normal_index;
    std::uint32_t metallic_roughness_index;
    std::uint32_t occlusion_index;
    std::uint32_t emissive_index;
    std::float_t metallic_factor;
    std::float_t roughness_factor;
    std::float_t alpha_cutoff;
    std::uint32_t flags;
    std::float_t normal_scale;
    std::float_t occlusion_strength;
    std::float_t emissive_strength;
    std::float_t ior;
    math::vector2 uv0_tiling;
    math::vector2 uv0_offset;
    math::vector2 uv1_tiling;
    math::vector2 uv1_offset;
    std::float_t specular_strength;
    // One float4 per exposed param regardless of type, avoiding packing and alignment pitfalls.
    math::vector4 generic_params[material_max_params];
    std::uint32_t generic_textures[material_max_textures];
  }; // struct material_data

  // Snapshotted on the main thread so the render thread never reads a record being edited.
  struct pending_material_upload {
    std::uint32_t index;
    material_data data;
  }; // struct pending_material_upload

  auto _create_default_texture(std::array<std::uint8_t, 4u> color) -> texture2d_handle;

  auto _register_material(std::shared_ptr<material> record) -> material_handle;

  [[nodiscard]] auto _material_data_of(const material& material) const -> material_data;

  /**
   * @brief Extracts an embedded glTF material into a standalone `.material` next to the mesh, reusing an existing one. Main thread, during _finalize_mesh.
   *
   * @param cooked_material_id The cooked embedded material.
   * @param mesh_source The mesh's source path.
   *
   * @return The extracted material.
   */
  auto _extract_gltf_material(const math::uuid& cooked_material_id, const std::filesystem::path& mesh_source) -> material_handle;

  [[nodiscard]] auto _texture_cache_key(const math::uuid& id, graphics::format format) const -> std::string;

  auto _finalize_texture(asset_loader::texture_result& result) -> void;
  auto _finalize_mesh(asset_loader::mesh_result& result) -> void;

  /** @brief The part meshes of @p model that have finished loading. */
  [[nodiscard]] auto _loaded_parts_of(const math::uuid& model) -> std::vector<math::uuid>;

  /** @brief Re-reads every loaded part mesh of @p model except @p except from the blobs a cook just wrote, so they pick up changed import settings and sources. */
  auto _reload_parts_of(const math::uuid& model, const math::uuid& except) -> void;
  auto _finalize_font(asset_loader::font_result& result) -> void;

  // Queues a full upload of every font page that gained glyphs since the last frame; the reimport swap keeps frames in flight on the old image.
  auto _queue_font_pages() -> void;

  auto _finalize_audio_clip(asset_loader::audio_clip_result& result) -> void;
  auto _finalize_material(asset_loader::material_result& result) -> void;
  auto _finalize_particle_effect(asset_loader::particle_effect_result& result) -> void;
  auto _finalize_animation_graph(asset_loader::animation_graph_result& result) -> void;
  auto _finalize_shader_graph(asset_loader::shader_graph_result& result) -> void;

  auto _finalize_shader(asset_loader::shader_result& result) -> void;

  /**
   * @brief Points every reimported texture whose new image has finished uploading at its new index and frees the old one.
   *
   * @param frame_index The frame being recorded.
   *
   * @return Whether any texture moved, so materials need re-uploading.
   */
  auto _complete_texture_swaps(std::uint64_t frame_index) -> bool;

  /**
   * @brief Creates a cleared, shader-readable render texture image and a bindless index pointing at it.
   *
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format The image format.
   *
   * @return The image and its sampled index.
   */
  auto _create_render_texture_image(std::uint32_t width, std::uint32_t height, graphics::format format) -> std::pair<graphics::image_handle, std::uint32_t>;

  /**
   * @brief Registers a render texture record under its own cache key.
   *
   * @param id The asset id, or a fresh id for a runtime texture.
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format The image format.
   *
   * @return The texture handle.
   */
  auto _add_render_texture(const math::uuid& id, std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle;

  /**
   * @brief Retires the image at a sampled index and releases the index, both once @p frame_index completes.
   *
   * @param lock Proof that _mutex is held.
   * @param index The bindless index.
   * @param frame_index The last frame that may still sample it.
   */
  auto _discard_texture_index(const lock_type& lock, std::uint32_t index, std::uint64_t frame_index) -> void;

  auto _apply_shader_reflection(shader& record, shader_reflection_result data) -> void;

  /**
   * @brief The engine's own impostor surface shader, reflected on first use.
   *
   * It lives in the engine's shader tree, not the project's assets, so it has no uuid, no `.meta` and no manifest entry.
   *
   * @return The shader, whose path is the native path of the engine's shader file.
   */
  auto _impostor_shader() -> shader_handle;

  /**
   * @brief Builds or updates the impostor material of a mesh from its import settings.
   *
   * @param record The mesh being finalized; its previous impostor material, if any, is updated in place.
   * @param options The mesh's import settings, or null for none.
   */
  auto _apply_impostor(mesh& record, const mesh_import_options* options) -> void;
  auto _submit_mesh(const math::uuid& id, bool force_recook) -> mesh_handle;

  auto _retire_mesh_buffers(const mesh& record, std::uint64_t frame_index) -> void;

  auto _finalize_skeleton(asset_loader::skeleton_result& result) -> void;
  auto _finalize_animation_clip(asset_loader::animation_clip_result& result) -> void;

  /** @brief Re-reads the node clips of a model whose parts were just cooked, for the ones already loaded. */
  auto _reload_model_clips(const math::uuid& model) -> void;

  /**
   * @brief Gives a loaded clip the events its mesh's import settings list under its name (none if it has no name yet).
   *
   * @param lock Proof that _mutex is held.
   * @param clip The clip record.
   * @param mesh_id The mesh the clip was cooked from.
   */
  auto _apply_clip_events(const lock_type& lock, animation_clip& clip, const math::uuid& mesh_id) -> void;

  asset_manifest& _manifest;
  ibl_baker& _ibl;

  // Tracy-lockable, so a profiler shows contention between main-thread loads and the render thread's process_uploads.
  mutable SBX_PROFILE_LOCKABLE(std::mutex, _mutex);

  std::unordered_map<std::string, std::shared_ptr<texture2d>> _textures{};
  std::deque<pending_texture_upload> _pending_textures{};
  std::unordered_map<std::uint32_t, graphics::image_handle> _images{};
  std::unordered_map<std::uint32_t, std::uint64_t> _resident_frame{};

  // Texture arrays by id; images and resident frames by index in the 2D-array binding, a separate index space from _images.
  std::unordered_map<math::uuid, std::shared_ptr<texture2d_array>> _texture_arrays{};
  std::deque<pending_array_upload> _pending_arrays{};
  std::unordered_map<std::uint32_t, graphics::image_handle> _array_images{};
  std::unordered_map<std::uint32_t, std::uint64_t> _array_resident_frame{};

  // Bumped whenever a resident frame above is written or erased; a material that was fully resident at the current epoch still is (see material::_resident_epoch).
  std::atomic<std::uint64_t> _texture_epoch{1u};

  std::unordered_map<math::uuid, std::shared_ptr<font>> _fonts{};

  std::unordered_map<math::uuid, std::shared_ptr<audio_clip>> _audio_clips{};

  std::unordered_map<math::uuid, std::shared_ptr<mesh>> _meshes{};
  std::deque<pending_mesh_upload> _pending_meshes{};

  // Models whose parts are being cooked by a request still in flight, so the rest of that model's part requests don't cook them again; guarded by _mutex.
  std::unordered_set<math::uuid> _parts_cook_pending{};

  std::unordered_map<math::uuid, std::shared_ptr<skeleton>> _skeletons{};
  std::unordered_map<math::uuid, std::shared_ptr<animation_clip>> _animation_clips{};

  // Clip uuid -> the mesh it was cooked from, whose import settings hold its events.
  std::unordered_map<math::uuid, math::uuid> _clip_meshes{};

  std::vector<std::shared_ptr<material>> _materials{};
  std::deque<pending_material_upload> _pending_materials{};
  std::vector<pending_texture_swap> _texture_swaps{};
  graphics::buffer_handle _material_buffer{};
  graphics::buffer::address_type _material_address{0u};
  std::uint32_t _material_count{0u};
  std::vector<std::uint32_t> _free_material_indices{};
  std::unordered_map<math::uuid, std::shared_ptr<material>> _material_files{};

  std::unordered_map<math::uuid, std::shared_ptr<environment_map>> _environment_maps{};

  std::unordered_map<math::uuid, std::shared_ptr<particle_effect>> _particle_effect_files{};
  std::unordered_map<math::uuid, std::shared_ptr<animation_graph>> _animation_graph_files{};
  std::unordered_map<math::uuid, std::shared_ptr<shader_graph>> _shader_graph_files{};
  std::unordered_map<math::uuid, std::shared_ptr<shader>> _shaders{};

  // The engine's impostor shader, created by _impostor_shader.
  std::shared_ptr<shader> _impostor_shader_record{};

  texture2d_handle _white{};
  texture2d_handle _normal{};
  texture2d_handle _black{};
  texture2d_handle _magenta{};

  // Declared last, so its thread is joined before the caches and queues it feeds are destroyed.
  asset_loader _loader{};

}; // class asset_residency

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_ASSET_RESIDENCY_HPP_
