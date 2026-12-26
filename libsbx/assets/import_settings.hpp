// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_IMPORT_SETTINGS_HPP_
#define LIBSBX_ASSETS_IMPORT_SETTINGS_HPP_

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/reflection/enum.hpp>

#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector2.hpp>

#include <libsbx/assets/animation_event.hpp>
#include <libsbx/assets/asset_type.hpp>

namespace sbx::assets {

/** @brief What a texture's channels hold, which decides how it is filtered and compressed. */
enum class [[=reflection::named]] texture_type : std::uint8_t {
  color,     // sRGB color: mips are averaged in linear light
  data,      // linear values such as roughness, metallic and occlusion
  normal_map // tangent-space normal: linear, mips are renormalized, compressed to two channels
}; // enum class texture_type

/** @brief The GPU format a texture is cooked to. */
enum class [[=reflection::named]] texture_compression : std::uint8_t {
  automatic, // BC5 for normal maps, BC7 for everything else
  none,      // RGBA8, mips generated on the GPU
  bc1,       // 4 bits per texel, opaque or 1-bit alpha
  bc5,       // two channels, 8 bits per texel
  bc7        // four channels, 8 bits per texel
}; // enum class texture_compression

/** @brief Encoder effort for block compression. */
enum class [[=reflection::named]] texture_quality : std::uint8_t {
  fast,
  normal,
  high
}; // enum class texture_quality

struct texture_import_settings {
  bool generate_mipmaps{true};

  /** @brief Downscales the longer side to at most this many pixels at cook time; 0 keeps the source size. */
  std::uint32_t max_size{0u};

  bool flip_y{false};

  /** @brief What the channels hold. A new `.meta` gets it from the file name suffix (see default_texture_type). */
  texture_type type{texture_type::color};

  texture_compression compression{texture_compression::automatic};

  texture_quality quality{texture_quality::normal};

  /** @brief Rescales the alpha of every mip so the share of texels above 0.5 stays that of the base level, which keeps cutout foliage from thinning out with distance. */
  bool preserve_alpha_coverage{false};

  auto operator==(const texture_import_settings&) const -> bool = default;
}; // struct texture_import_settings

/** @brief What a glTF file is imported as. */
enum class [[=reflection::named]] model_role : std::uint8_t {
  automatic, // an animation library when the file has a skin and clips but nothing to draw, a mesh otherwise
  mesh,
  animation_library, // only the skeleton and clips are cooked, for other skinned models with the same skeleton to play
  lod_source // a coarser level of another model; automatic picks it for a file name ending in _LOD1 to _LOD9, and no prefab is generated for it
}; // enum class model_role

/** @brief Where a mesh's coarser levels come from. */
enum class [[=reflection::named]] lod_mode : std::uint8_t {
  automatic, // the meshes named X_LOD1, X_LOD2 and so on in the model's own file, beside X_LOD0 or X; a mesh without any is simplified as generate_lods and the lod_* options describe
  manual     // taken from the files listed in mesh_import_options::authored_lods; nothing is generated
}; // enum class lod_mode

/** @brief One hand-made level of detail, as a glTF file that holds the same meshes as the full detail model. */
struct authored_lod {
  /** @brief The file, relative to the folder of the model it belongs to. */
  std::string file{};

  /** @brief The error this level reports to the renderer, as a fraction of the mesh's size (what meshopt reports for generated levels). 0 uses the error the cook measures against the full detail mesh. */
  std::float_t error{0.0f};

  auto operator==(const authored_lod&) const -> bool = default;
}; // struct authored_lod

/**
 * @brief Import choices for a mesh.
 *
 * `extract_materials` only affects asset_residency's finalize step; every other field changes the cooked blob.
 */
struct mesh_import_options {
  /** @brief Extracts embedded materials into editable `.material` assets, reusing existing ones. */
  bool extract_materials{true};

  /** @brief Cooks the skin data, skeleton and animation clips; off loads the mesh as unskinned. */
  bool import_skeleton{true};

  /** @brief Whether the file is a mesh or a library of clips. An animation library cooks no geometry, and animators play its clips through their clip library. */
  model_role role{model_role::automatic};

  /** @brief Which primitives, in mesh_source_summary::primitives order, become submeshes. Empty means all. */
  std::vector<std::size_t> included_primitives{};

  /** @brief Which animation clips to cook, by original index in the source's animation list. Empty means all. */
  std::vector<std::size_t> included_animations{};

  /** @brief Uniform scale baked into positions, joint translations and animation translation keys. */
  std::float_t scale_factor{1.0f};

  /** @brief Imports an unskinned model as one merged mesh, as before parts existed. Off (the default) also cooks one mesh per glTF mesh and generates a prefab that keeps the node hierarchy, so sockets, doors and wheels stay separate nodes. Skinned models are always one mesh. */
  bool flatten{false};

  /** @brief The animation graph the generated prefab's animator plays, for models whose clips animate their nodes (such as turning wheels). Nil for none. Only the generated prefab depends on it, so it is left out of import_settings_hash and never forces a recook. */
  math::uuid animation_graph{math::uuid::nil()};

  /** @brief Degrees the whole model turns about the up axis, baked into vertices, root joints and their animation keys; 180 turns a model that faces +Z to face forward (-Z). */
  std::float_t rotation_y{0.0f};

  bool generate_lods{true};

  /** @brief Whether coarser levels come from the model's own file or are generated, or are taken from the files in authored_lods. */
  lod_mode lods{lod_mode::automatic};

  /** @brief The levels below full detail, finest first, used when `lods` is manual. At most 4. A file that cannot be read or shares no mesh with the model is skipped with a warning; a mesh a level lacks (a hatch or door, say) keeps the detail of the previous level. Skinned models ignore them. */
  std::vector<authored_lod> authored_lods{};

  /** @brief The most simplified levels to cook below full detail (at most 4); fewer when simplifying stops paying off. */
  std::uint32_t lod_count{4u};

  /** @brief Each level's triangle count as a fraction of the level above it. */
  std::float_t lod_reduction{0.5f};

  /** @brief How far one simplification step may move the surface, as a fraction of the mesh's size; more lets coarser levels go further. */
  std::float_t lod_max_error{0.01f};

  /** @brief Scales when this mesh switches to coarser levels at runtime, on top of the project's LOD Bias: above 1 keeps detail longer, below 1 switches sooner. Applied to loaded meshes directly, so it's left out of import_settings_hash. */
  std::float_t lod_bias{1.0f};

  /**
   * @brief The distance in metres at which each level below full detail takes over, finest first, stated for the same view as impostor_distance.
   *
   * 0 and levels beyond the list switch by their simplification error instead.
   * The error overstates foliage: its cards move far between levels without looking different, so such a mesh would keep full detail for kilometres.
   * Applied to loaded meshes directly, so it's left out of import_settings_hash.
   */
  std::vector<std::float_t> lod_distances{};

  /**
   * @brief The baked views the mesh is drawn from as a camera-facing impostor beyond its last mesh level, or nil for no impostor.
   *
   * An 8 x 8 grid of views over the upper hemisphere in a hemi-octahedral layout, with the albedo in rgb and the coverage in alpha.
   * Needs impostor_normal_atlas too.
   * Applied to loaded meshes directly, so none of the impostor settings are part of import_settings_hash.
   * Only a mesh of a single submesh gets an impostor.
   */
  math::uuid impostor_color_atlas{math::uuid::nil()};

  /**
   * @brief The same views as impostor_color_atlas with the object space normal, octahedral in rg, and a leaf mask in b.
   *
   * It holds data, not a normal map: a texture import type that renormalizes mips or drops the blue channel corrupts it.
   */
  math::uuid impostor_normal_atlas{math::uuid::nil()};

  /** @brief The height in metres, at scale 1, of the centre of the ball the views were baked around, above the mesh origin. */
  std::float_t impostor_centre_height{0.0f};

  /** @brief The radius in metres, at scale 1, of that ball. */
  std::float_t impostor_radius{1.0f};

  /** @brief The roughness the impostor is lit with, in [0, 1]. Specular and metallic are always 0. */
  std::float_t impostor_roughness{0.8f};

  /** @brief A factor on the atlas colour, for atlases that bake in occlusion the mesh material does not apply. */
  std::float_t impostor_albedo_scale{1.0f};

  /**
   * @brief The distance in metres at which the impostor replaces the mesh, for a 60 degree vertical field of view on a 1080 pixel tall view.
   *
   * It scales with the real field of view, viewport height and the LOD bias like the mesh levels do.
   * Mesh levels that would switch farther than this are dropped.
   */
  std::float_t impostor_distance{135.0f};

  /**
   * @brief The outline of the impostor's quad: a convex polygon in the quad's coordinates, each in [-1, 1], that holds every texel any view shows.
   *
   * Drawing the polygon instead of the full square saves shading the empty texels, which are most of an atlas cell.
   * Fitted from the colour atlas by fit_impostor_hull, which the editor runs when the atlas is picked.
   * Fewer than 3 points mean the full square.
   * Applied to loaded meshes directly, so it's left out of import_settings_hash.
   */
  std::vector<math::vector2> impostor_hull{};

  /** @brief Animation events per clip; applied to the loaded clips directly, so they're left out of import_settings_hash and never force a recook. Only assets_module::set_clip_events changes them. */
  std::vector<animation_clip_events> clip_events{};

  auto operator==(const mesh_import_options&) const -> bool = default;
}; // struct mesh_import_options

struct font_import_settings {
  /** @brief The atlas's raster height in pixels; larger is sharper at big sizes but costs atlas memory. */
  std::float_t reference_size{48.0f};

  std::uint32_t first_codepoint{32u};

  /** @brief 224 covers printable ASCII + Latin-1 from the default first codepoint. */
  std::uint32_t codepoint_count{224u};

  /** @brief Fonts asked in order for codepoints this font lacks, such as another script's. */
  std::vector<math::uuid> fallbacks{};

  auto operator==(const font_import_settings&) const -> bool = default;
}; // struct font_import_settings

enum class [[=reflection::named]] audio_load_type : std::uint8_t {
  decompress_on_load, // decoded to PCM at cook; one shared buffer per clip, best for short sounds
  compressed_in_memory // Ogg Vorbis sources only: kept encoded and decoded while playing, best for music
}; // enum class audio_load_type

struct audio_clip_import_settings {
  /** @brief Ignored for non-Vorbis sources, which always decompress. */
  audio_load_type load_type{audio_load_type::decompress_on_load};

  /** @brief Downmixes to one channel; OpenAL only spatializes mono clips. */
  bool force_mono{false};

  auto operator==(const audio_clip_import_settings&) const -> bool = default;
}; // struct audio_clip_import_settings

/** @brief The `importer:` block of a `.meta`; monostate for types without settings. */
using import_settings = std::variant<std::monostate, texture_import_settings, mesh_import_options, font_import_settings, audio_clip_import_settings>;

/**
 * @brief The import settings of a file that has none saved.
 *
 * @param type The asset type.
 * @param path The file's path, which textures read their default type from. Empty means the plain default.
 *
 * @return The default settings, monostate for types without any.
 */
[[nodiscard]] auto default_import_settings(asset_type type, const std::filesystem::path& path = {}) -> import_settings;

/**
 * @brief The texture type a file name suggests: `_Normal` (or `_N`) is a normal map, `_ORM`, `_MRO`, `_Roughness`, `_Metallic`, `_AO`, `_Height` and `_Mask` are data, anything else is color.
 *
 * @param path The texture's path; only the stem's last underscore-separated word is read, case-insensitively.
 *
 * @return The type to start from.
 */
[[nodiscard]] auto default_texture_type(const std::filesystem::path& path) -> texture_type;

/**
 * @brief The compression a texture is actually cooked to.
 *
 * @param settings The texture's import settings.
 *
 * @return `settings.compression`, with automatic resolved from the texture type.
 */
[[nodiscard]] auto resolved_compression(const texture_import_settings& settings) noexcept -> texture_compression;

/** @brief Missing keys fall back to defaults, so older `.meta` files keep working. */
[[nodiscard]] auto decode_import_settings(asset_type type, const YAML::Node& node, const std::filesystem::path& path = {}) -> import_settings;

/** @brief A null node for monostate. */
[[nodiscard]] auto encode_import_settings(const import_settings& settings) -> YAML::Node;

/** @brief Stable across runs; stored with each cook so changed settings force a recook. */
[[nodiscard]] auto import_settings_hash(const import_settings& settings) -> std::uint64_t;

/**
 * @brief The same hash, also covering the files the settings point at, so that editing one of them forces a recook.
 *
 * @param settings The settings of the asset at `source`.
 * @param source The asset's file; authored LOD files are looked up beside it.
 *
 * @return The hash from the overload without a source, unchanged when no other file is involved.
 */
[[nodiscard]] auto import_settings_hash(const import_settings& settings, const std::filesystem::path& source) -> std::uint64_t;

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_IMPORT_SETTINGS_HPP_
