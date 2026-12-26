// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_PANELS_INSPECTOR_ASSET_PICKERS_HPP_
#define EDITOR_PANELS_INSPECTOR_ASSET_PICKERS_HPP_

#include <cmath>
#include <functional>

#include <libsbx/math/uuid.hpp>

#include <libsbx/graphics/types.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/material.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/animation_graph.hpp>
#include <libsbx/assets/shader_graph.hpp>
#include <libsbx/assets/font.hpp>

#include <libsbx/render/ui/widgets/asset_picker.hpp>

#include <editor/editor_state.hpp>

namespace editor {

/** @brief Converts a uuid to an asset picker item; built-in primitives have no manifest path, so they show their name. */
auto to_picker_item(const sbx::math::uuid& id) -> sbx::render::asset_picker_item;

/**
 * @brief A material picker with an optional "Reset to Mesh Default" and a button to edit the material. allow_none offers "(None)", for optional script fields.
 *
 * A preview_size of two rows or more switches to the large layout; extra_buttons are drawn in the picker's button row.
 */
auto draw_material_picker(editor_state& state, const char* popup_id, sbx::assets::material_handle& slot, const sbx::assets::material_handle& mesh_default = {}, bool allow_none = false, std::float_t preview_size = 0.0f, std::function<void()> extra_buttons = {}) -> bool;

/** @brief Forks a material into a new .material next to the mesh (or the assets root for a nil mesh_id), so edits don't affect other users of the original. */
auto extract_material_to_asset(const sbx::assets::material_handle& source, const sbx::math::uuid& mesh_id) -> sbx::assets::material_handle;

/**
 * @brief A texture picker with real thumbnails, listing render textures beside textures.
 *
 * @param state The editor state.
 * @param popup_id The picker popup's ImGui id.
 * @param slot The picked texture.
 * @param format The format a picked texture loads in, following load_material's per-slot convention (sRGB for albedo/emissive, unorm otherwise).
 * @param render_textures_only Lists only render textures, for a camera's target.
 *
 * @return Whether the slot changed.
 */
auto draw_texture_picker(editor_state& state, const char* popup_id, sbx::assets::texture2d_handle& slot, sbx::graphics::format format, bool render_textures_only = false) -> bool;

/**
 * @brief Switches a texture's import type to Data and reimports it, unless it is Data already; anything but a texture is left alone.
 *
 * An impostor's normal atlas needs it: as a normal map its mips would be renormalized and its blue channel dropped by the compression.
 *
 * @param id The texture's id.
 */
auto import_as_data(const sbx::math::uuid& id) -> void;

/** @brief A font picker for ui_text::font. */
auto draw_font_picker(editor_state& state, const char* popup_id, sbx::assets::font_handle& slot) -> bool;

/** @brief An audio clip picker with a button that auditions the clip through audio_module::preview. */
auto draw_audio_clip_picker(editor_state& state, const char* popup_id, sbx::assets::audio_clip_handle& slot) -> bool;

/** @brief A mesh picker for mesh_renderer.mesh. The caller clears the materials on change so they reseed from the new mesh. */
auto draw_mesh_picker(editor_state& state, const char* popup_id, sbx::assets::mesh_handle& slot, std::float_t preview_size = 0.0f) -> bool;

/** @brief A particle effect picker with a button to edit the effect. */
auto draw_particle_effect_picker(editor_state& state, const char* popup_id, sbx::assets::particle_effect_handle& slot) -> bool;

/** @brief An animation graph picker; preview_mesh_id (nil if unknown) lets the graph editor list the mesh's real clip names. */
auto draw_animation_graph_picker(editor_state& state, const char* popup_id, sbx::assets::animation_graph_handle& slot, sbx::math::uuid preview_mesh_id) -> bool;

/** @brief An environment map (.hdr) picker for world_environment::sky.environment. */
auto draw_environment_map_picker(editor_state& state, const char* popup_id, sbx::assets::environment_map_handle& slot) -> bool;

/** @brief A custom material's shader picker listing shader graphs and `.slang` shaders, with a button that opens a graph in the graph editor. */
auto draw_shader_picker(editor_state& state, const char* popup_id, sbx::assets::material_shader& slot) -> bool;

} // namespace editor

#endif // EDITOR_PANELS_INSPECTOR_ASSET_PICKERS_HPP_
