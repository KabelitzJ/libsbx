// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_VIEW_HPP_
#define LIBSBX_SCENES_VIEW_HPP_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include <libsbx/math/angle.hpp>
#include <libsbx/math/color.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/uuid.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/post_process.hpp>

namespace sbx::scenes {

/** @brief The camera a frame is rendered with, resolved from a scene camera or an override such as the editor's fly camera. */
struct camera_data {
  math::matrix4x4 view{math::matrix4x4::identity};
  math::vector3 position{0.0f, 0.0f, 0.0f};
  camera_projection projection{camera_projection::perspective};
  std::float_t fov_degrees{60.0f};
  std::float_t orthographic_size{5.0f};
  std::float_t near_plane{0.1f};
  std::float_t far_plane{1000.0f};
  layer_mask culling_mask{};
  bool render_shadows{true};
  camera_clear_mode clear_mode{camera_clear_mode::environment};
  math::color background_color{0.05f, 0.05f, 0.08f, 1.0f};
  math::vector4 viewport{0.0f, 0.0f, 1.0f, 1.0f};
  post_process_settings post_process{};
  bool is_active{false};
}; // struct camera_data

/**
 * @brief The 31-bit key a camera node's view is told apart by on the GPU, where canvases bound to it compare against it.
 *
 * @param id The camera node's id.
 *
 * @return The low 31 bits of the id.
 */
[[nodiscard]] inline auto camera_key(const math::uuid& id) -> std::uint32_t {
  return static_cast<std::uint32_t>(id.value()) & 0x7FFFFFFFu;
}

/** @brief A rectangle of whole pixels. */
struct pixel_rect {
  math::vector2u offset{0u, 0u};
  math::vector2u extent{0u, 0u};
}; // struct pixel_rect

/**
 * @brief The pixels a normalized viewport rectangle covers in a target, clipped to the target.
 *
 * @param viewport The normalized rectangle: x, y from the top left, then width and height.
 * @param extent The target's size in pixels.
 *
 * @return The covered pixels; the extent is zero when the rectangle lies outside the target.
 */
[[nodiscard]] inline auto viewport_pixel_rect(const math::vector4& viewport, const math::vector2u extent) -> pixel_rect {
  const auto to_pixel = [](std::float_t normalized, std::uint32_t size) -> std::uint32_t {
    const auto scaled = std::round(normalized * static_cast<std::float_t>(size));

    return static_cast<std::uint32_t>(std::clamp(scaled, 0.0f, static_cast<std::float_t>(size)));
  };

  const auto left = to_pixel(viewport.x(), extent.x());
  const auto top = to_pixel(viewport.y(), extent.y());
  const auto right = to_pixel(viewport.x() + viewport.z(), extent.x());
  const auto bottom = to_pixel(viewport.y() + viewport.w(), extent.y());

  return pixel_rect{math::vector2u{left, top}, math::vector2u{std::max(right, left) - left, std::max(bottom, top) - top}};
}

/**
 * @brief The projection matrix of a camera: right-handed, zero-to-one depth, with Vulkan's y flip.
 *
 * @tparam Camera scenes::camera or camera_data.
 *
 * @param camera The camera.
 * @param aspect The target's width over its height.
 *
 * @return The projection matrix.
 */
template<typename Camera>
[[nodiscard]] auto projection_matrix(const Camera& camera, std::float_t aspect) -> math::matrix4x4 {
  if (camera.projection == camera_projection::orthographic) {
    const auto half_height = camera.orthographic_size;
    const auto half_width = half_height * aspect;

    return math::matrix4x4::orthographic(-half_width, half_width, -half_height, half_height, camera.near_plane, camera.far_plane);
  }

  return math::matrix4x4::perspective(math::degree{camera.fov_degrees}, aspect, camera.near_plane, camera.far_plane);
}

/**
 * @brief Half the visible height of a camera's image at a distance in front of it.
 *
 * @tparam Camera scenes::camera or camera_data.
 *
 * @param camera The camera.
 * @param distance The distance along the view direction.
 *
 * @return The half height in world units; an orthographic camera's is the same at every distance.
 */
template<typename Camera>
[[nodiscard]] auto half_height_at(const Camera& camera, std::float_t distance) -> std::float_t {
  if (camera.projection == camera_projection::orthographic) {
    return camera.orthographic_size;
  }

  return distance * std::tan(math::to_radians(math::degree{camera.fov_degrees}).value() * 0.5f);
}

/**
 * @brief The camera data a camera component renders with.
 *
 * @param camera The camera component.
 * @param world The camera's world matrix.
 * @param view The inverse of @p world.
 *
 * @return The camera data, active.
 */
[[nodiscard]] inline auto make_camera_data(const camera& camera, const math::matrix4x4& world, const math::matrix4x4& view) -> camera_data {
  auto data = camera_data{};

  data.view = view;
  data.position = math::vector3{world[3]};
  data.projection = camera.projection;
  data.fov_degrees = camera.fov_degrees;
  data.orthographic_size = camera.orthographic_size;
  data.near_plane = camera.near_plane;
  data.far_plane = camera.far_plane;
  data.culling_mask = camera.culling_mask;
  data.render_shadows = camera.render_shadows;
  data.clear_mode = camera.clear_mode;
  data.background_color = camera.background_color;
  data.viewport = camera.viewport;
  data.post_process = camera.post_process;
  data.is_active = true;

  return data;
}

/**
 * @brief Where and through which camera the scene is viewed. Main thread only.
 *
 * The editor sets the viewport and the camera override; the renderer resolves target_extent once per frame, before it hands the frame to the render thread.
 */
struct view_state {
  math::vector2u viewport_extent{0u, 0u}; // the editor's Viewport panel size, or {0, 0} for the swapchain extent
  math::vector2 viewport_offset{0.0f, 0.0f}; // the viewport's top-left corner in window space; mouse input is window space, UI is viewport space
  math::vector2u target_extent{0u, 0u}; // the screen extent the last prepared frame renders at, which camera viewports divide; {0, 0} before the first frame
  std::optional<camera_data> camera_override{}; // e.g. the editor's fly camera; the environment and post processing still come from the scene's active camera
  math::uuid inset_camera{math::uuid::nil()}; // a scene camera also rendered off screen beside the override, e.g. the editor's camera inset; nil for none
  math::vector2u inset_extent{0u, 0u}; // the size inset_camera renders at
}; // struct view_state

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_VIEW_HPP_
