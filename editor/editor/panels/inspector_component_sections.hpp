// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_PANELS_INSPECTOR_COMPONENT_SECTIONS_HPP_
#define EDITOR_PANELS_INSPECTOR_COMPONENT_SECTIONS_HPP_

#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scene.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <editor/editor_state.hpp>

namespace editor {

// One draw_*_section per component type: a collapsing header whose close button removes the component, then its fields. Called through component_entries().
auto draw_camera_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_mesh_renderer_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;

/** @brief The Instanced Mesh Renderer section: mesh, optional material override, LOD bias, instance count, Clear and Populate. */
auto draw_instanced_mesh_renderer_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_animator_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;

/** @brief The Bone Attachment section: a joint picked from the parent's skinned mesh skeleton. */
auto draw_bone_attachment_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_directional_light_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_point_light_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_character_controller_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_audio_source_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_audio_listener_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_spot_light_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_decal_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_reflection_probe_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_world_environment_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_particle_effect_instance_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_rigidbody_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_nav_agent_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;

auto draw_nav_area_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;

auto draw_nav_area_volume_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;

auto draw_shape_collider_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_mesh_collider_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_canvas_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_canvas_scaler_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_rect_transform_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_ui_image_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_ui_text_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_layout_element_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_horizontal_layout_group_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_vertical_layout_group_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_grid_layout_group_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_ui_toggle_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_ui_slider_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;
auto draw_ui_scroll_rect_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void;

/**
 * @brief Draws the Populate Surface window that an Instanced Mesh Renderer's "Populate..." button opens, if it is open.
 *
 * Drawn every frame by the inspector rather than inside the component's section, so it stays open while another node is selected, such as when one is dragged in from the Hierarchy.
 *
 * @param state The editor state.
 */
auto draw_populate_surface_window(editor_state& state) -> void;

} // namespace editor

#endif // EDITOR_PANELS_INSPECTOR_COMPONENT_SECTIONS_HPP_
