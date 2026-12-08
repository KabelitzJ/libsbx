// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/editor_camera.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

#include <yaml-cpp/yaml.h>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/angle.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/platform/input.hpp>

namespace editor {

// The perspective image's half height at distance 1, whatever the camera's current projection.
auto tan_half_fov(const sbx::scenes::camera& camera) -> std::float_t {
  return std::tan(sbx::math::to_radians(sbx::math::degree{camera.fov_degrees}).value() * 0.5f);
}

// update() rebuilds the rotation from _yaw/_pitch, so re-derive them after anything sets the rotation directly (loading, the view gizmo). Inverts forward = Ry(yaw) * Rx(pitch) * (0,0,-1).
auto editor_camera::_sync_angles_from_rotation() -> void {
  const auto forward = _transform.rotation * sbx::math::vector3{0.0f, 0.0f, -1.0f};

  _pitch = std::asin(std::clamp(forward.y(), -1.0f, 1.0f));
  _yaw = std::atan2(-forward.x(), -forward.z());
}

auto editor_camera::update() -> void {
  _sync_angles_from_rotation();

  const auto delta_time = sbx::core::engine::delta_time();

  const auto mouse = sbx::platform::input::mouse_position();

  if (sbx::platform::input::is_mouse_button_pressed(sbx::platform::mouse_button::right)) {
    _is_looking = true;
    _last_mouse = mouse; // no delta on the first look frame
  }

  if (sbx::platform::input::is_mouse_button_released(sbx::platform::mouse_button::right)) {
    _is_looking = false;
  }

  if (_is_looking) {
    const auto delta = mouse - _last_mouse;
    _last_mouse = mouse;

    if (delta.x() != 0.0f || delta.y() != 0.0f) {
      set_projection(sbx::scenes::camera_projection::perspective);
    }

    _yaw -= static_cast<std::float_t>(delta.x()) * _look_sensitivity;
    _pitch -= static_cast<std::float_t>(delta.y()) * _look_sensitivity;

    const auto limit = sbx::math::to_radians(sbx::math::degree{89.0f}).value();
    _pitch = std::clamp(_pitch, -limit, limit);
  }

  const auto yaw_rotation = sbx::math::quaternion{sbx::math::vector3{0.0f, 1.0f, 0.0f}, sbx::math::angle{sbx::math::radian{_yaw}}};
  const auto pitch_rotation = sbx::math::quaternion{sbx::math::vector3{1.0f, 0.0f, 0.0f}, sbx::math::angle{sbx::math::radian{_pitch}}};
  const auto rotation = yaw_rotation * pitch_rotation;

  const auto forward = rotation * sbx::math::vector3{0.0f, 0.0f, -1.0f};
  const auto right = rotation * sbx::math::vector3{1.0f, 0.0f, 0.0f};
  const auto up = sbx::math::vector3{0.0f, 1.0f, 0.0f};

  auto direction = sbx::math::vector3{0.0f, 0.0f, 0.0f};

  if (sbx::platform::input::is_key_down(sbx::platform::key::w)) { direction += forward; }
  if (sbx::platform::input::is_key_down(sbx::platform::key::s)) { direction -= forward; }
  if (sbx::platform::input::is_key_down(sbx::platform::key::d)) { direction += right; }
  if (sbx::platform::input::is_key_down(sbx::platform::key::a)) { direction -= right; }
  if (sbx::platform::input::is_key_down(sbx::platform::key::e)) { direction += up; }
  if (sbx::platform::input::is_key_down(sbx::platform::key::q)) { direction -= up; }

  auto speed = _move_speed;

  if (sbx::platform::input::is_key_down(sbx::platform::key::left_shift)) {
    speed *= 4.0f;
  }

  if (direction.length_squared() > 0.0f) {
    auto motion = sbx::math::vector3::normalized(direction) * speed * delta_time.value();

    // Distance doesn't change an orthographic image, so the forward part zooms by what it would show in perspective at the pivot.
    if (_params.projection == sbx::scenes::camera_projection::orthographic) {
      const auto forward_motion = sbx::math::vector3::dot(motion, forward);

      motion -= forward * forward_motion;
      _params.orthographic_size = std::max(_params.orthographic_size - forward_motion * tan_half_fov(_params), 0.01f);
    }

    _transform.position += motion;
  }

  _transform.rotation = rotation;
}

auto editor_camera::set_projection(sbx::scenes::camera_projection projection) -> void {
  if (_params.projection == projection) {
    return;
  }

  if (projection == sbx::scenes::camera_projection::orthographic) {
    _params.orthographic_size = tan_half_fov(_params) * std::max(_transform.position.length(), 1.0f);
  } else {
    // Back to perspective at the distance that shows the same height.
    const auto forward = _transform.rotation * sbx::math::vector3{0.0f, 0.0f, -1.0f};
    const auto distance = _params.orthographic_size / tan_half_fov(_params);
    const auto pivot = _transform.position + forward * std::max(_transform.position.length(), 1.0f);

    _transform.position = pivot - forward * distance;
  }

  _params.projection = projection;
}

auto editor_camera::to_camera_data() const -> sbx::scenes::camera_data {
  const auto world = world_matrix();

  return sbx::scenes::make_camera_data(_params, world, sbx::math::matrix4x4::inverted(world));
}

auto editor_camera::load(const std::filesystem::path& path) -> editor_camera {
  auto result = editor_camera{};

  if (!std::filesystem::exists(path)) {
    return result;
  }

  const auto root = YAML::LoadFile(path.string());

  if (root["position"]) {
    result._transform.position = root["position"].as<sbx::math::vector3>();
  }

  if (root["rotation"]) {
    result._transform.rotation = root["rotation"].as<sbx::math::quaternion>();
  }

  if (root["fov_degrees"]) {
    result._params.fov_degrees = root["fov_degrees"].as<std::float_t>();
  }

  if (root["near_plane"]) {
    result._params.near_plane = root["near_plane"].as<std::float_t>();
  }

  if (root["far_plane"]) {
    result._params.far_plane = root["far_plane"].as<std::float_t>();
  }

  if (root["orthographic"] && root["orthographic"].as<bool>()) {
    result._params.projection = sbx::scenes::camera_projection::orthographic;
  }

  if (root["orthographic_size"]) {
    result._params.orthographic_size = root["orthographic_size"].as<std::float_t>();
  }

  if (root["exposure"]) {
    result._params.post_process.exposure = root["exposure"].as<std::float_t>();
  }

  if (root["move_speed"]) {
    result._move_speed = root["move_speed"].as<std::float_t>();
  }

  if (root["look_sensitivity"]) {
    result._look_sensitivity = root["look_sensitivity"].as<std::float_t>();
  }

  return result;
}

auto editor_camera::save(const std::filesystem::path& path) const -> void {
  auto root = YAML::Node{};

  root["position"] = _transform.position;
  root["rotation"] = _transform.rotation;
  root["fov_degrees"] = _params.fov_degrees;
  root["near_plane"] = _params.near_plane;
  root["far_plane"] = _params.far_plane;
  root["orthographic"] = _params.projection == sbx::scenes::camera_projection::orthographic;
  root["orthographic_size"] = _params.orthographic_size;
  root["exposure"] = _params.post_process.exposure;
  root["move_speed"] = _move_speed;
  root["look_sensitivity"] = _look_sensitivity;

  if (!path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path());
  }

  auto out = std::ofstream{path};
  out << root;
}

} // namespace editor
