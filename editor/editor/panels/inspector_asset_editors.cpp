// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/inspector_panel.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/shader_graph.hpp>

#include <editor/panels/inspector_asset_pickers.hpp>

#include <editor/widgets/property_row.hpp>
#include <editor/widgets/text_field.hpp>
#include <editor/widgets/vector_fields.hpp>

namespace editor {

auto inspector_panel::_draw_material_properties(editor_state& state, const asset_selection& asset) -> void {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  if (!_asset_cache.material.is_valid()) {
    ImGui::TextDisabled("Could not load this material.");
    return;
  }

  if (_material_edit_pending) {
    if (!_asset_cache.material->is_loaded()) {
      ImGui::TextDisabled("Loading...");
      return;
    }

    _material_edit = _asset_cache.material->to_create_info();
    _material_edit_pending = false;
  }

  auto changed = draw_text_field("Name", _material_edit.name);

  // The material type: Unlit/PBR show the built-in fields, Custom a shader graph's exposed parameters or a code shader's properties (or raw slots without a `properties` struct) plus every built-in field.
  static constexpr auto material_type_names = std::array<const char*, 3u>{"Unlit", "PBR", "Custom"};

  const auto material_type_index = [](sbx::assets::shading_model shading) -> std::int32_t {
    switch (shading) {
      case sbx::assets::shading_model::unlit: return 0;
      case sbx::assets::shading_model::custom: return 2;
      default: return 1;
    }
  };

  const auto material_type_from_index = [](std::int32_t index) -> sbx::assets::shading_model {
    if (index == 0) return sbx::assets::shading_model::unlit;
    if (index == 2) return sbx::assets::shading_model::custom;
    return sbx::assets::shading_model::pbr;
  };

  auto material_type_selection = material_type_index(_material_edit.shading);

  if (ImGui::Combo("Material Type", &material_type_selection, material_type_names.data(), static_cast<std::int32_t>(material_type_names.size()))) {
    _material_edit.shading = material_type_from_index(material_type_selection);
    changed = true;
  }

  const auto is_custom = _material_edit.shading == sbx::assets::shading_model::custom;

  // Alpha mode, culling, shadows and UV transform apply to every material type.
  static constexpr auto alpha_mode_names = std::array<const char*, 3u>{"Opaque", "Mask", "Blend"};
  auto alpha_index = static_cast<std::int32_t>(_material_edit.alpha);

  if (ImGui::Combo("Alpha Mode", &alpha_index, alpha_mode_names.data(), static_cast<std::int32_t>(alpha_mode_names.size()))) {
    _material_edit.alpha = static_cast<sbx::assets::alpha_mode>(alpha_index);
    changed = true;
  }

  if (_material_edit.alpha == sbx::assets::alpha_mode::mask) {
    changed |= ImGui::DragFloat("Alpha Cutoff", &_material_edit.alpha_cutoff, 0.01f, 0.0f, 1.0f);
  }

  changed |= ImGui::Checkbox("Double Sided", &_material_edit.is_double_sided);
  changed |= ImGui::Checkbox("Flip Back Face Normals", &_material_edit.flip_back_face_normals);

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Negate the normal when the back of a double sided surface is seen. Turn off for foliage whose normals point out of the crown on purpose.");
  }

  changed |= ImGui::Checkbox("Casts Shadow", &_material_edit.casts_shadow);
  changed |= ImGui::Checkbox("Receives Shadow", &_material_edit.receives_shadow);
  changed |= ImGui::Checkbox("Use Vertex Color", &_material_edit.use_vertex_color);

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Multiplies the mesh's vertex colour (glTF COLOR_0) into the albedo. Leave it off when the colour is baked data such as occlusion or wind weights.");
  }

  const auto uv_controls = [&changed](const char* tiling_label, const char* offset_label, sbx::math::vector2& tiling, sbx::math::vector2& offset) {
    auto tiling_values = std::array<std::float_t, 2u>{tiling.x(), tiling.y()};

    if (draw_vector2_control(tiling_label, tiling_values, 1.0f, 0.01f).changed) {
      tiling = sbx::math::vector2{tiling_values[0], tiling_values[1]};
      changed = true;
    }

    auto offset_values = std::array<std::float_t, 2u>{offset.x(), offset.y()};

    if (draw_vector2_control(offset_label, offset_values, 0.0f, 0.01f).changed) {
      offset = sbx::math::vector2{offset_values[0], offset_values[1]};
      changed = true;
    }
  };

  uv_controls("UV0 Tiling", "UV0 Offset", _material_edit.uv0_tiling, _material_edit.uv0_offset);
  uv_controls("UV1 Tiling", "UV1 Offset", _material_edit.uv1_tiling, _material_edit.uv1_offset);

  if (is_custom) {
    ImGui::SeparatorText("Shader");

    if (draw_shader_picker(state, "##shader_picker", _material_edit.shader)) {
      changed = true;
      _shader_seed_pending = !std::holds_alternative<std::monostate>(_material_edit.shader);
    }

    if (std::holds_alternative<std::monostate>(_material_edit.shader)) {
      ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " No shader assigned -- this material is invalid and won't render until one is.");
    }
  }

  const auto* graph_slot = is_custom ? std::get_if<sbx::assets::shader_graph_handle>(&_material_edit.shader) : nullptr;
  const auto graph = graph_slot != nullptr ? *graph_slot : sbx::assets::shader_graph_handle{};
  const auto* code = is_custom ? std::get_if<sbx::assets::shader_handle>(&_material_edit.shader) : nullptr;

  if (graph.is_valid()) {
    // A newly assigned graph loads asynchronously; once it's resident, its parameters start at the nodes' authored defaults.
    if (_shader_seed_pending && !graph->nodes().empty()) {
      _material_edit.generic_params = sbx::assets::shader_graph_default_generic_params(*graph);
      _material_edit.generic_textures = sbx::assets::shader_graph_default_generic_textures(*graph);
      _shader_seed_pending = false;
      changed = true;
    }

    changed |= _draw_shader_properties(state, graph->properties());

    if (std::ranges::none_of(graph->properties(), &sbx::assets::shader_property::exposed)) {
      ImGui::TextDisabled("This graph exposes no parameters.");
    }
  } else if (!is_custom || code != nullptr) {
    const auto is_shader_code = code != nullptr;
    const auto is_pbr = _material_edit.shading == sbx::assets::shading_model::pbr || is_shader_code;
    auto show_raw_slots = false;

    if (is_shader_code) {
      if (!code->is_valid()) {
        ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " Shader not found.");
      } else if (!(*code)->is_loaded()) {
        ImGui::TextDisabled("Loading shader...");
      } else if (!(*code)->error().empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.6f, 0.2f, 1.0f});
        ImGui::TextWrapped(ICON_MDI_ALERT " %s", (*code)->error().c_str());
        ImGui::PopStyleColor();
      } else if ((*code)->kind() != sbx::assets::shader_kind::surface) {
        ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " Not a surface shader: it needs vertex_main and fragment_main entry points.");
      } else if (!(*code)->has_depth_entry_points()) {
        ImGui::TextDisabled("No depth_vertex_main/depth_fragment_main: depth and shadows use the undisplaced mesh.");
      }

      const auto has_properties = code->is_valid() && !(*code)->properties().empty();

      // Reflected synchronously on load, so a newly picked shader's defaults are ready at once.
      if (_shader_seed_pending && has_properties) {
        _material_edit.generic_params = sbx::assets::shader_property_default_params((*code)->properties());
        _material_edit.generic_textures = {};
        _shader_seed_pending = false;
        changed = true;
      }

      if (has_properties) {
        ImGui::SeparatorText("Properties");
        changed |= _draw_shader_properties(state, (*code)->properties());
      } else {
        show_raw_slots = true;
        _shader_seed_pending = _shader_seed_pending && !code->is_valid();
      }
    }

    // A code shader without a `properties` struct reads its generic slots by index, so they're shown raw.
    if (show_raw_slots) {
      ImGui::SeparatorText("Generic Parameters");

      for (auto i = std::size_t{0u}; i < _material_edit.generic_params.size(); ++i) {
        auto& value = _material_edit.generic_params[i];
        auto components = std::array<std::float_t, 4u>{value.x(), value.y(), value.z(), value.w()};

        ImGui::PushID(static_cast<std::int32_t>(i));

        if (draw_vector4_control(fmt::format("Param {}", i).c_str(), components, 0.0f, 0.01f).changed) {
          value = sbx::math::vector4{components[0], components[1], components[2], components[3]};
          changed = true;
        }

        ImGui::PopID();
      }

      for (auto i = std::size_t{0u}; i < _material_edit.generic_textures.size(); ++i) {
        ImGui::PushID(static_cast<std::int32_t>(100u + i));
        const auto label = fmt::format("Texture {}", i);
        changed |= draw_property_row(label.c_str(), [&] { return draw_texture_picker(state, "##generic_texture_picker", _material_edit.generic_textures[i], sbx::graphics::format::r8g8b8a8_srgb); });
        ImGui::PopID();
      }
    }

    if (is_shader_code) {
      ImGui::SeparatorText("Built-in Fields");
    }

    changed |= draw_color_field("Base Color", _material_edit.base_color_factor);

    auto emissive = std::array<std::float_t, 3u>{_material_edit.emissive_factor.x(), _material_edit.emissive_factor.y(), _material_edit.emissive_factor.z()};
    if (draw_color_edit("Emissive", emissive.data(), 3)) {
      _material_edit.emissive_factor = sbx::math::vector3{emissive[0], emissive[1], emissive[2]};
      changed = true;
    }

    // Unbounded multiplier on emissive_factor, to push a material past the bloom threshold.
    changed |= ImGui::DragFloat("Emissive Strength", &_material_edit.emissive_strength, 0.05f, 0.0f, 100.0f);

    if (is_pbr) {
      changed |= ImGui::DragFloat("Metallic", &_material_edit.metallic_factor, 0.01f, 0.0f, 1.0f);
      changed |= ImGui::DragFloat("Roughness", &_material_edit.roughness_factor, 0.01f, 0.0f, 1.0f);
      changed |= ImGui::DragFloat("IOR", &_material_edit.ior, 0.01f, 1.0f, 3.0f);
      changed |= ImGui::DragFloat("Specular", &_material_edit.specular_strength, 0.01f, 0.0f, 1.0f);
      changed |= ImGui::DragFloat("Normal Scale", &_material_edit.normal_scale, 0.01f, 0.0f, 2.0f);
      changed |= ImGui::DragFloat("Occlusion Strength", &_material_edit.occlusion_strength, 0.01f, 0.0f, 1.0f);
    }

    ImGui::SeparatorText("Textures");

    const auto texture_row = [&](const char* label, const char* popup_id, sbx::assets::texture2d_handle& slot, sbx::graphics::format format, bool& uses_uv1) {
      changed |= draw_property_row(label, [&] { return draw_texture_picker(state, popup_id, slot, format); });

      const auto uv_label = fmt::format("{} UV Set", label);
      const auto combo_id = fmt::format("##{}_uv_set", popup_id);

      changed |= draw_property_row(uv_label.c_str(), [&] {
        auto index = uses_uv1 ? 1 : 0;
        const auto edited = ImGui::Combo(combo_id.c_str(), &index, "UV0\0UV1\0");
        uses_uv1 = index == 1;
        return edited;
      });
    };

    auto& uv1_slots = _material_edit.uv1_slots;

    texture_row("Albedo", "##albedo_picker", _material_edit.albedo, sbx::graphics::format::r8g8b8a8_srgb, uv1_slots.albedo);

    if (is_pbr) {
      texture_row("Normal", "##normal_picker", _material_edit.normal, sbx::graphics::format::r8g8b8a8_unorm, uv1_slots.normal);
      texture_row("Metallic/Roughness", "##metallic_roughness_picker", _material_edit.metallic_roughness, sbx::graphics::format::r8g8b8a8_unorm, uv1_slots.metallic_roughness);
      texture_row("Occlusion", "##occlusion_picker", _material_edit.occlusion, sbx::graphics::format::r8g8b8a8_unorm, uv1_slots.occlusion);
    }

    texture_row("Emissive", "##emissive_picker", _material_edit.emissive, sbx::graphics::format::r8g8b8a8_srgb, uv1_slots.emissive);
  }

  if (changed) {
    // Live preview: every handle sees the edit next frame; Save persists it.
    assets_module.update_material(_asset_cache.material, _material_edit);
  }

  ImGui::Separator();

  if (ImGui::Button(ICON_MDI_CONTENT_SAVE " Save")) {
    assets_module.save_material(_asset_cache.material, asset.path);
  }
}

auto inspector_panel::_draw_particle_effect_properties(editor_state& state, const asset_selection& asset) -> void {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  if (!_asset_cache.particle_effect.is_valid()) {
    ImGui::TextDisabled("Could not load this particle effect.");
    return;
  }

  auto changed = draw_text_field("Name", _particle_effect_edit.name);

  ImGui::SeparatorText("Emitters");

  static constexpr auto blend_mode_names = std::array<const char*, 2u>{"Additive", "Alpha Blend"};
  static constexpr auto shape_names = std::array<const char*, 4u>{"Point", "Sphere", "Box", "Cone"};
  static constexpr auto simulation_mode_names = std::array<const char*, 2u>{"CPU", "GPU"};

  auto& emitters = _particle_effect_edit.emitters;
  auto removed_index = std::optional<std::size_t>{};

  for (auto index = std::size_t{0u}; index < emitters.size(); ++index) {
    ImGui::PushID(static_cast<std::int32_t>(index));

    auto& emitter = emitters[index];

    const auto header_label = emitter.name.empty() ? fmt::format("Emitter {}", index) : emitter.name;
    const auto is_expanded = ImGui::TreeNodeEx("##emitter_node", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_Framed, "%s", header_label.c_str());

    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(ICON_MDI_DELETE).x - ImGui::GetStyle().FramePadding.x);

    if (ImGui::SmallButton(ICON_MDI_DELETE)) {
      removed_index = index;
      changed = true;
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Remove this emitter");
    }

    if (is_expanded) {
      if (draw_text_field("Name", emitter.name)) {
        changed = true;
      }

      auto blend_mode_index = static_cast<std::int32_t>(emitter.blend_mode);

      if (ImGui::Combo("Blend Mode", &blend_mode_index, blend_mode_names.data(), static_cast<std::int32_t>(blend_mode_names.size()))) {
        emitter.blend_mode = static_cast<sbx::assets::emitter_blend_mode>(blend_mode_index);
        changed = true;
      }

      auto simulation_mode_index = static_cast<std::int32_t>(emitter.simulation_mode);

      if (ImGui::Combo("Simulation Mode", &simulation_mode_index, simulation_mode_names.data(), static_cast<std::int32_t>(simulation_mode_names.size()))) {
        emitter.simulation_mode = static_cast<sbx::assets::particle_simulation_mode>(simulation_mode_index);
        changed = true;
      }

      // The GPU path silently ignores unsupported features, so warn here.
      if (emitter.simulation_mode == sbx::assets::particle_simulation_mode::gpu && !emitter.supports_gpu_simulation()) {
        ImGui::TextColored(ImVec4{1.0f, 0.7f, 0.2f, 1.0f}, ICON_MDI_ALERT " GPU doesn't support this emitter's current config");

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("GPU is billboard-only, has no collision, sub-emitters, trails, or cone shape support. Unsupported settings are silently ignored while this mode is selected.");
        }
      }

      changed |= ImGui::DragFloat("Emission Rate", &emitter.emission_rate, 0.5f, 0.0f, 10000.0f);

      auto burst_count = static_cast<std::int32_t>(emitter.burst_count);
      if (ImGui::DragInt("Burst Count", &burst_count, 1.0f, 0, 100000)) {
        emitter.burst_count = static_cast<std::uint32_t>(std::max(burst_count, 0));
        changed = true;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Spawned once, on top of Emission Rate, the moment this emitter becomes active.");
      }

      auto shape_index = static_cast<std::int32_t>(emitter.shape);

      if (ImGui::Combo("Shape", &shape_index, shape_names.data(), static_cast<std::int32_t>(shape_names.size()))) {
        emitter.shape = static_cast<sbx::assets::emitter_shape>(shape_index);
        changed = true;
      }

      if (emitter.shape == sbx::assets::emitter_shape::sphere) {
        changed |= ImGui::DragFloat("Radius##particle_effect_properties", &emitter.shape_extents.x(), 0.01f, 0.0f, 1000.0f);
      } else if (emitter.shape == sbx::assets::emitter_shape::box) {
        auto shape_extents = std::array<std::float_t, 3u>{emitter.shape_extents.x(), emitter.shape_extents.y(), emitter.shape_extents.z()};
        if (draw_vector3_control("Half Extents", shape_extents, 0.0f, 0.01f).changed) {
          emitter.shape_extents = sbx::math::vector3{shape_extents[0], shape_extents[1], shape_extents[2]};
          changed = true;
        }
      } else if (emitter.shape == sbx::assets::emitter_shape::cone) {
        auto cone_angle_degrees = emitter.cone.angle.to_degrees().value();
        if (ImGui::DragFloat("Cone Angle", &cone_angle_degrees, 0.1f, 0.1f, 89.0f)) {
          emitter.cone.angle = sbx::math::degree{cone_angle_degrees};
          changed = true;
        }

        changed |= ImGui::DragFloat("Cone Radius", &emitter.cone.radius, 0.01f, 0.001f, 1000.0f);
        changed |= ImGui::SliderFloat("Cone Emit From Volume", &emitter.cone.emit_from_volume, 0.0f, 1.0f);

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("0 = spawn on the base disc (Unity's \"Emit from: Base\"), 1 = fill the whole cone volume.");
        }
      }

      auto velocity_min = std::array<std::float_t, 3u>{emitter.velocity_min.x(), emitter.velocity_min.y(), emitter.velocity_min.z()};
      if (draw_vector3_control("Velocity Min", velocity_min, 0.0f, 0.05f).changed) {
        emitter.velocity_min = sbx::math::vector3{velocity_min[0], velocity_min[1], velocity_min[2]};
        changed = true;
      }

      auto velocity_max = std::array<std::float_t, 3u>{emitter.velocity_max.x(), emitter.velocity_max.y(), emitter.velocity_max.z()};
      if (draw_vector3_control("Velocity Max", velocity_max, 0.0f, 0.05f).changed) {
        emitter.velocity_max = sbx::math::vector3{velocity_max[0], velocity_max[1], velocity_max[2]};
        changed = true;
      }

      changed |= ImGui::DragFloat("Lifetime Min", &emitter.lifetime_min, 0.01f, 0.0f, 3600.0f);
      changed |= ImGui::DragFloat("Lifetime Max", &emitter.lifetime_max, 0.01f, emitter.lifetime_min, 3600.0f);

      changed |= draw_color_field("Start Color", emitter.start_color);
      changed |= draw_color_field("End Color", emitter.end_color);
      changed |= draw_gradient_editor("Color Over Lifetime (overrides Start/End Color if it has keys)", emitter.color_over_lifetime);

      changed |= ImGui::DragFloat("Size Min", &emitter.size_min, 0.005f, 0.0f, 1000.0f);
      changed |= ImGui::DragFloat("Size Max", &emitter.size_max, 0.005f, emitter.size_min, 1000.0f);
      changed |= draw_curve_editor("Size Over Lifetime (multiplier)", emitter.size_over_lifetime, 0.0f, 10.0f);

      changed |= ImGui::DragFloat("Rotation Min", &emitter.rotation_min, 0.01f, -6.2832f, 6.2832f);
      changed |= ImGui::DragFloat("Rotation Max", &emitter.rotation_max, 0.01f, emitter.rotation_min, 6.2832f);
      changed |= draw_curve_editor("Rotation Over Lifetime (rad/s)", emitter.rotation_over_lifetime, -20.0f, 20.0f);

      changed |= ImGui::DragFloat("Gravity", &emitter.gravity, 0.05f, -1000.0f, 1000.0f);
      changed |= ImGui::DragFloat("Drag", &emitter.drag, 0.01f, 0.0f, 100.0f);

      if (ImGui::TreeNodeEx("Velocity Over Lifetime (m/s, added on top of Velocity Min/Max)", ImGuiTreeNodeFlags_Framed)) {
        changed |= draw_curve_editor("X", emitter.velocity_over_lifetime.x, -100.0f, 100.0f);
        changed |= draw_curve_editor("Y", emitter.velocity_over_lifetime.y, -100.0f, 100.0f);
        changed |= draw_curve_editor("Z", emitter.velocity_over_lifetime.z, -100.0f, 100.0f);
        ImGui::TreePop();
      }

      auto force_min = std::array<std::float_t, 3u>{emitter.force_over_lifetime_min.x(), emitter.force_over_lifetime_min.y(), emitter.force_over_lifetime_min.z()};
      if (draw_vector3_control("Force Min", force_min, 0.0f, 0.05f).changed) {
        emitter.force_over_lifetime_min = sbx::math::vector3{force_min[0], force_min[1], force_min[2]};
        changed = true;
      }

      auto force_max = std::array<std::float_t, 3u>{emitter.force_over_lifetime_max.x(), emitter.force_over_lifetime_max.y(), emitter.force_over_lifetime_max.z()};
      if (draw_vector3_control("Force Max", force_max, 0.0f, 0.05f).changed) {
        emitter.force_over_lifetime_max = sbx::math::vector3{force_max[0], force_max[1], force_max[2]};
        changed = true;
      }

      ImGui::SeparatorText("Rendering");

      static constexpr auto render_mode_names = std::array<const char*, 2u>{"Billboard", "Mesh"};
      auto render_mode_index = static_cast<std::int32_t>(emitter.render_mode);

      if (ImGui::Combo("Render Mode", &render_mode_index, render_mode_names.data(), static_cast<std::int32_t>(render_mode_names.size()))) {
        emitter.render_mode = static_cast<sbx::assets::particle_render_mode>(render_mode_index);
        changed = true;
      }

      if (emitter.render_mode == sbx::assets::particle_render_mode::billboard) {
        changed |= draw_property_row("Texture", [&] { return draw_texture_picker(state, "##particle_texture_picker", emitter.texture, sbx::graphics::format::r8g8b8a8_srgb); });
      } else {
        changed |= draw_property_row("Mesh", [&] { return draw_mesh_picker(state, "##particle_render_mesh_picker", emitter.render_mesh); });

        changed |= draw_property_row("Material Override", [&] { return draw_material_picker(state, "##particle_render_material_picker", emitter.render_material); });

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("Leave unset to use each submesh's own authored material.");
        }
      }

      ImGui::SeparatorText("Collision");

      static constexpr auto collision_mode_names = std::array<const char*, 3u>{"None", "Planes", "World"};
      auto collision_mode_index = static_cast<std::int32_t>(emitter.collision.mode);

      if (ImGui::Combo("Collision Mode", &collision_mode_index, collision_mode_names.data(), static_cast<std::int32_t>(collision_mode_names.size()))) {
        emitter.collision.mode = static_cast<sbx::assets::particle_collision_mode>(collision_mode_index);
        changed = true;
      }

      if (emitter.collision.mode != sbx::assets::particle_collision_mode::none) {
        changed |= ImGui::DragFloat("Bounce", &emitter.collision.bounce, 0.01f, 0.0f, 2.0f);
        changed |= ImGui::SliderFloat("Lifetime Loss", &emitter.collision.lifetime_loss, 0.0f, 1.0f);
        changed |= ImGui::SliderFloat("Dampen", &emitter.collision.dampen, 0.0f, 1.0f);
        changed |= ImGui::DragFloat("Radius Scale", &emitter.collision.radius_scale, 0.01f, 0.01f, 10.0f);

        auto max_collisions = static_cast<std::int32_t>(emitter.collision.max_collisions_per_particle);
        if (ImGui::DragInt("Max Collisions", &max_collisions, 1.0f, 0, 100)) {
          emitter.collision.max_collisions_per_particle = static_cast<std::uint32_t>(std::max(max_collisions, 0));
          changed = true;
        }

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("0 = unlimited");
        }
      }

      if (emitter.collision.mode == sbx::assets::particle_collision_mode::planes) {
        auto& planes = emitter.collision.planes;

        ImGui::Text("Planes (%zu / %zu)", planes.size(), sbx::assets::collision_max_planes);

        auto removed_plane_index = std::optional<std::size_t>{};

        for (auto plane_index = std::size_t{0u}; plane_index < planes.size(); ++plane_index) {
          ImGui::PushID(static_cast<std::int32_t>(plane_index));

          auto& plane = planes[plane_index];

          auto normal = std::array<std::float_t, 3u>{plane.normal.x(), plane.normal.y(), plane.normal.z()};
          if (draw_vector3_control("Normal", normal, 0.0f, 0.01f).changed) {
            plane.normal = sbx::math::vector3::normalized(sbx::math::vector3{normal[0], normal[1], normal[2]});
            changed = true;
          }

          changed |= ImGui::DragFloat("Distance", &plane.distance, 0.05f, -1000.0f, 1000.0f);

          if (ImGui::SmallButton(ICON_MDI_DELETE " Remove Plane")) {
            removed_plane_index = plane_index;
            changed = true;
          }

          ImGui::PopID();
        }

        if (removed_plane_index) {
          for (auto i = *removed_plane_index; i + 1u < planes.size(); ++i) {
            planes[i] = planes[i + 1u];
          }

          planes.pop_back();
        }

        ImGui::BeginDisabled(planes.size() >= sbx::assets::collision_max_planes);

        if (ImGui::Button(ICON_MDI_PLUS " Add Plane")) {
          planes.push_back(sbx::assets::collision_plane{});
          changed = true;
        }

        ImGui::EndDisabled();
      }

      ImGui::SeparatorText("Sub-Emitters");

      static constexpr auto sub_emitter_event_names = std::array<const char*, 3u>{"Birth", "Death", "Collision"};

      auto& sub_emitters = emitter.sub_emitters;
      auto removed_sub_emitter_index = std::optional<std::size_t>{};

      for (auto sub_emitter_index = std::size_t{0u}; sub_emitter_index < sub_emitters.size(); ++sub_emitter_index) {
        ImGui::PushID(static_cast<std::int32_t>(sub_emitter_index));

        auto& binding = sub_emitters[sub_emitter_index];

        auto event_index = static_cast<std::int32_t>(binding.event);

        if (ImGui::Combo("Event", &event_index, sub_emitter_event_names.data(), static_cast<std::int32_t>(sub_emitter_event_names.size()))) {
          binding.event = static_cast<sbx::assets::sub_emitter_event>(event_index);
          changed = true;
        }

        changed |= draw_property_row("Effect", [&] { return draw_particle_effect_picker(state, "##sub_emitter_effect_picker", binding.effect); });

        changed |= ImGui::SliderFloat("Probability", &binding.probability, 0.0f, 1.0f);
        changed |= ImGui::Checkbox("Inherit Velocity", &binding.inherit_velocity);

        if (ImGui::SmallButton(ICON_MDI_DELETE " Remove Sub-Emitter")) {
          removed_sub_emitter_index = sub_emitter_index;
          changed = true;
        }

        ImGui::Separator();
        ImGui::PopID();
      }

      if (removed_sub_emitter_index) {
        sub_emitters.erase(sub_emitters.begin() + static_cast<std::ptrdiff_t>(*removed_sub_emitter_index));
      }

      if (ImGui::Button(ICON_MDI_PLUS " Add Sub-Emitter")) {
        sub_emitters.push_back(sbx::assets::sub_emitter_binding{});
        changed = true;
      }

      ImGui::SeparatorText("Trail");

      changed |= ImGui::Checkbox("Enabled", &emitter.trail.enabled);

      if (emitter.trail.enabled) {
        changed |= ImGui::DragFloat("Min Vertex Distance", &emitter.trail.min_vertex_distance, 0.005f, 0.001f, 100.0f);
        changed |= ImGui::DragFloat("Trail Lifetime", &emitter.trail.lifetime, 0.01f, 0.01f, 3600.0f);
        changed |= ImGui::DragFloat("Trail Width", &emitter.trail.width, 0.005f, 0.001f, 1000.0f);
        changed |= draw_gradient_editor("Color Over Trail (0 = head, 1 = tail; overrides the particle's own color if it has keys)", emitter.trail.color_over_trail);
        changed |= ImGui::Checkbox("Die With Particle", &emitter.trail.die_with_particle);

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("Off (Unity's default): the trail lingers and fades after its particle dies. On: it vanishes immediately.");
        }
      }

      ImGui::TreePop();
    }

    ImGui::PopID();
  }

  if (removed_index) {
    emitters.erase(emitters.begin() + static_cast<std::ptrdiff_t>(*removed_index));
  }

  if (ImGui::Button(ICON_MDI_PLUS " Add Emitter")) {
    emitters.push_back(sbx::assets::particle_emitter{.name = fmt::format("Emitter {}", emitters.size())});
    changed = true;
  }

  if (changed) {
    // Live preview; Save persists it.
    assets_module.update_particle_effect(_asset_cache.particle_effect, _particle_effect_edit);
  }

  ImGui::Separator();

  if (ImGui::Button(ICON_MDI_CONTENT_SAVE " Save")) {
    assets_module.save_particle_effect(_asset_cache.particle_effect, asset.path);
  }
}

auto inspector_panel::_draw_shader_properties(editor_state& state, std::span<const sbx::assets::shader_property> properties) -> bool {
  auto changed = false;

  for (const auto& property : properties) {
    if (!property.exposed) {
      continue;
    }

    ImGui::PushID(static_cast<std::int32_t>(property.type) * 100 + static_cast<std::int32_t>(property.slot));

    const auto label = property.name.empty() ? fmt::format("Param {}", property.slot) : property.name;

    if (property.type == sbx::assets::shader_property_type::texture_value) {
      // Texture arrays aren't project assets with a picker; Material.SetTexture(string, Texture2DArray) fills them at runtime.
      if (property.is_texture_array) {
        draw_property_row(label.c_str(), [] { ImGui::TextDisabled("Texture array, set from script"); return false; });
      } else if (property.slot < _material_edit.generic_textures.size()) {
        const auto format = property.is_linear ? sbx::graphics::format::r8g8b8a8_unorm : sbx::graphics::format::r8g8b8a8_srgb;
        changed |= draw_property_row(label.c_str(), [&] { return draw_texture_picker(state, "##generic_texture_picker", _material_edit.generic_textures[property.slot], format); });
      }

      ImGui::PopID();
      continue;
    }

    // Values are packed by component, so each one reads and writes only its own floats of generic_params.
    auto value = sbx::assets::shader_property_read(_material_edit.generic_params, property.type, property.slot);
    auto edited = false;

    switch (property.type) {
      case sbx::assets::shader_property_type::float_value: {
        if (property.float_mode == sbx::assets::shader_property_float_mode::slider) {
          edited = ImGui::SliderFloat(label.c_str(), &value.x(), property.slider_range.x(), property.slider_range.y());
        } else {
          edited = ImGui::DragFloat(label.c_str(), &value.x(), 0.01f);
        }
        break;
      }
      case sbx::assets::shader_property_type::vector2_value: {
        auto components = std::array<std::float_t, 2u>{value.x(), value.y()};

        if (draw_vector2_control(label.c_str(), components, 0.0f, 0.01f).changed) {
          value = sbx::math::vector4{components[0], components[1], 0.0f, 0.0f};
          edited = true;
        }
        break;
      }
      case sbx::assets::shader_property_type::vector3_value: {
        auto components = std::array<std::float_t, 3u>{value.x(), value.y(), value.z()};

        if (draw_vector3_control(label.c_str(), components, 0.0f, 0.01f).changed) {
          value = sbx::math::vector4{components[0], components[1], components[2], 0.0f};
          edited = true;
        }
        break;
      }
      case sbx::assets::shader_property_type::vector4_value: {
        auto components = std::array<std::float_t, 4u>{value.x(), value.y(), value.z(), value.w()};

        if (draw_vector4_control(label.c_str(), components, 0.0f, 0.01f).changed) {
          value = sbx::math::vector4{components[0], components[1], components[2], components[3]};
          edited = true;
        }
        break;
      }
      case sbx::assets::shader_property_type::color_value: {
        auto components = std::array<std::float_t, 4u>{value.x(), value.y(), value.z(), value.w()};

        edited = draw_color_edit(label.c_str(), components.data(), 4, property.is_hdr);

        if (edited) {
          value = sbx::math::vector4{components[0], components[1], components[2], components[3]};
        }
        break;
      }
      case sbx::assets::shader_property_type::texture_value:
        break;
    }

    if (edited) {
      sbx::assets::shader_property_write(_material_edit.generic_params, property.type, property.slot, value);
      changed = true;
    }

    ImGui::PopID();
  }

  return changed;
}

auto inspector_panel::_draw_clip_events(const asset_selection& asset) -> void {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto& mesh = _asset_cache.mesh;

  if (!mesh.is_valid() || mesh->animation_clips().empty()) {
    return;
  }

  if (_clip_events_mesh != asset.id) {
    const auto settings = assets_module.import_settings_of(asset.id);
    const auto* options = std::get_if<sbx::assets::mesh_import_options>(&settings);

    _clip_events_edit = options != nullptr ? options->clip_events : std::vector<sbx::assets::animation_clip_events>{};
    _clip_events_mesh = asset.id;
  }

  if (!ImGui::CollapsingHeader(ICON_MDI_TIMELINE " Animation Events")) {
    return;
  }

  auto commit = false;

  for (const auto& clip : mesh->animation_clips()) {
    if (!clip.is_valid() || !clip.is_loaded()) {
      continue;
    }

    const auto& name = clip->name();
    const auto duration = std::max(clip->duration(), 0.0001f);

    auto entry = std::ranges::find(_clip_events_edit, name, &sbx::assets::animation_clip_events::clip_name);
    const auto event_count = entry != _clip_events_edit.end() ? entry->events.size() : std::size_t{0u};

    ImGui::PushID(name.c_str());

    if (!ImGui::TreeNodeEx("##clip", ImGuiTreeNodeFlags_None, "%s (%.2f s, %zu events)", name.c_str(), clip->duration(), event_count)) {
      ImGui::PopID();
      continue;
    }

    const auto add_event = [&](std::float_t time) {
      if (entry == _clip_events_edit.end()) {
        _clip_events_edit.push_back(sbx::assets::animation_clip_events{.clip_name = name});
        entry = std::prev(_clip_events_edit.end());
      }

      entry->events.push_back(sbx::assets::animation_event{.time = time, .name = "Event"});
      commit = true;
    };

    // The clip's timeline: one marker per event; clicking adds an event at that time.
    {
      const auto width = std::max(ImGui::GetContentRegionAvail().x, 50.0f);
      const auto height = ImGui::GetFrameHeight();
      const auto origin = ImGui::GetCursorScreenPos();

      if (ImGui::InvisibleButton("##timeline", ImVec2{width, height})) {
        add_event(std::clamp((ImGui::GetIO().MousePos.x - origin.x) / width, 0.0f, 1.0f) * clip->duration());
      }

      auto* draw_list = ImGui::GetWindowDrawList();

      draw_list->AddRectFilled(origin, ImVec2{origin.x + width, origin.y + height}, IM_COL32(35, 35, 40, 255), 3.0f);

      for (auto tick = 1; tick < 10; ++tick) {
        const auto x = origin.x + width * static_cast<float>(tick) / 10.0f;
        draw_list->AddLine(ImVec2{x, origin.y + height * 0.65f}, ImVec2{x, origin.y + height}, IM_COL32(70, 70, 80, 255));
      }

      if (entry != _clip_events_edit.end()) {
        for (const auto& event : entry->events) {
          const auto x = origin.x + std::clamp(event.time / duration, 0.0f, 1.0f) * width;

          draw_list->AddLine(ImVec2{x, origin.y}, ImVec2{x, origin.y + height}, IM_COL32(255, 190, 60, 255), 2.0f);

          if (ImGui::IsItemHovered() && std::abs(ImGui::GetIO().MousePos.x - x) < 4.0f) {
            ImGui::SetTooltip("%s at %.3f s", event.name.c_str(), event.time);
          }
        }
      }

      if (ImGui::IsItemHovered()) {
        const auto time = std::clamp((ImGui::GetIO().MousePos.x - origin.x) / width, 0.0f, 1.0f) * clip->duration();
        draw_list->AddLine(ImVec2{ImGui::GetIO().MousePos.x, origin.y}, ImVec2{ImGui::GetIO().MousePos.x, origin.y + height}, IM_COL32(255, 255, 255, 90));
        draw_list->AddText(ImVec2{origin.x + 4.0f, origin.y + 2.0f}, IM_COL32(200, 200, 210, 200), fmt::format("{:.2f} s", time).c_str());
      }
    }

    if (entry != _clip_events_edit.end()) {
      auto removed = std::optional<std::size_t>{};

      for (auto index = std::size_t{0u}; index < entry->events.size(); ++index) {
        auto& event = entry->events[index];

        ImGui::PushID(static_cast<int>(index));
        ImGui::SeparatorText(fmt::format("{}##event", event.name.empty() ? "(unnamed)" : event.name).c_str());

        // Staged as they change, saved when each edit finishes, so a drag writes the .meta once.
        draw_text_field("Name", event.name);
        commit |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SliderFloat("Time", &event.time, 0.0f, clip->duration(), "%.3f s");
        commit |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::DragFloat("Float", &event.float_parameter, 0.01f);
        commit |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::DragInt("Int", &event.int_parameter, 0.1f);
        commit |= ImGui::IsItemDeactivatedAfterEdit();
        draw_text_field("String", event.string_parameter);
        commit |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SliderFloat("Min Weight", &event.min_weight, 0.0f, 1.0f);
        commit |= ImGui::IsItemDeactivatedAfterEdit();

        if (ImGui::Button(ICON_MDI_TRASH_CAN " Remove")) {
          removed = index;
        }

        ImGui::PopID();
      }

      if (removed) {
        entry->events.erase(entry->events.begin() + static_cast<std::ptrdiff_t>(*removed));
        commit = true;
      }
    }

    if (ImGui::Button(ICON_MDI_PLUS " Event")) {
      add_event(0.0f);
    }

    ImGui::TreePop();
    ImGui::PopID();
  }

  if (commit) {
    assets_module.set_clip_events(asset.id, _clip_events_edit);
  }
}

} // namespace editor
