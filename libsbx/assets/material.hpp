// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_MATERIAL_HPP_
#define LIBSBX_ASSETS_MATERIAL_HPP_

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <variant>

#include <libsbx/math/color.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/assets/asset_handle.hpp>
#include <libsbx/assets/loadable.hpp>
#include <libsbx/assets/texture2d.hpp>
#include <libsbx/assets/texture2d_array.hpp>
#include <libsbx/assets/shader_property.hpp>
#include <libsbx/assets/shader_graph.hpp>
#include <libsbx/assets/shader.hpp>

namespace sbx::assets {

enum class alpha_mode : std::uint8_t {
  opaque,
  mask,   // alpha-tested against alpha_cutoff, still drawn in the opaque pass
  blend   // order-dependent transparency, transparent pass
}; // enum class alpha_mode

// A material's type. For custom the material's shader provides the look and reads only the fields it wants; without a usable shader assigned the material is skipped.
enum class shading_model : std::uint8_t {
  pbr,
  unlit,
  custom
}; // enum class shading_model

/** @brief A custom material's shader: a shader graph, a hand-written `.slang` surface shader, or none. */
using material_shader = std::variant<std::monostate, shader_graph_handle, shader_handle>;

/**
 * @brief Which texture slots of a standard material sample the mesh's second UV set (glTF TEXCOORD_1) instead of the first.
 *
 * Each slot also uses the matching tiling and offset of its set.
 */
struct material_uv1_slots {
  bool albedo{false};
  bool normal{false};
  bool metallic_roughness{false};
  bool occlusion{false};
  bool emissive{false};
}; // struct material_uv1_slots

class material final : public loadable {

  friend class asset_residency;

public:

  inline static constexpr auto invalid_index = std::numeric_limits<std::uint32_t>::max();

  struct create_info {
    std::string name{"material"};
    math::color base_color_factor{1.0f, 1.0f, 1.0f, 1.0f};
    math::vector3 emissive_factor{0.0f, 0.0f, 0.0f};
    std::float_t metallic_factor{1.0f};
    std::float_t roughness_factor{1.0f};
    assets::alpha_mode alpha{alpha_mode::opaque};
    assets::shading_model shading{shading_model::pbr};
    std::float_t alpha_cutoff{0.5f};
    bool is_double_sided{false};
    bool casts_shadow{true};
    bool receives_shadow{true};
    /** @brief Multiplies the mesh's vertex colour (glTF COLOR_0) into the albedo. Off by default, since such colours are often baked data such as occlusion. */
    bool use_vertex_color{false};
    bool flip_back_face_normals{true};
    std::float_t specular_strength{1.0f};
    material_uv1_slots uv1_slots{};
    std::float_t normal_scale{1.0f};
    std::float_t occlusion_strength{1.0f};
    std::float_t emissive_strength{1.0f};
    std::float_t ior{1.5f}; // KHR_materials_ior default, F0 = 0.04
    math::vector2 uv0_tiling{1.0f, 1.0f};
    math::vector2 uv0_offset{0.0f, 0.0f};
    /** @brief Applied to the vertex's TEXCOORD_1 by graph and code shaders (the Vertex UV1 node); standard materials sample uv0 only. */
    math::vector2 uv1_tiling{1.0f, 1.0f};
    math::vector2 uv1_offset{0.0f, 0.0f};
    texture2d_handle albedo{};
    texture2d_handle normal{};
    texture2d_handle metallic_roughness{};
    texture2d_handle occlusion{};
    texture2d_handle emissive{};

    // Used when shading is custom; generic_params/generic_textures hold values for its parameters in slot order.
    material_shader shader{};
    std::array<math::vector4, material_max_params> generic_params{};
    std::array<texture2d_handle, material_max_textures> generic_textures{};
    // A texture array in generic slot i, overriding generic_textures[i]. Runtime only, never saved.
    std::array<texture2d_array_handle, material_max_textures> generic_texture_arrays{};
  }; // struct create_info

  material() = default;

  explicit material(const create_info& create_info)
  : _base_color_factor{create_info.base_color_factor},
    _emissive_factor{create_info.emissive_factor},
    _metallic_factor{create_info.metallic_factor},
    _roughness_factor{create_info.roughness_factor},
    _alpha{create_info.alpha},
    _shading{create_info.shading},
    _alpha_cutoff{create_info.alpha_cutoff},
    _is_double_sided{create_info.is_double_sided},
    _casts_shadow{create_info.casts_shadow},
    _receives_shadow{create_info.receives_shadow},
    _use_vertex_color{create_info.use_vertex_color},
    _flip_back_face_normals{create_info.flip_back_face_normals},
    _specular_strength{create_info.specular_strength},
    _uv1_slots{create_info.uv1_slots},
    _normal_scale{create_info.normal_scale},
    _occlusion_strength{create_info.occlusion_strength},
    _emissive_strength{create_info.emissive_strength},
    _ior{create_info.ior},
    _uv0_tiling{create_info.uv0_tiling},
    _uv0_offset{create_info.uv0_offset},
    _uv1_tiling{create_info.uv1_tiling},
    _uv1_offset{create_info.uv1_offset},
    _albedo{create_info.albedo},
    _normal{create_info.normal},
    _metallic_roughness{create_info.metallic_roughness},
    _occlusion{create_info.occlusion},
    _emissive{create_info.emissive},
    _shader{create_info.shader},
    _generic_params{create_info.generic_params},
    _generic_textures{create_info.generic_textures},
    _generic_texture_arrays{create_info.generic_texture_arrays},
    _name{create_info.name} { }

  [[nodiscard]] auto is_valid() const noexcept -> bool {
    return _index != invalid_index;
  }

  [[nodiscard]] auto index() const noexcept -> std::uint32_t {
    return _index;
  }

  [[nodiscard]] auto base_color_factor() const noexcept -> const math::color& {
    return _base_color_factor;
  }

  [[nodiscard]] auto emissive_factor() const noexcept -> const math::vector3& {
    return _emissive_factor;
  }

  [[nodiscard]] auto metallic_factor() const noexcept -> std::float_t {
    return _metallic_factor;
  }

  [[nodiscard]] auto roughness_factor() const noexcept -> std::float_t {
    return _roughness_factor;
  }

  [[nodiscard]] auto alpha() const noexcept -> alpha_mode {
    return _alpha;
  }

  [[nodiscard]] auto shading() const noexcept -> shading_model {
    return _shading;
  }

  [[nodiscard]] auto alpha_cutoff() const noexcept -> std::float_t {
    return _alpha_cutoff;
  }

  [[nodiscard]] auto is_double_sided() const noexcept -> bool {
    return _is_double_sided;
  }

  [[nodiscard]] auto casts_shadow() const noexcept -> bool {
    return _casts_shadow;
  }

  [[nodiscard]] auto receives_shadow() const noexcept -> bool {
    return _receives_shadow;
  }

  [[nodiscard]] auto use_vertex_color() const noexcept -> bool {
    return _use_vertex_color;
  }

  /**
   * @brief Whether the shading normal is negated on the back face of a double sided surface.
   *
   * Turn it off for foliage whose normals point out of the crown on purpose.
   */
  [[nodiscard]] auto flip_back_face_normals() const noexcept -> bool {
    return _flip_back_face_normals;
  }

  /**
   * @brief Scale of the specular reflection of a non-metal, in [0, 1].
   *
   * 1 is the physically based default, 0 removes the highlight and the sheen at grazing angles, which dark foliage and cloth often need.
   * Metals are not affected.
   */
  [[nodiscard]] auto specular_strength() const noexcept -> std::float_t {
    return _specular_strength;
  }

  [[nodiscard]] auto uv1_slots() const noexcept -> const material_uv1_slots& {
    return _uv1_slots;
  }

  [[nodiscard]] auto normal_scale() const noexcept -> std::float_t {
    return _normal_scale;
  }

  [[nodiscard]] auto occlusion_strength() const noexcept -> std::float_t {
    return _occlusion_strength;
  }

  [[nodiscard]] auto emissive_strength() const noexcept -> std::float_t {
    return _emissive_strength;
  }

  [[nodiscard]] auto ior() const noexcept -> std::float_t {
    return _ior;
  }

  [[nodiscard]] auto uv0_tiling() const noexcept -> const math::vector2& {
    return _uv0_tiling;
  }

  [[nodiscard]] auto uv0_offset() const noexcept -> const math::vector2& {
    return _uv0_offset;
  }

  [[nodiscard]] auto uv1_tiling() const noexcept -> const math::vector2& {
    return _uv1_tiling;
  }

  [[nodiscard]] auto uv1_offset() const noexcept -> const math::vector2& {
    return _uv1_offset;
  }

  [[nodiscard]] auto albedo() const noexcept -> const texture2d_handle& {
    return _albedo;
  }

  [[nodiscard]] auto normal() const noexcept -> const texture2d_handle& {
    return _normal;
  }

  [[nodiscard]] auto metallic_roughness() const noexcept -> const texture2d_handle& {
    return _metallic_roughness;
  }

  [[nodiscard]] auto occlusion() const noexcept -> const texture2d_handle& {
    return _occlusion;
  }

  [[nodiscard]] auto emissive() const noexcept -> const texture2d_handle& {
    return _emissive;
  }

  [[nodiscard]] auto shader() const noexcept -> const material_shader& {
    return _shader;
  }

  /** @brief The assigned shader graph, or an invalid handle for a code shader or none. */
  [[nodiscard]] auto shader_graph() const -> shader_graph_handle {
    const auto* graph = std::get_if<shader_graph_handle>(&_shader);
    return graph != nullptr ? *graph : shader_graph_handle{};
  }

  [[nodiscard]] auto generic_params() const noexcept -> const std::array<math::vector4, material_max_params>& {
    return _generic_params;
  }

  [[nodiscard]] auto generic_textures() const noexcept -> const std::array<texture2d_handle, material_max_textures>& {
    return _generic_textures;
  }

  [[nodiscard]] auto generic_texture_arrays() const noexcept -> const std::array<texture2d_array_handle, material_max_textures>& {
    return _generic_texture_arrays;
  }

  /**
   * @brief Every field as a create_info, for changing a few of them via update_material.
   *
   * @return The material's fields.
   */
  [[nodiscard]] auto to_create_info() const -> create_info {
    auto result = create_info{};
    result.name = _name;
    result.base_color_factor = _base_color_factor;
    result.emissive_factor = _emissive_factor;
    result.metallic_factor = _metallic_factor;
    result.roughness_factor = _roughness_factor;
    result.alpha = _alpha;
    result.shading = _shading;
    result.alpha_cutoff = _alpha_cutoff;
    result.is_double_sided = _is_double_sided;
    result.casts_shadow = _casts_shadow;
    result.receives_shadow = _receives_shadow;
    result.use_vertex_color = _use_vertex_color;
    result.flip_back_face_normals = _flip_back_face_normals;
    result.specular_strength = _specular_strength;
    result.uv1_slots = _uv1_slots;
    result.normal_scale = _normal_scale;
    result.occlusion_strength = _occlusion_strength;
    result.emissive_strength = _emissive_strength;
    result.ior = _ior;
    result.uv0_tiling = _uv0_tiling;
    result.uv0_offset = _uv0_offset;
    result.uv1_tiling = _uv1_tiling;
    result.uv1_offset = _uv1_offset;
    result.albedo = _albedo;
    result.normal = _normal;
    result.metallic_roughness = _metallic_roughness;
    result.occlusion = _occlusion;
    result.emissive = _emissive;
    result.shader = _shader;
    result.generic_params = _generic_params;
    result.generic_textures = _generic_textures;
    result.generic_texture_arrays = _generic_texture_arrays;
    return result;
  }

  [[nodiscard]] auto id() const noexcept -> const math::uuid& {
    return _id;
  }

  [[nodiscard]] auto name() const noexcept -> const std::string& {
    return _name;
  }

private:

  math::color _base_color_factor{1.0f, 1.0f, 1.0f, 1.0f};
  math::vector3 _emissive_factor{0.0f, 0.0f, 0.0f};
  std::float_t _metallic_factor{1.0f};
  std::float_t _roughness_factor{1.0f};
  alpha_mode _alpha{alpha_mode::opaque};
  shading_model _shading{shading_model::pbr};
  std::float_t _alpha_cutoff{0.5f};
  bool _is_double_sided{false};
  bool _casts_shadow{true};
  bool _receives_shadow{true};
  bool _use_vertex_color{false};
  bool _flip_back_face_normals{true};
  std::float_t _specular_strength{1.0f};
  material_uv1_slots _uv1_slots{};
  std::float_t _normal_scale{1.0f};
  std::float_t _occlusion_strength{1.0f};
  std::float_t _emissive_strength{1.0f};
  std::float_t _ior{1.5f};
  math::vector2 _uv0_tiling{1.0f, 1.0f};
  math::vector2 _uv0_offset{0.0f, 0.0f};
  math::vector2 _uv1_tiling{1.0f, 1.0f};
  math::vector2 _uv1_offset{0.0f, 0.0f};
  texture2d_handle _albedo{};
  texture2d_handle _normal{};
  texture2d_handle _metallic_roughness{};
  texture2d_handle _occlusion{};
  texture2d_handle _emissive{};
  material_shader _shader{};
  std::array<math::vector4, material_max_params> _generic_params{};
  std::array<texture2d_handle, material_max_textures> _generic_textures{};
  std::array<texture2d_array_handle, material_max_textures> _generic_texture_arrays{};
  std::uint32_t _index{invalid_index};
  math::uuid _id{math::uuid::nil()};
  std::string _name{"material"};

  // The residency texture epoch at which every texture was last found resident; 0 is never an epoch, so a new or edited material is checked.
  mutable std::atomic<std::uint64_t> _resident_epoch{0u};

}; // class material

using material_handle = asset_handle<material>;

/**
 * @brief The properties of a custom material's shader, graph or code alike; what the inspector and C#'s SetFloat/SetColor/SetTexture address by reference.
 *
 * @param material The material.
 *
 * @return The properties, or empty for a built-in material, no shader, or a shader that hasn't loaded.
 */
[[nodiscard]] inline auto material_properties(const material& material) -> std::span<const shader_property> {
  if (material.shading() != shading_model::custom) {
    return {};
  }

  if (const auto* graph = std::get_if<shader_graph_handle>(&material.shader()); graph != nullptr && graph->is_valid()) {
    return (*graph)->properties();
  }

  if (const auto* code = std::get_if<shader_handle>(&material.shader()); code != nullptr && code->is_valid()) {
    return (*code)->properties();
  }

  return {};
}

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_MATERIAL_HPP_
