// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/inspector_asset_pickers.hpp>

#include <filesystem>
#include <variant>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/assets/primitive_meshes.hpp>

#include <libsbx/audio/audio_module.hpp>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <editor/widgets/asset_path.hpp>

namespace editor {

auto to_picker_item(const sbx::math::uuid& id) -> sbx::render::asset_picker_item {
  if (id == sbx::math::uuid::nil()) {
    return {};
  }

  if (const auto kind = sbx::assets::primitive_mesh_kind_of(id); kind.has_value()) {
    return sbx::render::asset_picker_item{id, std::filesystem::path{sbx::assets::primitive_mesh_name(*kind)}};
  }

  return sbx::render::asset_picker_item{id, relative_asset_path(id)};
}

auto thumbnail_provider(editor_state& state, sbx::assets::asset_type type) -> std::function<std::optional<ImTextureID>(const sbx::math::uuid&)> {
  if (state.thumbnails == nullptr) {
    return {};
  }

  return [thumbnails = state.thumbnails, type](const sbx::math::uuid& id) mutable { return thumbnails->get(id, type); };
}

auto draw_material_picker(editor_state& state, const char* popup_id, sbx::assets::material_handle& slot, const sbx::assets::material_handle& mesh_default, bool allow_none, std::float_t preview_size, std::function<void()> extra_buttons) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};
  const auto default_item = mesh_default.is_valid() ? to_picker_item(mesh_default->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::material,
    .allow_none = allow_none,
    .show_edit_button = true,
    .show_reveal_button = true,
    .thumbnail = thumbnail_provider(state, sbx::assets::asset_type::material),
    .preview_size = preview_size,
    .width = ImGui::CalcItemWidth(),
    .extra_buttons = extra_buttons,
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, default_item, options);

  if (result.cleared) {
    slot = sbx::assets::material_handle{};
  } else if (result.reset_to_default) {
    slot = mesh_default;
  } else if (result.changed) {
    // load_material resolves the path and reuses the existing uuid; import(relative) would mint a broken second one.
    slot = assets_module.load_material(result.picked.path);
  }

  if (result.edit_requested && slot.is_valid()) {
    state.select_asset(slot->id(), relative_asset_path(slot->id()), sbx::assets::asset_type::material);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto extract_material_to_asset(const sbx::assets::material_handle& source, const sbx::math::uuid& mesh_id) -> sbx::assets::material_handle {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  auto& project = sbx::core::engine::project();

  const auto directory = relative_asset_path(mesh_id).parent_path();

  auto info = sbx::assets::material::create_info{};
  info.name = source->name();
  info.base_color_factor = source->base_color_factor();
  info.emissive_factor = source->emissive_factor();
  info.metallic_factor = source->metallic_factor();
  info.roughness_factor = source->roughness_factor();
  info.alpha = source->alpha();
  info.alpha_cutoff = source->alpha_cutoff();
  info.is_double_sided = source->is_double_sided();
  info.casts_shadow = source->casts_shadow();
  info.receives_shadow = source->receives_shadow();
  info.use_vertex_color = source->use_vertex_color();
  info.flip_back_face_normals = source->flip_back_face_normals();
  info.specular_strength = source->specular_strength();
  info.uv1_slots = source->uv1_slots();
  info.normal_scale = source->normal_scale();
  info.occlusion_strength = source->occlusion_strength();
  info.emissive_strength = source->emissive_strength();
  info.ior = source->ior();
  info.uv0_tiling = source->uv0_tiling();
  info.uv0_offset = source->uv0_offset();
  info.uv1_tiling = source->uv1_tiling();
  info.uv1_offset = source->uv1_offset();
  info.albedo = source->albedo();
  info.normal = source->normal();
  info.metallic_roughness = source->metallic_roughness();
  info.occlusion = source->occlusion();
  info.emissive = source->emissive();

  auto file_name = info.name + ".material";
  auto suffix = 1;

  while (std::filesystem::exists(project.assets_directory() / directory / file_name)) {
    file_name = fmt::format("{} {}.material", info.name, suffix++);
  }

  auto handle = assets_module.create_material(info);
  assets_module.save_material(handle, directory / file_name);

  return handle;
}

auto draw_texture_picker(editor_state& state, const char* popup_id, sbx::assets::texture2d_handle& slot, sbx::graphics::format format, bool render_textures_only) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = render_textures_only ? sbx::assets::asset_type::render_texture : sbx::assets::asset_type::texture,
    .alternate_kind = render_textures_only ? sbx::assets::asset_type::unknown : sbx::assets::asset_type::render_texture,
    .allow_none = true,
    .show_reveal_button = true,
    .load_format = format,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::texture2d_handle{};
  } else if (result.changed) {
    slot = assets_module.load_texture(result.picked.path, format);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto import_as_data(const sbx::math::uuid& id) -> void {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  auto settings = assets_module.import_settings_of(id);

  if (auto* texture = std::get_if<sbx::assets::texture_import_settings>(&settings); texture != nullptr && texture->type != sbx::assets::texture_type::data) {
    texture->type = sbx::assets::texture_type::data;
    assets_module.set_import_settings(id, settings);
    assets_module.reimport(id);
  }
}

auto draw_font_picker(editor_state& state, const char* popup_id, sbx::assets::font_handle& slot) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::font,
    .allow_none = true,
    .show_reveal_button = true,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::font_handle{};
  } else if (result.changed) {
    slot = assets_module.load_font(result.picked.path);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto draw_audio_clip_picker(editor_state& state, const char* popup_id, sbx::assets::audio_clip_handle& slot) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();
  auto& audio_module = sbx::core::engine::get_module<sbx::audio::audio_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::audio_clip,
    .allow_none = true,
    .show_reveal_button = true,
    .width = ImGui::CalcItemWidth(),
    .extra_buttons = [&] {
      ImGui::BeginDisabled(!slot.is_valid());

      if (audio_module.is_previewing()) {
        if (ImGui::Button(ICON_MDI_STOP)) {
          audio_module.stop_preview();
        }

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("Stop preview");
        }
      } else {
        if (ImGui::Button(ICON_MDI_PLAY)) {
          audio_module.preview(slot);
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
          ImGui::SetTooltip("Preview clip");
        }
      }

      ImGui::EndDisabled();
    },
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::audio_clip_handle{};
  } else if (result.changed) {
    slot = assets_module.load_audio_clip(result.picked.path);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto draw_mesh_picker(editor_state& state, const char* popup_id, sbx::assets::mesh_handle& slot, std::float_t preview_size) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  // "(None)" like every other optional asset field: a mesh renderer without a mesh draws nothing.
  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::mesh,
    .allow_none = true,
    .show_edit_button = true,
    .show_reveal_button = true,
    .show_builtin_primitives = true,
    .thumbnail = thumbnail_provider(state, sbx::assets::asset_type::mesh),
    .preview_size = preview_size,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::mesh_handle{};
  } else if (result.changed) {
    slot = result.picked.id != sbx::math::uuid::nil() ? assets_module.load_mesh(result.picked.id) : assets_module.load_mesh(result.picked.path);
  }

  if (result.edit_requested && slot.is_valid() && !sbx::assets::primitive_mesh_kind_of(slot->id()).has_value()) {
    state.select_asset(slot->id(), relative_asset_path(slot->id()), sbx::assets::asset_type::mesh);
  }

  if (result.reveal_requested && slot.is_valid() && !sbx::assets::primitive_mesh_kind_of(slot->id()).has_value()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto draw_particle_effect_picker(editor_state& state, const char* popup_id, sbx::assets::particle_effect_handle& slot) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::particle_effect,
    .allow_none = true,
    .show_edit_button = true,
    .show_reveal_button = true,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::particle_effect_handle{};
  } else if (result.changed) {
    slot = assets_module.load_particle_effect(result.picked.path);
  }

  if (result.edit_requested && slot.is_valid()) {
    state.select_asset(slot->id(), relative_asset_path(slot->id()), sbx::assets::asset_type::particle_effect);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto draw_animation_graph_picker(editor_state& state, const char* popup_id, sbx::assets::animation_graph_handle& slot, sbx::math::uuid preview_mesh_id) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::animation_graph,
    .allow_none = true,
    .show_edit_button = true,
    .show_reveal_button = true,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::animation_graph_handle{};
  } else if (result.changed) {
    slot = assets_module.load_animation_graph(result.picked.path);
  }

  if (result.edit_requested && slot.is_valid()) {
    // Opens the graph editor directly, since assigning a graph usually means building it next.
    state.request_open_animation_graph_editor(slot->id(), relative_asset_path(slot->id()), preview_mesh_id);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto draw_environment_map_picker(editor_state& state, const char* popup_id, sbx::assets::environment_map_handle& slot) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto current = slot.is_valid() ? to_picker_item(slot->id()) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::environment_map,
    .allow_none = true,
    .show_reveal_button = true,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = sbx::assets::environment_map_handle{};
  } else if (result.changed) {
    slot = assets_module.load_environment_map(result.picked.path);
  }

  if (result.reveal_requested && slot.is_valid()) {
    state.request_reveal_in_browser(relative_asset_path(slot->id()));
  }

  return result.changed;
}

auto draw_shader_picker(editor_state& state, const char* popup_id, sbx::assets::material_shader& slot) -> bool {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto* graph = std::get_if<sbx::assets::shader_graph_handle>(&slot);
  const auto* code = std::get_if<sbx::assets::shader_handle>(&slot);

  auto current_id = sbx::math::uuid::nil();

  if (graph != nullptr && graph->is_valid()) {
    current_id = (*graph)->id();
  } else if (code != nullptr && code->is_valid()) {
    current_id = (*code)->id();
  }

  const auto current = current_id != sbx::math::uuid::nil() ? to_picker_item(current_id) : sbx::render::asset_picker_item{};

  const auto options = sbx::render::asset_picker_options{
    .kind = sbx::assets::asset_type::shader_graph,
    .alternate_kind = sbx::assets::asset_type::shader,
    .allow_none = true,
    .show_edit_button = graph != nullptr && graph->is_valid(),
    .show_reveal_button = true,
    .width = ImGui::CalcItemWidth(),
  };

  const auto result = sbx::render::draw_asset_picker(popup_id, current, {}, options);

  if (result.cleared) {
    slot = std::monostate{};
  } else if (result.changed) {
    if (sbx::assets::asset_type_of(result.picked.path) == sbx::assets::asset_type::shader_graph) {
      slot = assets_module.load_shader_graph(result.picked.path);
    } else {
      slot = assets_module.load_shader(result.picked.path);
    }
  }

  if (result.edit_requested && graph != nullptr && graph->is_valid()) {
    state.request_open_shader_graph_editor((*graph)->id(), relative_asset_path((*graph)->id()));
  }

  if (result.reveal_requested && current_id != sbx::math::uuid::nil()) {
    state.request_reveal_in_browser(relative_asset_path(current_id));
  }

  return result.changed;
}

} // namespace editor
