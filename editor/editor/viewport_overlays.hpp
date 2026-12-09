// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_VIEWPORT_OVERLAYS_HPP_
#define EDITOR_VIEWPORT_OVERLAYS_HPP_

#include <cmath>

#include <imgui.h>

#include <libsbx/scenes/components.hpp>

#include <libsbx/graphics/resources/sampler.hpp>

#include <editor/editor_state.hpp>

namespace editor {

/**
 * @brief Draws a clickable, always-on-top icon over every light and camera; clicking selects like viewport picking (Ctrl toggles, Shift adds).
 *
 * @param state The editor state.
 * @param viewport_origin Screen-space top-left of the viewport image.
 * @param viewport_size Screen-space size of the viewport image.
 * @param gizmo_capturing_input draw_viewport_gizmo's result this frame; when true, icons still draw but skip hit-testing so the gizmo keeps priority.
 *
 * @return True if the cursor is over an icon, so viewport picking should be skipped.
 */
auto draw_node_icons(editor_state& state, const ImVec2& viewport_origin, const ImVec2& viewport_size, bool gizmo_capturing_input) -> bool;

/**
 * @brief Draws the selected camera's view frustum through the debug_draw accumulator; no widgets, no input.
 *
 * @param state The editor state.
 * @param viewport_size Screen-space size of the viewport image; its aspect ratio shapes the frustum.
 */
auto draw_camera_frustum_gizmo(editor_state& state, const ImVec2& viewport_size) -> void;

/**
 * @brief The width over height a camera renders at: its target texture's, or its viewport rectangle's within the Viewport.
 *
 * @param camera The camera.
 * @param viewport_size Screen-space size of the viewport image.
 *
 * @return The aspect ratio.
 */
[[nodiscard]] auto camera_aspect(const sbx::scenes::camera& camera, const ImVec2& viewport_size) -> std::float_t;

/**
 * @brief Shows what the selected camera sees in the Viewport's bottom-right corner while the camera inset is on, and asks the renderer for that view.
 *
 * @param state The editor state.
 * @param viewport_origin Screen-space top-left of the viewport image.
 * @param viewport_size Screen-space size of the viewport image.
 * @param sampler The sampler the Viewport image is drawn with.
 */
auto draw_camera_inset(editor_state& state, const ImVec2& viewport_origin, const ImVec2& viewport_size, const sbx::graphics::sampler& sampler) -> void;

/**
 * @brief Debug-draws the selected node's volumes: a decal's projection box, a fog volume's shape, a reflection probe's box and blend region.
 *
 * @param state The editor state.
 */
auto draw_volume_gizmos(editor_state& state) -> void;

/** @brief Wire spheres at the selected spatial audio source's min (full volume) and max distance. */
auto draw_audio_source_gizmo(editor_state& state) -> void;

/**
 * @brief The selected animator's IK chains (two bones each, green with foot placement) and, while scripts drive them, their goals, hints and look-at line.
 *
 * @param state The editor state.
 */
auto draw_animator_ik_gizmo(editor_state& state) -> void;

/** @brief The selected character controller's capsule. */
auto draw_character_controller_gizmo(editor_state& state) -> void;

} // namespace editor

#endif // EDITOR_VIEWPORT_OVERLAYS_HPP_
