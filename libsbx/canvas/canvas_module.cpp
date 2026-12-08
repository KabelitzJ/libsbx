// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/canvas_module.hpp>

#include <algorithm>
#include <limits>
#include <optional>
#include <cmath>
#include <utility>
#include <vector>

#include <libsbx/utility/profiler.hpp>

#include <libsbx/input/input_module.hpp>

#include <libsbx/platform/input.hpp>
#include <libsbx/platform/mouse_button.hpp>
#include <libsbx/platform/window.hpp>

#include <libsbx/math/ray.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/matrix_cast.hpp>
#include <libsbx/math/constants.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/view.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/canvas/component_registration.hpp>

namespace sbx::canvas {

auto has_game_input() -> bool {
  const auto& input_module = core::engine::get_module<input::input_module>();

  return input_module.is_game_input_enabled();
}

auto is_left_pressed() -> bool {
  return has_game_input() && platform::input::is_mouse_button_pressed(platform::mouse_button::left);
}

auto is_left_released() -> bool {
  return has_game_input() && platform::input::is_mouse_button_released(platform::mouse_button::left);
}

auto game_scroll_delta() -> math::vector2 {
  return has_game_input() ? platform::input::scroll_delta() : math::vector2{};
}

canvas_module::canvas_module() {
  sbx::canvas::register_components(core::engine::get_module<scenes::scenes_module>().components());
}

auto canvas_module::update() -> void {
  SBX_PROFILE_SCOPE("canvas_module::update");

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto& assets_module = core::engine::get_module<assets::assets_module>();
  const auto& scene_view = scenes_module.view();

  if (&scene != _last_scene) {
    _text_shape_cache.clear();
    _last_scene = &scene;
  } else {
    for (auto entry = _text_shape_cache.begin(); entry != _text_shape_cache.end();) {
      if (!scene.find(entry->first).is_valid()) {
        entry = _text_shape_cache.erase(entry);
      } else {
        ++entry;
      }
    }
  }

  const auto screen_size = math::vector2{static_cast<std::float_t>(scene_view.target_extent.x()), static_cast<std::float_t>(scene_view.target_extent.y())};
  const auto mouse_position = platform::input::mouse_position() - scene_view.viewport_offset;
  const auto white_texture_index = assets_module.white_texture()->index();

  _draw_list.clear();
  _wants_pointer_capture = false;

  for (auto&& [entity, button] : scene.query<ui_button>().each()) {
    button.was_clicked = false;
  }

  _selectables.clear();
  _is_focus_claimed = false;

  auto canvases = std::vector<std::pair<scenes::node, canvas>>{};

  for (auto&& [entity, root] : scene.query<canvas>(ecs::exclude<scenes::inactive>).each()) {
    canvases.emplace_back(scene.node_of(entity), root);
  }

  std::sort(canvases.begin(), canvases.end(), [](const auto& lhs, const auto& rhs) { return lhs.second.sort_order < rhs.second.sort_order; });

  for (const auto& [node, root] : canvases) {
    if (root.mode != render_mode::screen_space_overlay) {
      continue;
    }

    if (!node.has_component<scenes::relationship>()) {
      continue;
    }

    auto scale_factor = 1.0f;
    auto virtual_size = screen_size;

    if (node.has_component<canvas_scaler>()) {
      const auto& scaler = node.get_component<canvas_scaler>();

      if (scaler.mode == canvas_scale_mode::scale_with_screen_size && scaler.reference_resolution.x() > 0.0f && scaler.reference_resolution.y() > 0.0f) {
        const auto log_width = std::log2(screen_size.x() / scaler.reference_resolution.x());
        const auto log_height = std::log2(screen_size.y() / scaler.reference_resolution.y());
        const auto blended = log_width + (log_height - log_width) * scaler.match_width_or_height;

        scale_factor = std::pow(2.0f, blended);
        virtual_size = screen_size / scale_factor;
      }
    }

    const auto root_rect = resolved_rect{math::vector2{0.0f, 0.0f}, virtual_size};
    const auto virtual_mouse_position = mouse_position / scale_factor;
    const auto root_state = canvas_inherited_state{1.0f, true, true, math::vector4{0.0f, 0.0f, screen_size.x(), screen_size.y()}};

    for (const auto child_entity : node.get_component<scenes::relationship>().children) {
      _visit(scene, scene.node_of(child_entity), root_rect, root_state, screen_size, virtual_mouse_position, white_texture_index, scale_factor, nullptr, nullptr, true);
    }
  }

  for (auto& [node, root] : canvases) {
    if (root.mode == render_mode::screen_space_overlay) {
      continue;
    }

    if (!node.has_component<scenes::relationship>()) {
      continue;
    }

    const auto& canvas_layer = node.get_component<scenes::layer>();

    auto canvas_screen_size = screen_size;
    auto canvas_mouse_position = mouse_position;
    auto camera_world_matrix = math::matrix4x4::identity;
    auto plane_half_height = 0.0f;
    auto input_view_projection = std::optional<math::matrix4x4>{};

    if (root.mode == render_mode::screen_space_camera) {
      auto camera_node = scene.find(root.camera);

      if (!camera_node.is_valid() || !camera_node.has_component<scenes::camera>()) {
        continue;
      }

      const auto& camera_settings = camera_node.get_component<scenes::camera>();

      if (!camera_settings.culling_mask.test(canvas_layer.index)) {
        continue;
      }

      const auto rect = scenes::viewport_pixel_rect(camera_settings.viewport, scene_view.target_extent);

      if (rect.extent.x() == 0u || rect.extent.y() == 0u) {
        continue;
      }

      const auto rect_offset = math::vector2{rect.offset};

      canvas_screen_size = math::vector2{rect.extent};
      canvas_mouse_position = mouse_position - rect_offset;
      camera_world_matrix = camera_node.world_matrix();
      plane_half_height = scenes::half_height_at(camera_settings, root.plane_distance);

      const auto& camera_transform = camera_node.get_component<scenes::world_transform>();

      input_view_projection = scenes::projection_matrix(camera_settings, canvas_screen_size.x() / canvas_screen_size.y()) * camera_transform.inverse;
      _world_filter = camera_filter_bit | scenes::camera_key(camera_node.id());
    } else {
      auto input_camera = std::optional<scenes::camera_data>{};
      auto input_rect = scenes::pixel_rect{math::vector2u{0u, 0u}, scene_view.target_extent};

      if (scene_view.camera_override) {
        input_camera = *scene_view.camera_override;
      } else if (auto camera_node = scenes_module.camera_at(mouse_position); camera_node.is_valid()) {
        const auto& camera_settings = camera_node.get_component<scenes::camera>();
        const auto& camera_transform = camera_node.get_component<scenes::world_transform>();

        input_camera = scenes::make_camera_data(camera_settings, camera_transform.matrix, camera_transform.inverse);
        input_rect = scenes::viewport_pixel_rect(camera_settings.viewport, scene_view.target_extent);
      }

      if (input_camera && input_camera->culling_mask.test(canvas_layer.index) && input_rect.extent.x() > 0u && input_rect.extent.y() > 0u) {
        const auto rect_offset = math::vector2{input_rect.offset};
        const auto rect_size = math::vector2{input_rect.extent};

        canvas_mouse_position = (mouse_position - rect_offset) / rect_size * screen_size;
        input_view_projection = scenes::projection_matrix(*input_camera, rect_size.x() / rect_size.y()) * input_camera->view;
      }

      const auto main_camera = scenes_module.effective_camera();

      camera_world_matrix = math::matrix4x4::inverted_affine(main_camera.view);
      _world_filter = canvas_layer.index;
    }

    auto scale_factor = 1.0f;
    auto virtual_size = canvas_screen_size;

    if (node.has_component<canvas_scaler>()) {
      const auto& scaler = node.get_component<canvas_scaler>();

      if (scaler.mode == canvas_scale_mode::scale_with_screen_size && scaler.reference_resolution.x() > 0.0f && scaler.reference_resolution.y() > 0.0f) {
        const auto log_width = std::log2(canvas_screen_size.x() / scaler.reference_resolution.x());
        const auto log_height = std::log2(canvas_screen_size.y() / scaler.reference_resolution.y());
        const auto blended = log_width + (log_height - log_width) * scaler.match_width_or_height;

        scale_factor = std::pow(2.0f, blended);
        virtual_size = canvas_screen_size / scale_factor;
      }
    }

    auto canvas_to_world = math::matrix4x4::identity;
    auto mask_clip_supported = true;

    const auto make_pixel_to_local = [&virtual_size](std::float_t units_per_pixel) -> math::matrix4x4 {
      const auto translation = math::matrix4x4::translated(math::matrix4x4::identity, math::vector3{-virtual_size.x() * 0.5f * units_per_pixel, virtual_size.y() * 0.5f * units_per_pixel, 0.0f});
      const auto scale = math::matrix4x4::scaled(math::matrix4x4::identity, math::vector3{units_per_pixel, -units_per_pixel, 1.0f});

      return translation * scale;
    };

    if (root.mode == render_mode::screen_space_camera) {
      const auto plane_placement = camera_world_matrix * math::matrix4x4::translated(math::matrix4x4::identity, math::vector3{0.0f, 0.0f, -root.plane_distance});
      const auto units_per_pixel = virtual_size.y() > 0.0f ? (2.0f * plane_half_height) / virtual_size.y() : 1.0f;

      canvas_to_world = plane_placement * make_pixel_to_local(units_per_pixel);
    } else {
      auto placement = node.world_matrix();

      if (root.billboard) {
        const auto position = placement[3];

        placement = camera_world_matrix;
        placement[3] = position;
      }

      canvas_to_world = placement * make_pixel_to_local(root.world_scale);
      mask_clip_supported = false;
    }

    auto virtual_mouse_position = math::vector2{-1e9f, -1e9f};

    if (input_view_projection) {
      const auto inverse_view_projection = math::matrix4x4::inverted(*input_view_projection);

      const auto ndc_x = canvas_screen_size.x() > 0.0f ? (canvas_mouse_position.x() / canvas_screen_size.x()) * 2.0f - 1.0f : 0.0f;
      const auto ndc_y = canvas_screen_size.y() > 0.0f ? (canvas_mouse_position.y() / canvas_screen_size.y()) * 2.0f - 1.0f : 0.0f;

      const auto unproject = [&inverse_view_projection, ndc_x, ndc_y](std::float_t ndc_z) -> math::vector3 {
        const auto point = inverse_view_projection * math::vector4{ndc_x, ndc_y, ndc_z, 1.0f};
        return math::vector3{point.x(), point.y(), point.z()} / point.w();
      };

      const auto near_point = unproject(0.0f);
      const auto far_point = unproject(1.0f);
      const auto ray = math::ray{near_point, far_point - near_point};

      const auto plane_point = math::vector3{canvas_to_world[3]};
      const auto plane_normal = math::vector3::normalized(math::vector3{canvas_to_world[2]});

      const auto denom = math::vector3::dot(ray.direction(), plane_normal);

      if (std::abs(denom) > 1e-6f) {
        const auto t = math::vector3::dot(plane_point - ray.origin(), plane_normal) / denom;

        if (t >= 0.0f) {
          const auto world_hit = ray.point_at(t);
          const auto local = math::matrix4x4::inverted_affine(canvas_to_world) * math::vector4{world_hit, 1.0f};

          virtual_mouse_position = math::vector2{local.x(), local.y()};
        }
      }
    }

    const auto root_rect = resolved_rect{math::vector2{0.0f, 0.0f}, virtual_size};
    const auto root_state = canvas_inherited_state{1.0f, true, true, math::vector4{0.0f, 0.0f, canvas_screen_size.x(), canvas_screen_size.y()}};

    const auto first_vertex = _draw_list.world_vertices().size();
    const auto first_glyph_vertex = _draw_list.world_glyph_vertices().size();

    for (const auto child_entity : node.get_component<scenes::relationship>().children) {
      _visit(scene, scene.node_of(child_entity), root_rect, root_state, canvas_screen_size, virtual_mouse_position, white_texture_index, scale_factor, nullptr, &canvas_to_world, mask_clip_supported);
    }

    if (root.mode != render_mode::screen_space_camera && root.billboard) {
      const auto& pivot = node.world_matrix();

      _draw_list.make_billboards(first_vertex, first_glyph_vertex, math::vector3{pivot[3]}, camera_world_matrix);
    }
  }

  _navigate(scene);
}

auto canvas_module::_navigate(scenes::scene& scene) -> void {
  if (!std::ranges::contains(_selectables, _focused, &selectable::id)) {
    _focused = math::uuid::nil();
  }

  if (is_left_pressed() && !_is_focus_claimed) {
    _focused = math::uuid::nil();
  }

  if (_selectables.empty()) {
    return;
  }

  const auto& input_module = core::engine::get_module<input::input_module>();

  const auto& actions = input_module.actions();
  const auto current = std::ranges::find(_selectables, _focused, &selectable::id);
  const auto has_focus = current != _selectables.end();

  const auto is_next = actions.is_action_just_pressed("ui_focus_next", true);

  if (is_next || actions.is_action_just_pressed("ui_focus_prev", true)) {
    const auto count = static_cast<std::ptrdiff_t>(_selectables.size());

    if (!has_focus) {
      _focused = is_next ? _selectables.front().id : _selectables.back().id;
    } else {
      const auto index = std::distance(_selectables.begin(), current);

      _focused = _selectables[static_cast<std::size_t>((index + (is_next ? 1 : count - 1)) % count)].id;
    }

    return;
  }

  auto move = math::vector2{};

  if (actions.is_action_just_pressed("ui_left")) {
    move = math::vector2{-1.0f, 0.0f};
  } else if (actions.is_action_just_pressed("ui_right")) {
    move = math::vector2{1.0f, 0.0f};
  } else if (actions.is_action_just_pressed("ui_up")) {
    move = math::vector2{0.0f, -1.0f};
  } else if (actions.is_action_just_pressed("ui_down")) {
    move = math::vector2{0.0f, 1.0f};
  }

  if (move.x() != 0.0f || move.y() != 0.0f) {
    if (!has_focus) {
      _focused = _selectables.front().id;

      return;
    }

    auto node = scene.find(_focused);

    if (auto slider = node.try_get_component<ui_slider>()) {
      const auto is_horizontal = slider->direction == slider_direction::horizontal;

      if (is_horizontal ? move.x() != 0.0f : move.y() != 0.0f) {
        const auto step = slider->whole_numbers ? 1.0f : (slider->max_value - slider->min_value) * 0.1f;
        const auto sign = is_horizontal ? move.x() : -move.y();
        const auto value = std::clamp(slider->value + sign * step, slider->min_value, slider->max_value);

        if (value != slider->value) {
          slider->value = value;
          _on_value_changed.emit(node);
        }

        return;
      }
    }

    auto best = _selectables.end();
    auto best_score = std::numeric_limits<std::float_t>::max();

    for (auto candidate = _selectables.begin(); candidate != _selectables.end(); ++candidate) {
      if (candidate == current) {
        continue;
      }

      const auto delta = candidate->center - current->center;
      const auto along = delta.x() * move.x() + delta.y() * move.y();

      if (along <= 0.0f) {
        continue;
      }

      const auto across = std::abs(delta.x() * move.y() - delta.y() * move.x());
      const auto score = along + across * 2.0f;

      if (score < best_score) {
        best_score = score;
        best = candidate;
      }
    }

    if (best != _selectables.end()) {
      _focused = best->id;
    }

    return;
  }

  if (has_focus && actions.is_action_just_pressed("ui_accept")) {
    auto node = scene.find(_focused);

    if (auto button = node.try_get_component<ui_button>()) {
      button->was_clicked = true;
      _on_button_clicked.emit(node);
    } else if (auto toggle = node.try_get_component<ui_toggle>()) {
      _toggle(scene, node, *toggle);
    }
  }
}

auto canvas_module::_toggle(scenes::scene& scene, const scenes::node& node, ui_toggle& toggle) -> void {
  toggle.is_on = !toggle.is_on;

  if (toggle.is_on && toggle.group != math::uuid::nil()) {
    for (auto&& [other_entity, other_toggle] : scene.query<ui_toggle>().each()) {
      if (&other_toggle != &toggle && other_toggle.group == toggle.group) {
        other_toggle.is_on = false;
      }
    }
  }

  _on_value_changed.emit(node);
}

auto canvas_module::_add_selectable(const scenes::node& node, const resolved_rect& screen_rect, bool is_over, const math::matrix4x4* to_world) -> bool {
  if (to_world == nullptr) {
    _selectables.push_back(selectable{node.id(), screen_rect.position + screen_rect.size * 0.5f});
  }

  if (is_over && is_left_pressed()) {
    _focused = node.id();
    _is_focus_claimed = true;
  }

  return node.id() == _focused;
}

auto canvas_module::_emit_focus_frame(const resolved_rect& screen_rect, std::uint32_t white_texture_index, std::float_t alpha, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void {
  const auto full_uv_rect = math::vector4{0.0f, 0.0f, 1.0f, 1.0f};
  const auto color = math::color{1.0f, 1.0f, 1.0f, 0.8f * alpha};
  const auto thickness = 2.0f;
  const auto& position = screen_rect.position;
  const auto& size = screen_rect.size;

  _emit_quad(position, math::vector2{size.x(), thickness}, full_uv_rect, white_texture_index, color, screen_size, clip_rect, to_world);
  _emit_quad(math::vector2{position.x(), position.y() + size.y() - thickness}, math::vector2{size.x(), thickness}, full_uv_rect, white_texture_index, color, screen_size, clip_rect, to_world);
  _emit_quad(position, math::vector2{thickness, size.y()}, full_uv_rect, white_texture_index, color, screen_size, clip_rect, to_world);
  _emit_quad(math::vector2{position.x() + size.x() - thickness, position.y()}, math::vector2{thickness, size.y()}, full_uv_rect, white_texture_index, color, screen_size, clip_rect, to_world);
}

auto canvas_module::_emit_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void {
  if (to_world != nullptr) {
    _draw_list.add_quad_world(position, size, uv_rect, texture_index, color, *to_world, _world_filter, clip_rect);
  } else {
    _draw_list.add_quad(position, size, uv_rect, texture_index, color, screen_size, clip_rect);
  }
}

auto canvas_module::_emit_glyph_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void {
  if (to_world != nullptr) {
    _draw_list.add_glyph_quad_world(position, size, uv_rect, texture_index, color, *to_world, _world_filter, clip_rect);
  } else {
    _draw_list.add_glyph_quad(position, size, uv_rect, texture_index, color, screen_size, clip_rect);
  }
}

static auto fitted_rect_transform(scenes::scene& scene, scenes::node node, rect_transform rt) -> rect_transform {
  if (auto fitter = node.try_get_component<content_size_fitter>()) {
    if (fitter->horizontal_fit == content_fit_mode::preferred_size) {
      rt.size_delta.x() = layout_resolver::compute_preferred_size(scene, node, false).x();
    } else if (fitter->horizontal_fit == content_fit_mode::min_size) {
      rt.size_delta.x() = layout_resolver::compute_preferred_size(scene, node, true).x();
    }

    if (fitter->vertical_fit == content_fit_mode::preferred_size) {
      rt.size_delta.y() = layout_resolver::compute_preferred_size(scene, node, false).y();
    } else if (fitter->vertical_fit == content_fit_mode::min_size) {
      rt.size_delta.y() = layout_resolver::compute_preferred_size(scene, node, true).y();
    }
  }

  return rt;
}

auto canvas_module::_visit(scenes::scene& scene, scenes::node node, const resolved_rect& parent_rect, const canvas_inherited_state& inherited, const math::vector2& screen_size, const math::vector2& mouse_position, std::uint32_t white_texture_index, std::float_t scale_factor, const resolved_rect* rect_override, const math::matrix4x4* to_world, bool mask_clip_supported) -> void {
  auto rect_transform_component = node.try_get_component<rect_transform>();

  if (!rect_transform_component) {
    return;
  }

  if (node.has_component<scenes::inactive>()) {
    return;
  }

  auto state = inherited;

  if (auto group = node.try_get_component<canvas_group>()) {
    if (group->ignore_parent_groups) {
      state = canvas_inherited_state{group->alpha, group->interactable, group->blocks_raycasts};
    } else {
      state = canvas_inherited_state{inherited.alpha * group->alpha, inherited.interactable && group->interactable, inherited.blocks_raycasts && group->blocks_raycasts};
    }
  }

  auto rect = resolved_rect{};

  if (rect_override != nullptr) {
    rect = *rect_override;
  } else {
    rect = resolve_rect(fitted_rect_transform(scene, node, *rect_transform_component), parent_rect);
  }

  const auto screen_rect = resolved_rect{rect.position * scale_factor, rect.size * scale_factor};

  auto mask = node.try_get_component<ui_mask>();

  if (mask && mask_clip_supported) {
    state.clip_rect = math::vector4{
      std::max(state.clip_rect.x(), screen_rect.position.x()),
      std::max(state.clip_rect.y(), screen_rect.position.y()),
      std::min(state.clip_rect.z(), screen_rect.position.x() + screen_rect.size.x()),
      std::min(state.clip_rect.w(), screen_rect.position.y() + screen_rect.size.y())
    };
  }

  const auto is_over =
    mouse_position.x() >= rect.position.x() && mouse_position.x() <= rect.position.x() + rect.size.x() &&
    mouse_position.y() >= rect.position.y() && mouse_position.y() <= rect.position.y() + rect.size.y();

  const auto full_uv_rect = math::vector4{0.0f, 0.0f, 1.0f, 1.0f};

  const auto draws_own_graphic = !mask || mask->show_mask_graphic;

  if (auto button_component = node.try_get_component<ui_button>()) {
    auto& button = *button_component;
    auto is_focused = false;

    if (button.interactable && state.interactable && state.blocks_raycasts) {
      is_focused = _add_selectable(node, screen_rect, is_over, to_world);

      if (is_over) {
        _wants_pointer_capture = true;

        if (is_left_pressed()) {
          button.is_pressed = true;
        }
      }

      if (button.is_pressed && is_left_released()) {
        button.was_clicked = is_over;
        button.is_pressed = false;

        if (button.was_clicked) {
          _on_button_clicked.emit(node);
        }
      }

      button.is_hovered = is_over;
    }

    if (draws_own_graphic) {
      auto fill_color = button.is_pressed ? button.pressed_color : (button.is_hovered || is_focused ? button.hovered_color : button.normal_color);
      fill_color.a() *= state.alpha;

      _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, fill_color, screen_size, state.clip_rect, to_world);
    }

    if (is_focused) {
      _emit_focus_frame(screen_rect, white_texture_index, state.alpha, screen_size, state.clip_rect, to_world);
    }
  } else if (auto image_component = node.try_get_component<ui_image>()) {
    const auto& image = *image_component;

    if (image.raycast_target && state.blocks_raycasts && is_over) {
      _wants_pointer_capture = true;
    }

    if (draws_own_graphic) {
      auto tint = image.tint;
      tint.a() *= state.alpha;

      if (image.sprite && image.sprite->is_valid()) {
        _emit_quad(screen_rect.position, screen_rect.size, image.uv_rect, image.sprite->index(), tint, screen_size, state.clip_rect, to_world);
      } else {
        _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, tint, screen_size, state.clip_rect, to_world);
      }
    }
  } else if (auto text_component = node.try_get_component<ui_text>()) {
    const auto& text = *text_component;

    if (text.raycast_target && state.blocks_raycasts && is_over) {
      _wants_pointer_capture = true;
    }

    if (draws_own_graphic) {
      auto color = text.color;
      color.a() *= state.alpha;

      const auto key = text_shape_cache_key{text.text, text.font.get(), text.font ? text.font->generation() : 0u, text.font_size, text.horizontal_align, text.vertical_align, text.line_spacing, rect};
      auto& cache_entry = _text_shape_cache[node.id()];

      if (!(cache_entry.key == key)) {
        cache_entry.glyphs = shape_text(text, rect);
        cache_entry.key = key;
      }

      for (const auto& glyph : cache_entry.glyphs) {
        _emit_glyph_quad(glyph.rect.position * scale_factor, glyph.rect.size * scale_factor, glyph.uv_rect, glyph.texture_index, color, screen_size, state.clip_rect, to_world);
      }
    }
  } else if (auto toggle_component = node.try_get_component<ui_toggle>()) {
    auto& toggle = *toggle_component;
    auto is_focused = false;

    if (toggle.interactable && state.interactable && state.blocks_raycasts) {
      is_focused = _add_selectable(node, screen_rect, is_over, to_world);

      if (is_over) {
        _wants_pointer_capture = true;

        if (is_left_pressed()) {
          toggle.is_pressed = true;
        }
      }

      if (toggle.is_pressed && is_left_released()) {
        toggle.is_pressed = false;

        if (is_over) {
          _toggle(scene, node, toggle);
        }
      }
    }

    if (draws_own_graphic) {
      auto fill_color = toggle.is_on ? toggle.on_color : toggle.off_color;
      fill_color.a() *= state.alpha;

      _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, fill_color, screen_size, state.clip_rect, to_world);
    }

    if (is_focused) {
      _emit_focus_frame(screen_rect, white_texture_index, state.alpha, screen_size, state.clip_rect, to_world);
    }
  } else if (auto slider_component = node.try_get_component<ui_slider>()) {
    auto& slider = *slider_component;
    auto is_focused = false;

    if (slider.interactable && state.interactable && state.blocks_raycasts) {
      is_focused = _add_selectable(node, screen_rect, is_over, to_world);

      if (is_over) {
        _wants_pointer_capture = true;

        if (is_left_pressed()) {
          slider.is_dragging = true;
        }
      }

      if (is_left_released()) {
        slider.is_dragging = false;
      }

      if (slider.is_dragging) {
        _wants_pointer_capture = true;

        const auto fraction = std::clamp(
          slider.direction == slider_direction::horizontal
            ? (mouse_position.x() - rect.position.x()) / rect.size.x()
            : (mouse_position.y() - rect.position.y()) / rect.size.y(),
          0.0f, 1.0f
        );

        auto new_value = slider.min_value + fraction * (slider.max_value - slider.min_value);

        if (slider.whole_numbers) {
          new_value = std::round(new_value);
        }

        if (new_value != slider.value) {
          slider.value = new_value;
          _on_value_changed.emit(node);
        }
      }
    }

    if (draws_own_graphic) {
      auto track_tint = slider.track_color;
      track_tint.a() *= state.alpha;

      _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, track_tint, screen_size, state.clip_rect, to_world);

      const auto fill_fraction = slider.max_value > slider.min_value ? std::clamp((slider.value - slider.min_value) / (slider.max_value - slider.min_value), 0.0f, 1.0f) : 0.0f;

      auto fill_position = screen_rect.position;
      auto fill_size = screen_rect.size;

      if (slider.direction == slider_direction::horizontal) {
        fill_size.x() *= fill_fraction;
      } else {
        const auto filled_height = screen_rect.size.y() * fill_fraction;
        fill_position.y() = screen_rect.position.y() + (screen_rect.size.y() - filled_height);
        fill_size.y() = filled_height;
      }

      auto fill_tint = slider.fill_color;
      fill_tint.a() *= state.alpha;

      _emit_quad(fill_position, fill_size, full_uv_rect, white_texture_index, fill_tint, screen_size, state.clip_rect, to_world);
    }

    if (is_focused) {
      _emit_focus_frame(screen_rect, white_texture_index, state.alpha, screen_size, state.clip_rect, to_world);
    }
  } else if (auto scrollbar_component = node.try_get_component<ui_scrollbar>()) {
    auto& scrollbar = *scrollbar_component;

    if (scrollbar.interactable && state.interactable && state.blocks_raycasts) {
      if (is_over) {
        _wants_pointer_capture = true;

        if (is_left_pressed()) {
          scrollbar.is_dragging = true;
        }
      }

      if (is_left_released()) {
        scrollbar.is_dragging = false;
      }

      if (scrollbar.is_dragging) {
        _wants_pointer_capture = true;

        const auto fraction = std::clamp(
          scrollbar.direction == slider_direction::horizontal
            ? (mouse_position.x() - rect.position.x()) / rect.size.x()
            : (mouse_position.y() - rect.position.y()) / rect.size.y(),
          0.0f, 1.0f
        );

        if (fraction != scrollbar.value) {
          scrollbar.value = fraction;
          _on_value_changed.emit(node);
        }
      }
    }

    if (draws_own_graphic) {
      auto track_tint = scrollbar.track_color;
      track_tint.a() *= state.alpha;

      _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, track_tint, screen_size, state.clip_rect, to_world);

      const auto handle_fraction = std::clamp(scrollbar.size, 0.0f, 1.0f);

      auto handle_position = screen_rect.position;
      auto handle_size = screen_rect.size;

      if (scrollbar.direction == slider_direction::horizontal) {
        handle_size.x() = screen_rect.size.x() * handle_fraction;
        handle_position.x() = screen_rect.position.x() + scrollbar.value * (screen_rect.size.x() - handle_size.x());
      } else {
        handle_size.y() = screen_rect.size.y() * handle_fraction;
        handle_position.y() = screen_rect.position.y() + scrollbar.value * (screen_rect.size.y() - handle_size.y());
      }

      auto handle_tint = scrollbar.handle_color;
      handle_tint.a() *= state.alpha;

      _emit_quad(handle_position, handle_size, full_uv_rect, white_texture_index, handle_tint, screen_size, state.clip_rect, to_world);
    }
  }

  if (auto relationship_component = node.try_get_component<scenes::relationship>()) {
    auto group_layout = std::vector<std::pair<scenes::node, resolved_rect>>{};
    auto has_group = false;

    if (node.has_component<horizontal_layout_group>()) {
      group_layout = _layout_resolver.horizontal_children(scene, node, rect);
      has_group = true;
    } else if (node.has_component<vertical_layout_group>()) {
      group_layout = _layout_resolver.vertical_children(scene, node, rect);
      has_group = true;
    } else if (node.has_component<grid_layout_group>()) {
      group_layout = _layout_resolver.grid_children(scene, node, rect);
      has_group = true;
    }

    if (auto scroll_component = node.try_get_component<ui_scroll_rect>()) {
      auto& scroll = *scroll_component;

      for (const auto child_entity : relationship_component->children) {
        auto child = scene.node_of(child_entity);

        auto child_rect_transform = child.try_get_component<rect_transform>();

        if (!child_rect_transform || child.id().value() != scroll.content.value()) {
          continue;
        }

        const auto natural = resolve_rect(fitted_rect_transform(scene, child, *child_rect_transform), rect);

        const auto max_scroll_x = std::max(0.0f, natural.size.x() - rect.size.x());
        const auto max_scroll_y = std::max(0.0f, natural.size.y() - rect.size.y());

        if (is_over) {
          const auto wheel = game_scroll_delta();

          if (scroll.vertical && max_scroll_y > 0.0f) {
            scroll.normalized_position.y() = std::clamp(scroll.normalized_position.y() - wheel.y() * 0.05f, 0.0f, 1.0f);
          }

          if (scroll.horizontal && max_scroll_x > 0.0f) {
            scroll.normalized_position.x() = std::clamp(scroll.normalized_position.x() + wheel.x() * 0.05f, 0.0f, 1.0f);
          }

          if (is_left_pressed()) {
            scroll.is_dragging = true;
            scroll.drag_start_mouse = mouse_position;
            scroll.drag_start_normalized = scroll.normalized_position;
          }
        }

        if (is_left_released()) {
          scroll.is_dragging = false;
        }

        if (scroll.is_dragging) {
          _wants_pointer_capture = true;

          const auto delta = mouse_position - scroll.drag_start_mouse;

          if (scroll.horizontal && max_scroll_x > 0.0f) {
            scroll.normalized_position.x() = std::clamp(scroll.drag_start_normalized.x() - delta.x() / max_scroll_x, 0.0f, 1.0f);
          }

          if (scroll.vertical && max_scroll_y > 0.0f) {
            scroll.normalized_position.y() = std::clamp(scroll.drag_start_normalized.y() - delta.y() / max_scroll_y, 0.0f, 1.0f);
          }
        }

        const auto offset = math::vector2{-scroll.normalized_position.x() * max_scroll_x, -scroll.normalized_position.y() * max_scroll_y};

        group_layout.emplace_back(child, resolved_rect{natural.position + offset, natural.size});
        has_group = true;

        break;
      }
    }

    for (const auto child_entity : relationship_component->children) {
      auto child = scene.node_of(child_entity);

      if (has_group) {
        const auto entry = std::find_if(group_layout.begin(), group_layout.end(), [&](const auto& pair) { return pair.first == child; });

        if (entry != group_layout.end()) {
          _visit(scene, child, rect, state, screen_size, mouse_position, white_texture_index, scale_factor, &entry->second, to_world, mask_clip_supported);
          continue;
        }
      }

      _visit(scene, child, rect, state, screen_size, mouse_position, white_texture_index, scale_factor, nullptr, to_world, mask_clip_supported);
    }
  }
}

} // namespace sbx::canvas
