// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_VIEW_HPP_
#define LIBSBX_SCENES_VIEW_HPP_

#include <cmath>
#include <optional>

#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/scenes/post_process.hpp>

namespace sbx::scenes {

/** @brief The camera a frame is rendered with, resolved from a scene camera or an override such as the editor's fly camera. */
struct camera_data {
  math::matrix4x4 view{math::matrix4x4::identity};
  math::vector3 position{0.0f, 0.0f, 0.0f};
  std::float_t fov_degrees{60.0f};
  std::float_t near_plane{0.1f};
  std::float_t far_plane{1000.0f};
  post_process_settings post_process{};
  bool is_active{false};
}; // struct camera_data

/**
 * @brief Where and through which camera the scene is viewed. Main thread only.
 *
 * The editor sets the viewport and the camera override; the renderer resolves target_extent once per frame, before it hands the frame to the render thread.
 */
struct view_state {
  math::vector2u viewport_extent{0u, 0u}; // the editor's Viewport panel size, or {0, 0} for the swapchain extent
  math::vector2 viewport_offset{0.0f, 0.0f}; // the viewport's top-left corner in window space; mouse input is window space, UI is viewport space
  math::vector2u target_extent{0u, 0u}; // the extent the last prepared frame renders at; {0, 0} before the first frame
  std::optional<camera_data> camera_override{}; // e.g. the editor's fly camera; the environment and skybox still come from the scene's active camera
}; // struct view_state

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_VIEW_HPP_
