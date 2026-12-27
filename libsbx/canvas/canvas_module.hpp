// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_CANVAS_MODULE_HPP_
#define LIBSBX_CANVAS_CANVAS_MODULE_HPP_

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/core/module.hpp>
#include <libsbx/core/engine.hpp>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/uuid.hpp>

#include <libsbx/platform/platform_module.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/font.hpp>

#include <libsbx/signals/signal.hpp>
#include <libsbx/signals/connection.hpp>

#include <libsbx/platform/events.hpp>

#include <libsbx/containers/dense_map.hpp>

#include <libsbx/scenes/scene.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/canvas/components.hpp>
#include <libsbx/canvas/rect_resolve.hpp>
#include <libsbx/canvas/text_layout.hpp>
#include <libsbx/canvas/layout_resolve.hpp>
#include <libsbx/canvas/canvas_draw_list.hpp>
#include <libsbx/canvas/slice_quads.hpp>

namespace sbx::canvas {

struct canvas_inherited_state {
  std::float_t alpha{1.0f};
  bool interactable{true};
  bool blocks_raycasts{true};
  math::vector4 clip_rect{-1e9f, -1e9f, 1e9f, 1e9f};
  bool is_pointer_in_masks{true}; // false where a mask above hides whatever is under the pointer
  bool is_scrolling{false};       // a scroll rect above is being dragged, so a press on its content is not a click
}; // struct canvas_inherited_state

struct text_shape_cache_key {
  std::string text{};
  const assets::font* font{nullptr};
  std::uint64_t font_generation{0u};
  std::float_t font_size{0.0f};
  text_align horizontal_align{};
  text_align vertical_align{};
  std::float_t line_spacing{0.0f};
  bool rich_text{false};
  bool wrap{false};
  text_overflow overflow{};
  resolved_rect rect{};

  auto operator==(const text_shape_cache_key&) const -> bool = default;
}; // struct text_shape_cache_key

struct text_shape_cache_entry {
  text_shape_cache_key key{};
  shaped_text shaped{};
}; // struct text_shape_cache_entry

class canvas_module final : public utility::noncopyable {

public:

  using dependencies = core::dependency_list<scenes::scenes_module, platform::platform_module, assets::assets_module>;

  canvas_module();

  auto update() -> void;

  [[nodiscard]] auto wants_pointer_capture() const noexcept -> bool {
    return _wants_pointer_capture;
  }

  [[nodiscard]] auto draw_list() noexcept -> canvas_draw_list& {
    return _draw_list;
  }

  [[nodiscard]] auto on_button_clicked() noexcept -> signals::signal<const scenes::node&>& {
    return _on_button_clicked;
  }

  [[nodiscard]] auto on_value_changed() noexcept -> signals::signal<const scenes::node&>& {
    return _on_value_changed;
  }

  [[nodiscard]] auto focused() const noexcept -> math::uuid {
    return _focused;
  }

  auto focus(const math::uuid& id) noexcept -> void {
    _focused = id;
  }

  [[nodiscard]] auto on_submit() noexcept -> signals::signal<const scenes::node&>& {
    return _on_submit;
  }

  [[nodiscard]] auto on_end_edit() noexcept -> signals::signal<const scenes::node&>& {
    return _on_end_edit;
  }

  [[nodiscard]] auto editing() const noexcept -> math::uuid {
    return _editing;
  }

  auto begin_edit(const math::uuid& id) -> void;

  auto end_edit() -> void;

private:

  auto _visit(scenes::scene& scene, scenes::node node, const resolved_rect& parent_rect, const canvas_inherited_state& inherited, const math::vector2& screen_size, const math::vector2& mouse_position, std::uint32_t white_texture_index, std::float_t scale_factor, const resolved_rect* rect_override, const math::matrix4x4* to_world, bool mask_clip_supported) -> void;

  struct selectable {
    math::uuid id{};
    math::vector2 center{};
  }; // struct selectable

  auto _navigate(scenes::scene& scene) -> void;

  auto _step_focus(bool is_next) -> void;

  struct dropdown_list {
    math::uuid id{};
    resolved_rect field_rect{};
    std::float_t scale_factor{1.0f};
    math::vector2 virtual_size{};
  }; // struct dropdown_list

  auto _open_dropdown_list(const math::uuid& id, const ui_dropdown& dropdown) -> void;

  auto _select_dropdown_option(const scenes::node& node, ui_dropdown& dropdown, std::int32_t index) -> void;

  auto _update_dropdown_list(scenes::scene& scene, const math::vector2& mouse_position, std::uint32_t white_texture_index, const math::vector2& screen_size) -> void;

  auto _edit_typed(const scenes::node& node, ui_input_field& field, const shaped_text& shaped) -> void;

  auto _replace_selection(ui_input_field& field, const std::string& inserted) -> void;

  auto _shape(const math::uuid& id, const ui_text& text, const resolved_rect& rect) -> const shaped_text&;

  auto _emit_text(const shaped_text& shaped, const math::color& base_color, std::float_t alpha, const math::vector2& offset, std::float_t scale_factor, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  auto _toggle(scenes::scene& scene, const scenes::node& node, ui_toggle& toggle) -> void;

  auto _add_selectable(const scenes::node& node, const resolved_rect& screen_rect, bool is_over, const math::matrix4x4* to_world) -> bool;

  auto _emit_focus_frame(const resolved_rect& screen_rect, std::uint32_t white_texture_index, std::float_t alpha, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  auto _emit_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  auto _emit_image(const resolved_rect& screen_rect, const ui_image& image, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, std::float_t scale_factor, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  auto _emit_glyph_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world, std::float_t slant) -> void;

  canvas_draw_list _draw_list{};
  std::vector<math::vector2> _fan_points{};
  std::vector<slice_quad> _slices{};
  bool _wants_pointer_capture{false};
  std::uint32_t _world_filter{0u};
  signals::signal<const scenes::node&> _on_button_clicked{};
  signals::signal<const scenes::node&> _on_value_changed{};
  signals::signal<const scenes::node&> _on_submit{};
  signals::signal<const scenes::node&> _on_end_edit{};

  std::vector<std::variant<platform::key_typed_event, platform::char_typed_event>> _typed{};
  signals::scoped_connection _key_typed_connection{};
  signals::scoped_connection _char_typed_connection{};

  math::uuid _editing{};
  std::size_t _caret{0u};
  std::size_t _anchor{0u};
  math::vector2 _edit_scroll{};
  std::float_t _blink_start{0.0f};
  bool _is_drag_selecting{false};
  std::float_t _last_click_time{-1.0f};
  math::uuid _last_click_field{};
  std::int32_t _pending_focus_step{0};

  math::uuid _open_dropdown{};
  std::int32_t _dropdown_highlight{0};
  std::int32_t _dropdown_first{0};
  std::optional<dropdown_list> _pending_list{};
  resolved_rect _open_list_screen_rect{};
  bool _is_pointer_over_list{false};

  containers::dense_map<math::uuid, text_shape_cache_entry> _text_shape_cache{};

  const scenes::scene* _last_scene{nullptr};

  math::uuid _focused{};
  std::vector<selectable> _selectables{};
  bool _is_focus_claimed{false};

  layout_resolver _layout_resolver{};

}; // class canvas_module

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_CANVAS_MODULE_HPP_
