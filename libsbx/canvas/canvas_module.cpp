// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/canvas_module.hpp>

#include <libsbx/canvas/radial_fill.hpp>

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
#include <libsbx/canvas/text_editing.hpp>

namespace sbx::canvas {

auto has_game_input() -> bool {
  const auto& input_module = core::engine::get_module<input::input_module>();

  return input_module.is_game_input_enabled();
}

auto has_mouse_input() -> bool {
  const auto& input_module = core::engine::get_module<input::input_module>();

  return input_module.is_game_input_enabled() && !input_module.is_mouse_captured();
}

auto is_left_pressed() -> bool {
  return has_mouse_input() && platform::input::is_mouse_button_pressed(platform::mouse_button::left);
}

auto is_left_released() -> bool {
  return has_mouse_input() && platform::input::is_mouse_button_released(platform::mouse_button::left);
}

/** @brief How far one step of the mouse wheel scrolls, in canvas units. */
inline constexpr auto scroll_step = 60.0f;

/** @brief How far the pointer has to move before a press scrolls instead of clicking, in canvas units. */
inline constexpr auto scroll_drag_threshold = 6.0f;

auto game_scroll_delta() -> math::vector2 {
  return has_mouse_input() ? platform::input::scroll_delta() : math::vector2{};
}

auto has_modifier(platform::input_mod mods, platform::input_mod modifier) -> bool {
  return (static_cast<std::int32_t>(mods) & static_cast<std::int32_t>(modifier)) != 0;
}

auto display_offset(const ui_input_field& field, std::size_t offset) -> std::size_t {
  return field.content_type == input_content_type::password ? codepoint_index(field.text, offset) : offset;
}

auto source_offset(const ui_input_field& field, std::size_t offset) -> std::size_t {
  return std::min(field.content_type == input_content_type::password ? offset_of_codepoint(field.text, offset) : offset, field.text.size());
}

auto dropdown_label(const ui_dropdown& dropdown, std::int32_t index) -> ui_text {
  auto label = ui_text{};
  label.text = dropdown.options[static_cast<std::size_t>(index)];
  label.font = dropdown.font;
  label.font_size = dropdown.font_size;
  label.vertical_align = text_align::center;

  return label;
}

canvas_module::canvas_module() {
  sbx::canvas::register_components(core::engine::get_module<scenes::scenes_module>().components());

  auto& platform_module = core::engine::get_module<platform::platform_module>();
  auto& window = platform_module.window();

  _key_typed_connection = window.on_key_typed().connect_scoped([this](const platform::key_typed_event& event) { _typed.emplace_back(event); });
  _char_typed_connection = window.on_char_typed().connect_scoped([this](const platform::char_typed_event& event) { _typed.emplace_back(event); });
}

auto canvas_module::begin_edit(const math::uuid& id) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();
  auto node = scene.find(id);

  if (!node.is_valid()) {
    return;
  }

  auto field = node.try_get_component<ui_input_field>();

  if (!field) {
    return;
  }

  if (_editing != id) {
    end_edit();
  }

  _editing = id;
  _focused = id;
  _anchor = 0u;
  _caret = field->text.size();
  _edit_scroll = math::vector2{};
  _blink_start = static_cast<std::float_t>(core::engine::time().value());
  _is_drag_selecting = false;
}

auto canvas_module::end_edit() -> void {
  if (_editing == math::uuid::nil()) {
    return;
  }

  const auto id = _editing;

  _editing = math::uuid::nil();
  _is_drag_selecting = false;

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  if (auto node = scene.find(id); node.is_valid()) {
    _on_end_edit.emit(node);
  }
}

auto canvas_module::_shape(const math::uuid& id, const ui_text& text, const resolved_rect& rect) -> const shaped_text& {
  const auto key = text_shape_cache_key{text.text, text.font.get(), text.font ? text.font->generation() : 0u, text.font_size, text.horizontal_align, text.vertical_align, text.line_spacing, text.rich_text, text.wrap, text.overflow, rect};
  auto& entry = _text_shape_cache[id];

  if (!(entry.key == key)) {
    entry.shaped = shape_text(text, rect);
    entry.key = key;
  }

  return entry.shaped;
}

auto canvas_module::_emit_text(const shaped_text& shaped, const math::color& base_color, std::float_t alpha, const math::vector2& offset, std::float_t scale_factor, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  for (const auto& glyph : shaped.glyphs) {
    const auto position = (glyph.rect.position - offset) * scale_factor;
    const auto size = glyph.rect.size * scale_factor;

    if (glyph.image) {
      if (assets_module.is_resident(glyph.image)) {
        _emit_quad(position, size, glyph.uv_rect, glyph.texture->index(), math::color{1.0f, 1.0f, 1.0f, base_color.a() * alpha}, screen_size, clip_rect, to_world);
      }

      continue;
    }

    auto color = glyph.color.value_or(base_color);
    color.a() *= (glyph.color ? base_color.a() : 1.0f) * alpha;

    const auto texture_index = glyph.texture->index() | (glyph.is_bold ? bold_glyph_bit : 0u);

    _emit_glyph_quad(position, size, glyph.uv_rect, texture_index, color, screen_size, clip_rect, to_world, glyph.slant * scale_factor);
  }
}

auto canvas_module::_replace_selection(ui_input_field& field, const std::string& inserted) -> void {
  const auto first = std::min(_anchor, _caret);
  const auto last = std::max(_anchor, _caret);

  field.text.erase(first, last - first);

  const auto accepted = filter_insertion(field, field.text, first, inserted);

  field.text.insert(first, accepted);

  _caret = first + accepted.size();
  _anchor = _caret;
}

auto canvas_module::_edit_typed(const scenes::node& node, ui_input_field& field, const shaped_text& shaped) -> void {
  if (_typed.empty()) {
    return;
  }

  auto& platform_module = core::engine::get_module<platform::platform_module>();
  auto& window = platform_module.window();

  const auto before = field.text;
  const auto is_password = field.content_type == input_content_type::password;

  auto is_submitted = false;
  auto is_finished = false;

  const auto line_edge = [&](bool is_end) -> std::size_t {
    const auto current = caret_at(shaped, display_offset(field, _caret));

    if (!field.multi_line || !current) {
      return is_end ? field.text.size() : 0u;
    }

    auto result = is_end ? std::size_t{0u} : std::numeric_limits<std::size_t>::max();

    for (const auto& caret : shaped.carets) {
      if (caret.position.y() == current->position.y()) {
        result = is_end ? std::max(result, caret.offset) : std::min(result, caret.offset);
      }
    }

    return source_offset(field, result);
  };

  const auto vertical = [&](std::float_t direction) -> std::size_t {
    const auto current = caret_at(shaped, display_offset(field, _caret));

    if (!field.multi_line || !current) {
      return direction < 0.0f ? 0u : field.text.size();
    }

    const auto target = math::vector2{current->position.x(), current->position.y() + current->height * (direction < 0.0f ? -0.5f : 1.5f)};

    return source_offset(field, offset_at(shaped, target));
  };

  for (const auto& input : _typed) {
    if (is_finished) {
      break;
    }

    if (const auto* typed = std::get_if<platform::char_typed_event>(&input)) {
      if (!field.read_only) {
        _replace_selection(field, encode_utf8(typed->codepoint));
      }

      continue;
    }

    const auto& [key, mods] = std::get<platform::key_typed_event>(input);

    const auto is_shift = has_modifier(mods, platform::input_mod::shift);
    const auto is_control = has_modifier(mods, platform::input_mod::control);
    const auto has_selection = _anchor != _caret;

    const auto move_to = [&](std::size_t offset) {
      _caret = std::min(offset, field.text.size());

      if (!is_shift) {
        _anchor = _caret;
      }
    };

    switch (key) {
      case platform::key::left: {
        if (has_selection && !is_shift) {
          move_to(std::min(_anchor, _caret));
        } else {
          move_to(is_control ? previous_word_offset(field.text, _caret) : previous_offset(field.text, _caret));
        }

        break;
      }
      case platform::key::right: {
        if (has_selection && !is_shift) {
          move_to(std::max(_anchor, _caret));
        } else {
          move_to(is_control ? next_word_offset(field.text, _caret) : next_offset(field.text, _caret));
        }

        break;
      }
      case platform::key::up: {
        move_to(vertical(-1.0f));
        break;
      }
      case platform::key::down: {
        move_to(vertical(1.0f));
        break;
      }
      case platform::key::home: {
        move_to(is_control ? 0u : line_edge(false));
        break;
      }
      case platform::key::end: {
        move_to(is_control ? field.text.size() : line_edge(true));
        break;
      }
      case platform::key::backspace: {
        if (field.read_only) {
          break;
        }

        if (!has_selection) {
          _anchor = is_control ? previous_word_offset(field.text, _caret) : previous_offset(field.text, _caret);
        }

        _replace_selection(field, std::string{});
        break;
      }
      case platform::key::del: {
        if (field.read_only) {
          break;
        }

        if (!has_selection) {
          _anchor = is_control ? next_word_offset(field.text, _caret) : next_offset(field.text, _caret);
        }

        _replace_selection(field, std::string{});
        break;
      }
      case platform::key::enter:
      case platform::key::kp_enter: {
        if (field.multi_line && !is_control) {
          if (!field.read_only) {
            _replace_selection(field, std::string{"\n"});
          }
        } else {
          is_submitted = true;
          is_finished = true;
        }

        break;
      }
      case platform::key::escape: {
        is_finished = true;
        break;
      }
      case platform::key::tab: {
        _pending_focus_step = is_shift ? -1 : 1;
        is_finished = true;
        break;
      }
      case platform::key::a: {
        if (is_control) {
          _anchor = 0u;
          _caret = field.text.size();
        }

        break;
      }
      case platform::key::c:
      case platform::key::x: {
        if (is_control && has_selection && !is_password) {
          const auto first = std::min(_anchor, _caret);

          window.set_clipboard(field.text.substr(first, std::max(_anchor, _caret) - first));

          if (key == platform::key::x && !field.read_only) {
            _replace_selection(field, std::string{});
          }
        }

        break;
      }
      case platform::key::v: {
        if (is_control && !field.read_only) {
          _replace_selection(field, window.clipboard());
        }

        break;
      }
      default: {
        break;
      }
    }
  }

  _blink_start = static_cast<std::float_t>(core::engine::time().value());

  if (field.text != before) {
    _on_value_changed.emit(node);
  }

  if (is_submitted) {
    _on_submit.emit(node);
  }

  if (is_finished) {
    end_edit();
  }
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
  _pending_list.reset();

  _is_pointer_over_list = _open_dropdown != math::uuid::nil() && _open_list_screen_rect.contains(mouse_position);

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
      scale_factor = resolve_scale_factor(node.get_component<canvas_scaler>(), screen_size);
      virtual_size = screen_size / scale_factor;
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
      scale_factor = resolve_scale_factor(node.get_component<canvas_scaler>(), canvas_screen_size);
      virtual_size = canvas_screen_size / scale_factor;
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

  _update_dropdown_list(scene, mouse_position, white_texture_index, screen_size);

  _navigate(scene);

  if (_editing != math::uuid::nil() && (_focused != _editing || !scene.find(_editing).is_valid() || !has_game_input())) {
    end_edit();
  }

  auto& input_module = core::engine::get_module<input::input_module>();

  input_module.set_keyboard_captured(_editing != math::uuid::nil());

  _typed.clear();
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

  if (_pending_focus_step != 0) {
    _step_focus(_pending_focus_step > 0);
    _pending_focus_step = 0;

    if (auto focused = scene.find(_focused); focused.is_valid() && focused.has_component<ui_input_field>()) {
      begin_edit(_focused);
    }

    return;
  }

  if (_editing != math::uuid::nil()) {
    if (actions.is_action_just_pressed("ui_cancel")) {
      end_edit();
    }

    return;
  }

  if (_open_dropdown != math::uuid::nil()) {
    auto node = scene.find(_open_dropdown);
    auto dropdown = node.try_get_component<ui_dropdown>();

    const auto count = static_cast<std::int32_t>(dropdown->options.size());
    const auto visible = std::clamp(static_cast<std::int32_t>(dropdown->max_visible_items), 1, count);

    if (actions.is_action_just_pressed("ui_up")) {
      _dropdown_highlight = std::max(_dropdown_highlight - 1, 0);
    } else if (actions.is_action_just_pressed("ui_down")) {
      _dropdown_highlight = std::min(_dropdown_highlight + 1, count - 1);
    } else if (actions.is_action_just_pressed("ui_accept")) {
      _select_dropdown_option(node, *dropdown, _dropdown_highlight);
      return;
    } else if (actions.is_action_just_pressed("ui_cancel")) {
      _open_dropdown = math::uuid::nil();
      return;
    }

    _dropdown_first = std::clamp(_dropdown_first, _dropdown_highlight - visible + 1, _dropdown_highlight);

    return;
  }

  const auto current = std::ranges::find(_selectables, _focused, &selectable::id);
  const auto has_focus = current != _selectables.end();

  const auto is_next = actions.is_action_just_pressed("ui_focus_next", true);

  if (is_next || actions.is_action_just_pressed("ui_focus_prev", true)) {
    _step_focus(is_next);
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
    } else if (node.has_component<ui_input_field>()) {
      begin_edit(node.id());
    } else if (auto dropdown = node.try_get_component<ui_dropdown>()) {
      _open_dropdown_list(node.id(), *dropdown);
    }
  }
}

auto canvas_module::_open_dropdown_list(const math::uuid& id, const ui_dropdown& dropdown) -> void {
  if (dropdown.options.empty()) {
    return;
  }

  const auto count = static_cast<std::int32_t>(dropdown.options.size());

  _open_dropdown = id;
  _dropdown_highlight = std::clamp(dropdown.value, 0, count - 1);
  _dropdown_first = _dropdown_highlight;
  _open_list_screen_rect = resolved_rect{};
}

auto canvas_module::_select_dropdown_option(const scenes::node& node, ui_dropdown& dropdown, std::int32_t index) -> void {
  _open_dropdown = math::uuid::nil();

  if (index != dropdown.value) {
    dropdown.value = index;
    _on_value_changed.emit(node);
  }
}

auto canvas_module::_update_dropdown_list(scenes::scene& scene, const math::vector2& mouse_position, std::uint32_t white_texture_index, const math::vector2& screen_size) -> void {
  if (_open_dropdown == math::uuid::nil()) {
    return;
  }

  if (!_pending_list || _pending_list->id != _open_dropdown) {
    _open_dropdown = math::uuid::nil();
    return;
  }

  auto node = scene.find(_open_dropdown);
  auto dropdown_component = node.try_get_component<ui_dropdown>();

  if (!dropdown_component || dropdown_component->options.empty()) {
    _open_dropdown = math::uuid::nil();
    return;
  }

  auto& dropdown = *dropdown_component;

  const auto& list = *_pending_list;
  const auto scale_factor = list.scale_factor;
  const auto& field = list.field_rect;
  const auto count = static_cast<std::int32_t>(dropdown.options.size());
  const auto visible = std::clamp(static_cast<std::int32_t>(dropdown.max_visible_items), 1, count);
  const auto item_height = std::max(dropdown.item_height, 1.0f);
  const auto list_height = static_cast<std::float_t>(visible) * item_height;

  auto position = math::vector2{field.position.x(), field.position.y() + field.size.y()};

  if (position.y() + list_height > list.virtual_size.y() && field.position.y() - list_height >= 0.0f) {
    position.y() = field.position.y() - list_height;
  }

  const auto rect = resolved_rect{position, math::vector2{field.size.x(), list_height}};

  _open_list_screen_rect = resolved_rect{rect.position * scale_factor, rect.size * scale_factor};

  _dropdown_first = std::clamp(_dropdown_first, 0, count - visible);

  const auto mouse = mouse_position / scale_factor;

  if (rect.contains(mouse)) {
    _wants_pointer_capture = true;

    const auto wheel = game_scroll_delta();

    if (wheel.y() != 0.0f) {
      _dropdown_first = std::clamp(_dropdown_first + (wheel.y() > 0.0f ? -1 : 1), 0, count - visible);
    }

    _dropdown_highlight = std::clamp(_dropdown_first + static_cast<std::int32_t>((mouse.y() - rect.position.y()) / item_height), 0, _dropdown_first + visible - 1);

    if (is_left_pressed()) {
      _is_focus_claimed = true;
      _focused = node.id();
      _select_dropdown_option(node, dropdown, _dropdown_highlight);
      return;
    }
  } else if (is_left_pressed() && !field.contains(mouse)) {
    _open_dropdown = math::uuid::nil();
    return;
  }

  const auto full_uv_rect = math::vector4{0.0f, 0.0f, 1.0f, 1.0f};
  const auto clip_rect = math::vector4{_open_list_screen_rect.position.x(), _open_list_screen_rect.position.y(), _open_list_screen_rect.position.x() + _open_list_screen_rect.size.x(), _open_list_screen_rect.position.y() + _open_list_screen_rect.size.y()};

  _draw_list.set_overlay(true);

  _emit_quad(_open_list_screen_rect.position, _open_list_screen_rect.size, full_uv_rect, white_texture_index, dropdown.list_color, screen_size, clip_rect, nullptr);

  for (auto index = _dropdown_first; index < _dropdown_first + visible; ++index) {
    const auto item_rect = resolved_rect{math::vector2{rect.position.x(), rect.position.y() + static_cast<std::float_t>(index - _dropdown_first) * item_height}, math::vector2{rect.size.x(), item_height}};

    if (index == _dropdown_highlight || index == dropdown.value) {
      auto highlight = dropdown.highlight_color;
      highlight.a() *= index == _dropdown_highlight ? 1.0f : 0.4f;

      _emit_quad(item_rect.position * scale_factor, item_rect.size * scale_factor, full_uv_rect, white_texture_index, highlight, screen_size, clip_rect, nullptr);
    }

    const auto label = dropdown_label(dropdown, index);
    const auto label_rect = resolved_rect{item_rect.position + math::vector2{dropdown.padding.x(), 0.0f}, math::vector2{std::max(item_rect.size.x() - dropdown.padding.x() * 2.0f, 0.0f), item_rect.size.y()}};

    _emit_text(shape_text(label, label_rect), dropdown.text_color, 1.0f, math::vector2{}, scale_factor, screen_size, clip_rect, nullptr);
  }

  _draw_list.set_overlay(false);
}

auto canvas_module::_step_focus(bool is_next) -> void {
  if (_selectables.empty()) {
    return;
  }

  const auto current = std::ranges::find(_selectables, _focused, &selectable::id);

  if (current == _selectables.end()) {
    _focused = is_next ? _selectables.front().id : _selectables.back().id;
    return;
  }

  const auto count = static_cast<std::ptrdiff_t>(_selectables.size());
  const auto index = std::distance(_selectables.begin(), current);

  _focused = _selectables[static_cast<std::size_t>((index + (is_next ? 1 : count - 1)) % count)].id;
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

auto canvas_module::_emit_image(const resolved_rect& screen_rect, const ui_image& image, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, std::float_t scale_factor, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void {
  const auto amount = std::clamp(image.fill_amount, 0.0f, 1.0f);

  auto position = screen_rect.position;
  auto size = screen_rect.size;
  auto uv = uv_rect;

  switch (image.type) {
    case image_type::simple: {
      break;
    }
    case image_type::filled_horizontal: {
      if (image.fill_reverse) {
        position.x() += size.x() * (1.0f - amount);
        uv.x() = uv_rect.z() - (uv_rect.z() - uv_rect.x()) * amount;
      } else {
        uv.z() = uv_rect.x() + (uv_rect.z() - uv_rect.x()) * amount;
      }

      size.x() *= amount;

      break;
    }
    case image_type::filled_vertical: {
      if (image.fill_reverse) {
        uv.w() = uv_rect.y() + (uv_rect.w() - uv_rect.y()) * amount;
      } else {
        position.y() += size.y() * (1.0f - amount);
        uv.y() = uv_rect.w() - (uv_rect.w() - uv_rect.y()) * amount;
      }

      size.y() *= amount;

      break;
    }
    case image_type::filled_radial: {
      radial_fill_points(amount, !image.fill_reverse, _fan_points);

      if (to_world != nullptr) {
        _draw_list.add_fan_world(position, size, uv, _fan_points, texture_index, color, *to_world, _world_filter, clip_rect);
      } else {
        _draw_list.add_fan(position, size, uv, _fan_points, texture_index, color, screen_size, clip_rect);
      }

      return;
    }
    case image_type::sliced: {
      const auto border = math::vector4{image.border.x() * scale_factor, image.border.y() * scale_factor, image.border.z() * scale_factor, image.border.w() * scale_factor};

      slice_quads(position, size, uv, border, image.border_uv, _slices);

      for (const auto& slice : _slices) {
        _emit_quad(slice.position, slice.size, slice.uv_rect, texture_index, color, screen_size, clip_rect, to_world);
      }

      return;
    }
  }

  if (amount > 0.0f || image.type == image_type::simple) {
    _emit_quad(position, size, uv, texture_index, color, screen_size, clip_rect, to_world);
  }
}

auto canvas_module::_emit_glyph_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world, std::float_t slant) -> void {
  if (to_world != nullptr) {
    _draw_list.add_glyph_quad_world(position, size, uv_rect, texture_index, color, *to_world, _world_filter, clip_rect, slant);
  } else {
    _draw_list.add_glyph_quad(position, size, uv_rect, texture_index, color, screen_size, clip_rect, slant);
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
      state.alpha = group->alpha;
      state.interactable = group->interactable;
      state.blocks_raycasts = group->blocks_raycasts;
    } else {
      state.alpha *= group->alpha;
      state.interactable = state.interactable && group->interactable;
      state.blocks_raycasts = state.blocks_raycasts && group->blocks_raycasts;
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

    state.is_pointer_in_masks = state.is_pointer_in_masks && rect.contains(mouse_position);
  }

  const auto is_over = !_is_pointer_over_list && state.is_pointer_in_masks && rect.contains(mouse_position);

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

      if (state.is_scrolling) {
        button.is_pressed = false;
      }

      if (button.is_pressed && is_left_released()) {
        button.was_clicked = is_over;
        button.is_pressed = false;

        if (button.was_clicked) {
          _on_button_clicked.emit(node);
        }
      }

      button.is_hovered = is_over;
    } else {
      button.is_pressed = false;
      button.is_hovered = false;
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
        _emit_image(screen_rect, image, image.uv_rect, image.sprite->index(), tint, scale_factor, screen_size, state.clip_rect, to_world);
      } else {
        _emit_image(screen_rect, image, full_uv_rect, white_texture_index, tint, scale_factor, screen_size, state.clip_rect, to_world);
      }
    }
  } else if (auto dropdown_component = node.try_get_component<ui_dropdown>()) {
    auto& dropdown = *dropdown_component;
    auto is_focused = false;

    if (dropdown.interactable && state.interactable && state.blocks_raycasts) {
      is_focused = _add_selectable(node, screen_rect, is_over, to_world);

      if (is_over) {
        _wants_pointer_capture = true;

        if (is_left_pressed() && to_world == nullptr) {
          if (_open_dropdown == node.id()) {
            _open_dropdown = math::uuid::nil();
          } else {
            _open_dropdown_list(node.id(), dropdown);
          }
        }
      }
    }

    if (_open_dropdown == node.id() && to_world == nullptr) {
      _pending_list = dropdown_list{node.id(), rect, scale_factor, screen_size / scale_factor};
    }

    if (draws_own_graphic) {
      auto background = dropdown.background_color;
      background.a() *= state.alpha;

      _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, background, screen_size, state.clip_rect, to_world);
    }

    const auto unit = dropdown.font_size * 0.12f;
    const auto arrow_width = unit * 5.0f;

    if (dropdown.value >= 0 && static_cast<std::size_t>(dropdown.value) < dropdown.options.size()) {
      const auto caption = dropdown_label(dropdown, dropdown.value);
      const auto caption_rect = resolved_rect{rect.position + math::vector2{dropdown.padding.x(), 0.0f}, math::vector2{std::max(rect.size.x() - dropdown.padding.x() * 3.0f - arrow_width, 0.0f), rect.size.y()}};

      _emit_text(_shape(node.id(), caption, caption_rect), dropdown.text_color, state.alpha, math::vector2{}, scale_factor, screen_size, state.clip_rect, to_world);
    }

    auto arrow_color = dropdown.text_color;
    arrow_color.a() *= state.alpha;

    const auto arrow_left = rect.position.x() + rect.size.x() - dropdown.padding.x() - arrow_width;
    const auto arrow_top = rect.position.y() + (rect.size.y() - unit * 3.0f) * 0.5f;

    for (auto row = 0; row < 3; ++row) {
      const auto inset = unit * static_cast<std::float_t>(row);

      _emit_quad(math::vector2{arrow_left + inset, arrow_top + unit * static_cast<std::float_t>(row)} * scale_factor, math::vector2{arrow_width - inset * 2.0f, unit} * scale_factor, full_uv_rect, white_texture_index, arrow_color, screen_size, state.clip_rect, to_world);
    }

    if (is_focused && _open_dropdown != node.id()) {
      _emit_focus_frame(screen_rect, white_texture_index, state.alpha, screen_size, state.clip_rect, to_world);
    }
  } else if (auto field_component = node.try_get_component<ui_input_field>()) {
    auto& field = *field_component;
    auto is_focused = false;

    const auto inner = resolved_rect{rect.position + field.padding, math::vector2{std::max(rect.size.x() - field.padding.x() * 2.0f, 0.0f), std::max(rect.size.y() - field.padding.y() * 2.0f, 0.0f)}};

    if (_editing == node.id()) {
      _caret = std::min(_caret, field.text.size());
      _anchor = std::min(_anchor, field.text.size());

      if (has_game_input()) {
        _edit_typed(node, field, _text_shape_cache[node.id()].shaped);
      }
    }

    auto display = ui_text{};
    display.font = field.font;
    display.font_size = field.font_size;
    display.vertical_align = field.multi_line ? text_align::start : text_align::center;
    display.wrap = field.multi_line;
    display.raycast_target = false;

    if (field.text.empty()) {
      display.text = field.placeholder;
      display.color = field.placeholder_color;
    } else if (field.content_type == input_content_type::password) {
      display.text = std::string(codepoint_index(field.text, field.text.size()), '*');
      display.color = field.text_color;
    } else {
      display.text = field.text;
      display.color = field.text_color;
    }

    const auto& shaped = _shape(node.id(), display, inner);

    if (field.interactable && state.interactable && state.blocks_raycasts) {
      is_focused = _add_selectable(node, screen_rect, is_over, to_world);

      const auto pointer_offset = [&]() {
        return source_offset(field, offset_at(shaped, mouse_position + _edit_scroll));
      };

      if (is_over) {
        _wants_pointer_capture = true;
      }

      if (is_over && is_left_pressed()) {
        const auto now = static_cast<std::float_t>(core::engine::time().value());
        const auto is_double_click = _editing == node.id() && _last_click_field == node.id() && now - _last_click_time < 0.3f;

        if (_editing != node.id()) {
          begin_edit(node.id());
        }

        const auto offset = pointer_offset();

        if (is_double_click) {
          _anchor = previous_word_offset(field.text, next_offset(field.text, offset));
          _caret = next_word_offset(field.text, _anchor);
        } else {
          _caret = offset;

          if (!platform::input::is_key_down(platform::key::left_shift) && !platform::input::is_key_down(platform::key::right_shift)) {
            _anchor = offset;
          }

          _is_drag_selecting = true;
        }

        _blink_start = now;
        _last_click_time = now;
        _last_click_field = node.id();
      }

      if (_is_drag_selecting && _editing == node.id()) {
        if (has_mouse_input() && platform::input::is_mouse_button_down(platform::mouse_button::left)) {
          _caret = pointer_offset();
        } else {
          _is_drag_selecting = false;
        }
      }
    }

    const auto is_editing = _editing == node.id();

    if (is_editing) {
      if (const auto caret = caret_at(shaped, display_offset(field, _caret))) {
        const auto x = caret->position.x() - inner.position.x();
        const auto y = caret->position.y() - inner.position.y();

        _edit_scroll.x() = std::max(0.0f, std::min(std::max(_edit_scroll.x(), x - inner.size.x()), x));
        _edit_scroll.y() = field.multi_line ? std::max(0.0f, std::min(std::max(_edit_scroll.y(), y + caret->height - inner.size.y()), y)) : 0.0f;
      }
    }

    const auto scroll = is_editing ? _edit_scroll : math::vector2{};
    const auto inner_position = inner.position * scale_factor;
    const auto inner_end = (inner.position + inner.size) * scale_factor;
    const auto text_clip = math::vector4{std::max(state.clip_rect.x(), inner_position.x()), std::max(state.clip_rect.y(), inner_position.y()), std::min(state.clip_rect.z(), inner_end.x()), std::min(state.clip_rect.w(), inner_end.y())};

    if (draws_own_graphic) {
      auto background = field.background_color;
      background.a() *= state.alpha;

      _emit_quad(screen_rect.position, screen_rect.size, full_uv_rect, white_texture_index, background, screen_size, state.clip_rect, to_world);
    }

    if (is_editing && _anchor != _caret && !field.text.empty()) {
      struct selection_span {
        std::float_t y;
        std::float_t height;
        std::float_t left;
        std::float_t right;
      }; // struct selection_span

      const auto first = display_offset(field, std::min(_anchor, _caret));
      const auto last = display_offset(field, std::max(_anchor, _caret));

      auto spans = std::vector<selection_span>{};

      for (const auto& caret : shaped.carets) {
        if (caret.offset < first || caret.offset > last) {
          continue;
        }

        const auto span = std::ranges::find(spans, caret.position.y(), &selection_span::y);

        if (span == spans.end()) {
          spans.push_back(selection_span{caret.position.y(), caret.height, caret.position.x(), caret.position.x()});
        } else {
          span->left = std::min(span->left, caret.position.x());
          span->right = std::max(span->right, caret.position.x());
        }
      }

      auto selection_color = field.selection_color;
      selection_color.a() *= state.alpha;

      for (const auto& span : spans) {
        if (span.right > span.left) {
          _emit_quad((math::vector2{span.left, span.y} - scroll) * scale_factor, math::vector2{span.right - span.left, span.height} * scale_factor, full_uv_rect, white_texture_index, selection_color, screen_size, text_clip, to_world);
        }
      }
    }

    _emit_text(shaped, display.color, state.alpha, scroll, scale_factor, screen_size, text_clip, to_world);

    if (is_editing) {
      const auto now = static_cast<std::float_t>(core::engine::time().value());

      if (std::fmod(now - _blink_start, 1.0f) < 0.5f) {
        if (const auto caret = caret_at(shaped, display_offset(field, _caret))) {
          auto caret_color = field.caret_color;
          caret_color.a() *= state.alpha;

          _emit_quad((caret->position - scroll) * scale_factor, math::vector2{std::max(1.0f, 1.5f * scale_factor), caret->height * scale_factor}, full_uv_rect, white_texture_index, caret_color, screen_size, text_clip, to_world);
        }
      }
    }

    if (is_focused && !is_editing) {
      _emit_focus_frame(screen_rect, white_texture_index, state.alpha, screen_size, state.clip_rect, to_world);
    }
  } else if (auto text_component = node.try_get_component<ui_text>()) {
    const auto& text = *text_component;

    if (text.raycast_target && state.blocks_raycasts && is_over) {
      _wants_pointer_capture = true;
    }

    if (draws_own_graphic) {
      const auto& shaped = _shape(node.id(), text, rect);

      _emit_text(shaped, text.color, state.alpha, math::vector2{}, scale_factor, screen_size, state.clip_rect, to_world);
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

      if (state.is_scrolling) {
        toggle.is_pressed = false;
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
            scroll.normalized_position.y() = std::clamp(scroll.normalized_position.y() - wheel.y() * scroll_step / max_scroll_y, 0.0f, 1.0f);
          }

          if (scroll.horizontal && max_scroll_x > 0.0f) {
            // Most mice only have a vertical wheel, so it scrolls sideways where nothing scrolls up and down.
            const auto steps = wheel.x() == 0.0f && !(scroll.vertical && max_scroll_y > 0.0f) ? wheel.y() : wheel.x();

            scroll.normalized_position.x() = std::clamp(scroll.normalized_position.x() - steps * scroll_step / max_scroll_x, 0.0f, 1.0f);
          }

          if (is_left_pressed()) {
            scroll.is_dragging = true;
            scroll.has_moved = false;
            scroll.drag_start_mouse = mouse_position;
            scroll.drag_start_normalized = scroll.normalized_position;
          }
        }

        if (is_left_released()) {
          scroll.is_dragging = false;
          scroll.has_moved = false;
        }

        if (scroll.is_dragging) {
          _wants_pointer_capture = true;

          const auto delta = mouse_position - scroll.drag_start_mouse;
          const auto can_scroll_x = scroll.horizontal && max_scroll_x > 0.0f;
          const auto can_scroll_y = scroll.vertical && max_scroll_y > 0.0f;

          if ((can_scroll_x && std::abs(delta.x()) > scroll_drag_threshold) || (can_scroll_y && std::abs(delta.y()) > scroll_drag_threshold)) {
            scroll.has_moved = true;
          }

          if (scroll.has_moved && can_scroll_x) {
            scroll.normalized_position.x() = std::clamp(scroll.drag_start_normalized.x() - delta.x() / max_scroll_x, 0.0f, 1.0f);
          }

          if (scroll.has_moved && can_scroll_y) {
            scroll.normalized_position.y() = std::clamp(scroll.drag_start_normalized.y() - delta.y() / max_scroll_y, 0.0f, 1.0f);
          }
        }

        state.is_scrolling = state.is_scrolling || scroll.has_moved;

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
