// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_ASSET_COOKER_HPP_
#define LIBSBX_ASSETS_ASSET_COOKER_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <libsbx/math/uuid.hpp>
#include <libsbx/math/color.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/volume.hpp>

#include <libsbx/assets/import_settings.hpp>
#include <libsbx/assets/mesh.hpp>
#include <libsbx/assets/material.hpp>
#include <libsbx/assets/font.hpp>
#include <libsbx/assets/audio_clip.hpp>
#include <libsbx/assets/animation_graph.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/shader_graph.hpp>

namespace sbx::assets {

inline constexpr auto texture_cook_version = std::uint32_t{2u}; // 2: block-compressed levels, mips cooked on the CPU
inline constexpr auto font_cook_version = std::uint32_t{2u};
inline constexpr auto audio_clip_cook_version = std::uint32_t{2u}; // 2: surround layouts kept instead of downmixed to mono
inline constexpr auto environment_cook_version = std::uint32_t{2u};
inline constexpr auto material_cook_version = std::uint32_t{9u};
inline constexpr auto skeleton_cook_version = std::uint32_t{1u};
inline constexpr auto animation_cook_version = std::uint32_t{2u}; // 2: a model's node hierarchy cooks clips too
inline constexpr auto mesh_cook_version = std::uint32_t{13u}; // 13: COLOR_0 and TEXCOORD_1 kept in the vertices

// A mesh cook also emits its materials, skeleton and animation clips, so its freshness depends on all four cookers.
inline constexpr auto mesh_cooker_version = mesh_cook_version * 1000000u + material_cook_version * 10000u + skeleton_cook_version * 100u + animation_cook_version;

/** @brief One selectable primitive found by asset_cooker::inspect_mesh_source. */
struct mesh_source_primitive_summary {
  std::string mesh_name;        // the glTF mesh's name, or "Mesh {index}"
  std::size_t primitive_index;  // position within that glTF mesh
}; // struct mesh_source_primitive_summary

/** @brief A `.gltf`/`.glb` file's structure without cooking, for the mesh import dialog. Indices match mesh_import_options' index spaces. */
struct mesh_source_summary {
  std::vector<mesh_source_primitive_summary> primitives{};
  bool has_skeleton{false};
  std::vector<std::string> animation_names{};
}; // struct mesh_source_summary

/** @brief One glTF node of a model's hierarchy, as asset_cooker::describe_model_hierarchy reports it. */
struct model_node {
  std::string name;

  /** @brief Index of the parent in model_hierarchy::nodes, or -1 for a root of the glTF scene. Parents always come before their children. */
  std::int32_t parent;

  /** @brief Local translation in the import's scale; the import's rotation is not included, it belongs to whatever node the hierarchy is placed under. */
  math::vector3 translation;
  math::quaternion rotation;
  math::vector3 scale;

  /** @brief The derived part mesh this node draws, or nil for an empty node such as a socket. */
  math::uuid mesh;

  /** @brief The part's name: its glTF mesh's name, or the first node that draws it when the mesh has none. Empty for an empty node. */
  std::string mesh_name;
}; // struct model_node

/** @brief One glTF animation of an unskinned model, which animates the nodes of its hierarchy. */
struct model_clip {
  std::string name;

  /** @brief The clip asset's uuid, derived from the model and the animation's glTF index. */
  math::uuid id;
}; // struct model_clip

/** @brief A model's node tree for generating its prefab; empty when the model is imported as one mesh. */
struct model_hierarchy {
  std::vector<model_node> nodes{};

  /** @brief The animations that drive at least one of the nodes. Their channels address nodes by index in nodes. */
  std::vector<model_clip> clips{};
}; // struct model_hierarchy

/** @brief How the texels of a cooked texture are stored. The GPU format follows from it and the sRGB or linear view the loader asks for. */
enum class texture_codec : std::uint32_t {
  rgba8 = 0u, // 4 bytes per texel, one level, mips generated on the GPU
  bc1 = 1u,   // 8 bytes per 4x4 block
  bc5 = 2u,   // 16 bytes per 4x4 block, red and green
  bc7 = 3u    // 16 bytes per 4x4 block
}; // enum class texture_codec

/** @brief Where one mip level sits in a cooked texture's pixel data. */
struct texture_level {
  std::uint64_t offset;
  std::uint64_t size;
  std::uint32_t width;
  std::uint32_t height;
}; // struct texture_level

/**
 * @brief Where every mip level of a texture lies in its pixel data, largest first, packed one after the other.
 *
 * @param codec How the texels are stored.
 * @param width Base level width in texels.
 * @param height Base level height in texels.
 * @param level_count How many levels there are; each is max(size >> level, 1).
 *
 * @return One entry per level. A block-compressed level takes whole 4x4 blocks, so a level smaller than a block still takes one.
 */
[[nodiscard]] auto texture_level_layout(texture_codec codec, std::uint32_t width, std::uint32_t height, std::uint32_t level_count) -> std::vector<texture_level>;

/** @brief Decoded, GPU-independent pixel data. */
struct pixel_data {
  std::vector<std::byte> pixels;
  std::uint32_t width{0u};
  std::uint32_t height{0u};
  // Textures only. Every level is in pixels, described by texture_level_layout.
  texture_codec codec{texture_codec::rgba8};
  std::uint32_t level_count{1u};
}; // struct pixel_data

/** @brief A cooked SDF font atlas and glyph table. */
struct cooked_font_data {
  pixel_data atlas;
  std::vector<font::glyph> glyphs;
  std::uint32_t first_codepoint{0u};
  std::float_t line_height{0.0f};
  std::float_t ascent{0.0f};
  std::float_t descent{0.0f};
  std::float_t reference_size{0.0f};
  std::vector<unsigned char> font_data;
}; // struct cooked_font_data

/** @brief A cooked audio clip; `samples` is filled for pcm_s16, `encoded` for vorbis. */
struct cooked_audio_clip_data {
  std::uint32_t sample_rate{0u};
  std::uint32_t channels{0u};
  std::uint64_t frame_count{0u};
  audio_clip_encoding encoding{audio_clip_encoding::pcm_s16};
  std::vector<std::int16_t> samples{};
  std::vector<std::byte> encoded{};
}; // struct cooked_audio_clip_data

/** @brief One coarser LOD level: an index range into the same vertex buffer as LOD0. */
struct mesh_lod {
  std::uint32_t index_offset;
  std::uint32_t index_count;
  std::float_t error; // meshopt_simplify's relative error
}; // struct mesh_lod

struct cooked_submesh {
  std::uint32_t index_offset;
  std::uint32_t index_count;
  math::volume bounds;

  // A self-cooked uuid for the embedded material (nil if none); asset_residency decides at finalize whether to extract it into a `.material`.
  math::uuid material;

  std::vector<mesh_lod> lods{}; // coarser levels beyond LOD0; may be empty
}; // struct cooked_submesh

struct cooked_mesh_data {
  std::vector<vertex> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<cooked_submesh> submeshes;
  math::volume bounds;

  // Empty/nil without a glTF skin. skin_vertices is parallel to vertices.
  std::vector<skin_vertex> skin_vertices{};
  math::uuid skeleton{math::uuid::nil()};
  std::vector<math::uuid> animation_clips{};
}; // struct cooked_mesh_data

/** @brief Cooked animation clip data. */
struct animation_clip_data {
  std::string name;
  std::float_t duration{0.0f};
  std::vector<animation_joint_channel> channels;
}; // struct animation_clip_data

/** @brief A material's fields with texture paths instead of resolved handles, whether from glTF, a cooked blob or a `.material` file. */
struct material_description {
  std::string name{"material"};
  math::color base_color_factor{1.0f, 1.0f, 1.0f, 1.0f};
  math::vector3 emissive_factor{0.0f, 0.0f, 0.0f};
  std::float_t metallic_factor{1.0f};
  std::float_t roughness_factor{1.0f};
  alpha_mode alpha{alpha_mode::opaque};
  shading_model shading{shading_model::pbr};
  std::float_t alpha_cutoff{0.5f};
  bool is_double_sided{false};
  bool casts_shadow{true};
  bool receives_shadow{true};
  bool use_vertex_color{false};
  bool flip_back_face_normals{true};
  std::float_t specular_strength{1.0f};
  material_uv1_slots uv1_slots{};
  std::float_t normal_scale{1.0f};
  std::float_t occlusion_strength{1.0f};
  std::float_t emissive_strength{1.0f};
  std::float_t ior{1.5f};
  math::vector2 uv0_tiling{1.0f, 1.0f};
  math::vector2 uv0_offset{0.0f, 0.0f};
  math::vector2 uv1_tiling{1.0f, 1.0f};
  math::vector2 uv1_offset{0.0f, 0.0f};

  // Assets-relative paths (empty = no slot), not uuids: these are parsed off the main thread, and asset_residency resolves them when finalizing.
  std::string albedo{};
  std::string normal{};
  std::string metallic_roughness{};
  std::string occlusion{};
  std::string emissive{};

  // Path to a `.shadergraph` or `.slang` for shading_model::custom (empty = none). Not part of the cooked binary format.
  std::string shader{};
  std::array<math::vector4, material_max_params> generic_params{};
  std::array<std::string, material_max_textures> generic_texture_paths{};

  // Per generic texture slot: load as linear instead of sRGB, for data like normal maps or masks.
  std::array<bool, material_max_textures> generic_texture_linear{};
}; // struct material_description

/** @brief A particle emitter's fields with assets-relative paths instead of handles, resolved by asset_residency when finalizing. */
struct particle_emitter_description {
  std::string name{"emitter"};
  particle_simulation_mode simulation_mode{particle_simulation_mode::cpu};
  emitter_blend_mode blend_mode{emitter_blend_mode::additive};
  std::float_t emission_rate{10.0f};
  std::uint32_t burst_count{0u};
  emitter_shape shape{emitter_shape::point};
  math::vector3 shape_extents{0.0f, 0.0f, 0.0f};
  cone_shape_params cone{};
  math::vector3 velocity_min{-1.0f, 1.0f, -1.0f};
  math::vector3 velocity_max{1.0f, 2.0f, 1.0f};
  std::float_t lifetime_min{1.0f};
  std::float_t lifetime_max{2.0f};
  math::color start_color{1.0f, 1.0f, 1.0f, 1.0f};
  math::color end_color{1.0f, 1.0f, 1.0f, 0.0f};
  gradient color_over_lifetime{};
  std::float_t size_min{0.1f};
  std::float_t size_max{0.2f};
  curve size_over_lifetime{};
  std::float_t rotation_min{0.0f};
  std::float_t rotation_max{0.0f};
  curve rotation_over_lifetime{};
  vector3_curve velocity_over_lifetime{};
  math::vector3 force_over_lifetime_min{0.0f, 0.0f, 0.0f};
  math::vector3 force_over_lifetime_max{0.0f, 0.0f, 0.0f};
  std::float_t gravity{0.0f};
  std::float_t drag{0.0f};
  std::string texture{};
  particle_render_mode render_mode{particle_render_mode::billboard};
  std::string render_mesh{};
  std::string render_material{};
  collision_config collision{};

  struct sub_emitter_description {
    sub_emitter_event event{sub_emitter_event::birth};
    std::string effect{};
    std::float_t probability{1.0f};
    bool inherit_velocity{false};
  }; // struct sub_emitter_description

  std::vector<sub_emitter_description> sub_emitters{};
  trail_config trail{};
}; // struct particle_emitter_description

struct particle_effect_description {
  std::string name{"particle_effect"};
  std::vector<particle_emitter_description> emitters{};
}; // struct particle_effect_description

/** @brief shader_property_value with a texture path instead of a handle, resolved by asset_residency when finalizing. */
using shader_graph_node_value_description = std::variant<std::monostate, std::float_t, math::vector2, math::vector3, math::vector4, math::color, std::string>;

struct shader_graph_node_description {
  std::uint32_t id{0u};
  shader_node_type type{shader_node_type::constant_float};
  math::vector2 editor_position{0.0f, 0.0f};
  std::string name{};
  bool exposed{false}; // only read to migrate graphs saved before blackboard properties
  bool preview{false};
  shader_graph_node_value_description value{};
  std::uint32_t property_id{shader_property_invalid_id};
}; // struct shader_graph_node_description

/** @brief A property whose texture default is still a path; property.value stays empty for textures. */
struct shader_graph_property_description {
  shader_property property{};
  std::string texture_path{};
}; // struct shader_graph_property_description

struct shader_graph_description {
  std::string name{"shader_graph"};
  std::vector<shader_graph_property_description> properties{};
  std::vector<shader_graph_node_description> nodes{};
  std::vector<shader_graph_edge> edges{};
}; // struct shader_graph_description

/**
 * @brief Cooks source assets (glTF, images, HDR, TTF) and parses YAML assets into decoded data or versioned on-disk caches.
 *
 * Stateless and static, so any thread can call it. Path, uuid and staleness bookkeeping live in asset_manifest; callers pass resolved paths and a needs_cook flag.
 */
class asset_cooker final {

public:

  /**
   * @brief Where an asset's cooked blob lives, whether or not it exists yet.
   *
   * @param id The asset's uuid.
   * @param extension The cooked file extension.
   *
   * @return The cooked path.
   */
  [[nodiscard]] static auto cooked_path(const math::uuid& id, std::string_view extension) -> std::filesystem::path;

  /** @brief Writes a cooked mesh blob from in-memory geometry, for built-in meshes without a source file. Loadable with resolve_mesh and needs_cook false. */
  [[nodiscard]] static auto write_cooked_mesh(const std::filesystem::path& cooked, const std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, const std::vector<cooked_submesh>& submeshes, const math::volume& bounds) -> bool;

  /** @brief Writes a cooked material blob keyed by @p id from a description, for built-in materials without a source file. */
  [[nodiscard]] static auto write_cooked_material(const math::uuid& id, const material_description& description) -> bool;

  /**
   * @brief Whether a cooked mesh blob exists and was written by the current mesh cook version, so it loads as is.
   *
   * @param cooked The cooked file.
   *
   * @return False for a missing, corrupt or stale file.
   */
  [[nodiscard]] static auto is_cooked_mesh_current(const std::filesystem::path& cooked) -> bool;

  /**
   * @brief Whether a cooked material blob exists and was written by the current material cook version, so it loads as is.
   *
   * @param cooked The cooked file.
   *
   * @return False for a missing, corrupt or stale file.
   */
  [[nodiscard]] static auto is_cooked_material_current(const std::filesystem::path& cooked) -> bool;

  /**
   * @brief Reads a material cooked from a mesh import.
   *
   * @param id The derived material uuid.
   *
   * @return The material, or nullopt if unreadable.
   */
  [[nodiscard]] static auto resolve_cooked_material(const math::uuid& id) -> std::optional<material_description>;

  /**
   * @brief The uuid of a mesh's Nth embedded material, derived from (mesh, index).
   *
   * @param mesh The mesh's uuid.
   * @param index The material's index in the source.
   *
   * @return The derived uuid.
   */
  [[nodiscard]] static auto derive_material_uuid(const math::uuid& mesh, std::size_t index) -> math::uuid;

  /**
   * @brief The uuid of a skinned mesh's skeleton, derived from the mesh's uuid.
   *
   * @param mesh The mesh's uuid.
   *
   * @return The derived uuid.
   */
  [[nodiscard]] static auto derive_skeleton_uuid(const math::uuid& mesh) -> math::uuid;

  /**
   * @brief The uuid of a mesh's animation clip, derived from (mesh, original clip index).
   *
   * @param mesh The mesh's uuid.
   * @param index The clip's original index in the source.
   *
   * @return The derived uuid.
   */
  [[nodiscard]] static auto derive_animation_clip_uuid(const math::uuid& mesh, std::size_t index) -> math::uuid;

  /**
   * @brief Cooks every part mesh of an unskinned model without `flatten`, then the marker file that derive_model_parts_uuid(id)'s cook record is judged stale by.
   *
   * Succeeds without writing parts when the model has no hierarchy to import.
   *
   * @param source The `.gltf`/`.glb` file.
   * @param id The model's uuid.
   * @param options The model's import options.
   *
   * @return False if the file can't be read or a blob can't be written.
   */
  static auto cook_model_parts(const std::filesystem::path& source, const math::uuid& id, const mesh_import_options& options) -> bool;

  /**
   * @brief The uuid of the part mesh cooked from a model's Nth glTF mesh, derived from (model, glTF mesh index).
   *
   * Every node that uses the same glTF mesh shares one part, so eight identical wheels are one asset.
   *
   * @param model The model's uuid.
   * @param gltf_mesh_index The mesh's index in the source.
   *
   * @return The derived uuid.
   */
  [[nodiscard]] static auto derive_part_mesh_uuid(const math::uuid& model, std::size_t gltf_mesh_index) -> math::uuid;

  /**
   * @brief The uuid whose cook record covers all of a model's part meshes, which are cooked together.
   *
   * @param model The model's uuid.
   *
   * @return The derived uuid.
   */
  [[nodiscard]] static auto derive_model_parts_uuid(const math::uuid& model) -> math::uuid;

  /**
   * @brief Whether a glTF file imports as an animation library instead of a mesh.
   *
   * @param source The `.gltf`/`.glb` file.
   * @param options The model's import options; its role decides, and `automatic` looks at the file.
   *
   * @return True when the role is `animation_library`, or `automatic` and the file has a skin and clips but no geometry the default scene draws. False for anything else, including a file that can't be parsed.
   */
  [[nodiscard]] static auto is_animation_library(const std::filesystem::path& source, const mesh_import_options& options) -> bool;

  /**
   * @brief Whether a glTF file is a coarser level of another model rather than a model of its own.
   *
   * @param source The `.gltf`/`.glb` file.
   * @param options The model's import options; its role decides, and `automatic` looks at the file name.
   *
   * @return True when the role is `lod_source`, or `automatic` and the file name ends in `_LOD1` or a higher number.
   */
  [[nodiscard]] static auto is_lod_source(const std::filesystem::path& source, const mesh_import_options& options) -> bool;

  /**
   * @brief Finds the files that hold the coarser levels of a model by name.
   *
   * @param source The full detail file, named `X_LOD0` or just `X`, with its levels named `X_LOD1`, `X_LOD2` and so on beside it.
   *
   * @return The level file names, finest first, relative to the folder of `source`; it stops at the first number with no file, and holds at most 4 names.
   */
  [[nodiscard]] static auto find_authored_lods(const std::filesystem::path& source) -> std::vector<std::string>;

  /**
   * @brief Cooks the skeleton and every clip of an animation library, then the library record that resolve_model_clips reads.
   *
   * @param source The `.gltf`/`.glb` file.
   * @param id The library's uuid, which the skeleton and clip uuids derive from.
   * @param options The library's import options.
   *
   * @return False if the file can't be read, has no skin or a blob can't be written.
   */
  static auto cook_animation_library(const std::filesystem::path& source, const math::uuid& id, const mesh_import_options& options) -> bool;

  /**
   * @brief The path of the record an animation library's cook leaves, which its cook is judged stale by.
   *
   * @param library The library's uuid.
   *
   * @return The record's path.
   */
  [[nodiscard]] static auto library_record_path(const math::uuid& library) -> std::filesystem::path;

  /**
   * @brief The clips a model's last cook wrote, read from its animation library record or its parts record.
   *
   * Clips of an animation library address the library's skeleton joints, clips of a model with parts address its nodes.
   *
   * @param model The model's uuid.
   *
   * @return The clips, empty when the model has none or has not been cooked yet.
   */
  [[nodiscard]] static auto resolve_model_clips(const math::uuid& model) -> std::vector<model_clip>;

  /**
   * @brief Describes the node tree a model imports as, without cooking.
   *
   * @param source The `.gltf`/`.glb` file.
   * @param id The model's uuid, which the part uuids derive from.
   * @param options The model's import options.
   *
   * @return The hierarchy, or nullopt when the model imports as one mesh: it is skinned, has `flatten` set or a primitive selection, has no geometry or can't be parsed.
   */
  [[nodiscard]] static auto describe_model_hierarchy(const std::filesystem::path& source, const math::uuid& id, const mesh_import_options& options) -> std::optional<model_hierarchy>;

  /**
   * @brief Cooks a texture if `needs_cook` or the cached blob is unreadable, then reads it.
   *
   * @param did_cook Set when a cook happened; the caller should then asset_manifest::record_cook.
   */
  [[nodiscard]] static auto resolve_texture(const std::filesystem::path& source, const std::filesystem::path& cooked, const texture_import_settings& settings, bool needs_cook, bool& did_cook) -> std::optional<pixel_data>;

  /** @brief Same as resolve_texture, for an equirectangular HDR environment map. */
  [[nodiscard]] static auto resolve_environment(const std::filesystem::path& source, const std::filesystem::path& cooked, bool needs_cook, bool& did_cook) -> std::optional<pixel_data>;

  /** @brief Same as resolve_texture, for a TTF glyph atlas. */
  [[nodiscard]] static auto resolve_font(const std::filesystem::path& source, const std::filesystem::path& cooked, const font_import_settings& settings, bool needs_cook, bool& did_cook) -> std::optional<cooked_font_data>;

  /** @brief Same as resolve_texture, for a WAV/MP3/FLAC/OGG audio clip. */
  [[nodiscard]] static auto resolve_audio_clip(const std::filesystem::path& source, const std::filesystem::path& cooked, const audio_clip_import_settings& settings, bool needs_cook, bool& did_cook) -> std::optional<cooked_audio_clip_data>;

  /**
   * @brief Same as resolve_texture, for a glTF mesh; embedded materials, skeleton and clips are cooked alongside under uuids derived from `id`.
   *
   * @p options changes the cooked blob, so callers changing it must force `needs_cook`.
   *
   * @param parts_of Nil for a model's own mesh. For one of its part meshes (derive_part_mesh_uuid), the model's uuid: a cook then writes every part of the model and `id` names the one to read.
   */
  [[nodiscard]] static auto resolve_mesh(const std::filesystem::path& source, const math::uuid& id, const std::filesystem::path& cooked, const mesh_import_options& options, bool needs_cook, bool& did_cook, const math::uuid& parts_of = math::uuid::nil()) -> std::optional<cooked_mesh_data>;

  /**
   * @brief Reads a glTF file's primitives, skeleton presence and clip names without decoding or cooking, for the mesh import dialog.
   *
   * @param source The `.gltf`/`.glb` file.
   *
   * @return The summary, or nullopt if it can't be parsed.
   */
  [[nodiscard]] static auto inspect_mesh_source(const std::filesystem::path& source) -> std::optional<mesh_source_summary>;

  /**
   * @brief The external `.bin` and image files a `.gltf` or `.glb` references, relative to its directory, so an import can copy them along.
   *
   * A `.glb` normally embeds its buffers and images, but may still point at external images by uri.
   *
   * @param source The `.gltf` or `.glb` file.
   *
   * @return The references; empty for a file without any or an unparsable file.
   */
  [[nodiscard]] static auto gltf_external_file_references(const std::filesystem::path& source) -> std::vector<std::filesystem::path>;

  /**
   * @brief Reads a skeleton cooked from a mesh import.
   *
   * @param id The derived skeleton uuid.
   *
   * @return The joints, or nullopt if unreadable.
   */
  [[nodiscard]] static auto resolve_skeleton(const math::uuid& id) -> std::optional<std::vector<skeleton::joint>>;

  /**
   * @brief Reads an animation clip cooked from a mesh import.
   *
   * @param id The derived clip uuid.
   *
   * @return The clip, or nullopt if unreadable.
   */
  [[nodiscard]] static auto resolve_animation_clip(const math::uuid& id) -> std::optional<animation_clip_data>;

  /**
   * @brief Parses a `.material` file, keeping texture references as paths.
   *
   * @param source The file to parse.
   *
   * @return The description, or nullopt on a parse error.
   */
  [[nodiscard]] static auto parse_material_file(const std::filesystem::path& source) -> std::optional<material_description>;

  /**
   * @brief Parses a `.particle_effect` file, keeping asset references as paths.
   *
   * @param source The file to parse.
   *
   * @return The description, or nullopt on a parse error.
   */
  [[nodiscard]] static auto parse_particle_effect_file(const std::filesystem::path& source) -> std::optional<particle_effect_description>;

  /**
   * @brief Parses an `.animation_graph` file; it has no asset references.
   *
   * @param source The file to parse.
   *
   * @return The graph, or nullopt on a parse error.
   */
  [[nodiscard]] static auto parse_animation_graph_file(const std::filesystem::path& source) -> std::optional<animation_graph::create_info>;

  /**
   * @brief Parses a `.shadergraph` file, keeping texture references as paths.
   *
   * @param source The file to parse.
   *
   * @return The description, or nullopt on a parse error.
   */
  [[nodiscard]] static auto parse_shader_graph_file(const std::filesystem::path& source) -> std::optional<shader_graph_description>;

  /**
   * @brief Generates Slang for a shader graph and writes it to `<shaders root>/generated/<id>_<generation>.slang`, deleting older generations of the same graph.
   *
   * It lives in the shaders tree so its `#include`s resolve. The shader and pipeline caches never invalidate, so the generation in the path is what makes a re-cook take effect.
   */
  [[nodiscard]] static auto cook_shader_graph(const math::uuid& id, std::uint64_t generation, const shader_graph::create_info& create_info) -> bool;

  /**
   * @brief Computes Lengyel tangents for vertices[vertex_start, vertex_start + vertex_count); normals and UVs must already be set. Public so procedural meshes can use it too.
   *
   * @param vertices The vertices to update.
   * @param indices The primitive's triangle indices, offset by vertex_start.
   */
  static auto generate_tangents(std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count) -> void;

private:

  static auto _cook_texture(const std::filesystem::path& source, const std::filesystem::path& cooked, const texture_import_settings& settings) -> bool;

  static auto _load_cooked_texture(const std::filesystem::path& cooked, pixel_data& data) -> bool;

  static auto _cook_environment_map(const std::filesystem::path& source, const std::filesystem::path& cooked) -> bool;

  static auto _load_cooked_environment_map(const std::filesystem::path& cooked, std::vector<std::byte>& pixels, std::uint32_t& width, std::uint32_t& height) -> bool;

  static auto _cook_font(const std::filesystem::path& source, const std::filesystem::path& cooked, const font_import_settings& settings) -> bool;

  static auto _load_cooked_font(const std::filesystem::path& cooked, cooked_font_data& data) -> bool;

  static auto _cook_audio_clip(const std::filesystem::path& source, const std::filesystem::path& cooked, const audio_clip_import_settings& settings) -> bool;

  static auto _load_cooked_audio_clip(const std::filesystem::path& cooked, cooked_audio_clip_data& data) -> bool;

  /** @brief Computes area-weighted vertex normals for vertices[vertex_start, vertex_start + vertex_count); positions must already be set. */
  static auto _generate_normals(std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count) -> void;

  /**
   * @brief Optimizes a submesh's slice for GPU caches and appends a coarser LOD chain to `indices`.
   *
   * For a skinned submesh the simplifier also weighs where each vertex's joints sit, so it avoids collapsing across a joint (an elbow, a knee), where the merged triangles would stretch once the limb bends.
   *
   * @param vertices The mesh's vertices; the slice is reordered for vertex fetch.
   * @param indices The mesh's indices; the slice is rewritten and the LOD chain appended.
   * @param vertex_start The slice's first vertex.
   * @param vertex_count The slice's vertex count.
   * @param index_start The slice's first index.
   * @param index_count The slice's index count.
   * @param lod_count The most simplified levels to build; 0 builds none.
   * @param lod_reduction Each level's target triangle count as a fraction of the level above.
   * @param lod_max_error How far one simplification step may move the surface, relative to the slice's size.
   * @param skin_vertices When non-null, kept parallel to @p vertices through the reorder.
   * @param joint_positions Each joint's bind-pose position in mesh space; empty for an unskinned mesh.
   *
   * @return The LOD levels, coarsest last.
   */
  static auto _optimize_and_generate_lods(std::vector<vertex>& vertices, std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count, std::uint32_t lod_count, std::float_t lod_reduction, std::float_t lod_max_error, std::vector<skin_vertex>* skin_vertices = nullptr, std::span<const math::vector3> joint_positions = {}) -> std::vector<mesh_lod>;

  static auto _cook_mesh(const std::filesystem::path& source, const math::uuid& id, const std::filesystem::path& cooked, const mesh_import_options& options) -> bool;

  /** @brief Cooks a glTF file's embedded materials under uuids derived from @p id, returning them in glTF material order. */
  static auto _cook_gltf_materials(const std::filesystem::path& source, const math::uuid& id) -> std::optional<std::vector<math::uuid>>;

  /** @brief @p animation_clip_original_indices receives each cooked clip's original index in the source. */
  static auto _load_cooked_mesh(const std::filesystem::path& cooked, std::vector<vertex>& vertices, std::vector<std::uint32_t>& indices, std::vector<cooked_submesh>& submeshes, math::volume& bounds, std::vector<skin_vertex>& skin_vertices, std::vector<std::uint32_t>& animation_clip_original_indices) -> bool;

  static auto _cook_material(const math::uuid& id, const material_description& description) -> bool;

  static auto _cook_skeleton(const math::uuid& id, const std::vector<skeleton::joint>& joints) -> bool;

  static auto _load_cooked_skeleton(const math::uuid& id, std::vector<skeleton::joint>& joints) -> bool;

  static auto _cook_animation_clip(const math::uuid& id, const animation_clip_data& data) -> bool;

  static auto _load_cooked_animation_clip(const math::uuid& id, animation_clip_data& data) -> bool;

}; // class asset_cooker

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_ASSET_COOKER_HPP_
