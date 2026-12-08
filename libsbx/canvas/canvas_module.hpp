// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_CANVAS_MODULE_HPP_
#define LIBSBX_CANVAS_CANVAS_MODULE_HPP_

#include <string>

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

#include <libsbx/containers/dense_map.hpp>

#include <libsbx/scenes/scene.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/canvas/components.hpp>
#include <libsbx/canvas/rect_resolve.hpp>
#include <libsbx/canvas/text_layout.hpp>
#include <libsbx/canvas/layout_resolve.hpp>
#include <libsbx/canvas/canvas_draw_list.hpp>

namespace sbx::canvas {

struct canvas_inherited_state {
  std::float_t alpha{1.0f};
  bool interactable{true};
  bool blocks_raycasts{true};
  math::vector4 clip_rect{-1e9f, -1e9f, 1e9f, 1e9f};
}; // struct canvas_inherited_state

struct text_shape_cache_key {
  std::string text{};
  const assets::font* font{nullptr};
  std::uint64_t font_generation{0u};
  std::float_t font_size{0.0f};
  text_align horizontal_align{};
  text_align vertical_align{};
  std::float_t line_spacing{0.0f};
  resolved_rect rect{};

  auto operator==(const text_shape_cache_key&) const -> bool = default;
}; // struct text_shape_cache_key

struct text_shape_cache_entry {
  text_shape_cache_key key{};
  std::vector<text_glyph> glyphs{};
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

private:

  auto _visit(scenes::scene& scene, scenes::node node, const resolved_rect& parent_rect, const canvas_inherited_state& inherited, const math::vector2& screen_size, const math::vector2& mouse_position, std::uint32_t white_texture_index, std::float_t scale_factor, const resolved_rect* rect_override, const math::matrix4x4* to_world, bool mask_clip_supported) -> void;

  struct selectable {
    math::uuid id{};
    math::vector2 center{};
  }; // struct selectable

  auto _navigate(scenes::scene& scene) -> void;

  auto _toggle(scenes::scene& scene, const scenes::node& node, ui_toggle& toggle) -> void;

  auto _add_selectable(const scenes::node& node, const resolved_rect& screen_rect, bool is_over, const math::matrix4x4* to_world) -> bool;

  auto _emit_focus_frame(const resolved_rect& screen_rect, std::uint32_t white_texture_index, std::float_t alpha, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  auto _emit_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  auto _emit_glyph_quad(const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, const math::matrix4x4* to_world) -> void;

  canvas_draw_list _draw_list{};
  bool _wants_pointer_capture{false};
  std::uint32_t _world_filter{0u};
  signals::signal<const scenes::node&> _on_button_clicked{};
  signals::signal<const scenes::node&> _on_value_changed{};

  containers::dense_map<math::uuid, text_shape_cache_entry> _text_shape_cache{};

  const scenes::scene* _last_scene{nullptr};

  math::uuid _focused{};
  std::vector<selectable> _selectables{};
  bool _is_focus_claimed{false};

  layout_resolver _layout_resolver{};

}; // class canvas_module

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_CANVAS_MODULE_HPP_
