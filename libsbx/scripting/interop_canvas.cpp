// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scripting/interop.hpp>

#include <ranges>
#include <string>

#include <cstring>
#include <filesystem>

#include <libsbx/core/engine.hpp>

#include <libsbx/math/vector4.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/canvas/canvas_module.hpp>
#include <libsbx/canvas/components.hpp>

#include <libsbx/scenes/components.hpp>

namespace sbx::scripting {

auto resolve_node(std::uint64_t uuid) -> scenes::node {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  return scene.find(math::uuid::from_value(uuid));
}

template<typename Component>
auto component_of(std::uint64_t uuid) -> memory::observer_ptr<Component> {
  auto node = resolve_node(uuid);

  return node.is_valid() ? node.try_get_component<Component>() : memory::observer_ptr<Component>{};
}

auto interop::canvas_get_focused() -> std::uint64_t {
  const auto& canvas_module = core::engine::get_module<canvas::canvas_module>();

  const auto focused = canvas_module.focused();

  return focused.value();
}

auto interop::canvas_set_focused(std::uint64_t uuid) -> void {
  core::engine::get_module<canvas::canvas_module>().focus(math::uuid::from_value(uuid));
}

auto interop::canvas_get_sort_order(std::uint64_t uuid, std::int32_t* out_value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->sort_order;
}

auto interop::canvas_set_sort_order(std::uint64_t uuid, std::int32_t value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!component) {
    return;
  }

  component->sort_order = value;
}

auto interop::canvas_get_mode(std::uint64_t uuid, std::uint32_t* out_value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = static_cast<std::uint32_t>(component->mode);
}

auto interop::canvas_set_mode(std::uint64_t uuid, std::uint32_t value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!component) {
    return;
  }

  component->mode = static_cast<canvas::render_mode>(value);
}

auto interop::canvas_get_billboard(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::canvas>(uuid);

  return component && component->billboard;
}

auto interop::canvas_set_billboard(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!component) {
    return;
  }

  component->billboard = value;
}

auto interop::canvas_get_world_scale(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->world_scale;
}

auto interop::canvas_set_world_scale(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::canvas>(uuid);

  if (!component) {
    return;
  }

  component->world_scale = value;
}

auto interop::rect_transform_get_anchor_min(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->anchor_min;
}

auto interop::rect_transform_set_anchor_min(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!value || !component) {
    return;
  }

  component->anchor_min = *value;
}

auto interop::rect_transform_get_anchor_max(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->anchor_max;
}

auto interop::rect_transform_set_anchor_max(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!value || !component) {
    return;
  }

  component->anchor_max = *value;
}

auto interop::rect_transform_get_anchored_position(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->anchored_position;
}

auto interop::rect_transform_set_anchored_position(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!value || !component) {
    return;
  }

  component->anchored_position = *value;
}

auto interop::rect_transform_get_size_delta(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->size_delta;
}

auto interop::rect_transform_set_size_delta(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!value || !component) {
    return;
  }

  component->size_delta = *value;
}

auto interop::rect_transform_get_pivot(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->pivot;
}

auto interop::rect_transform_set_pivot(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::rect_transform>(uuid);

  if (!value || !component) {
    return;
  }

  component->pivot = *value;
}

auto interop::ui_image_get_tint(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->tint;
}

auto interop::ui_image_set_tint(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (!value || !component) {
    return;
  }

  component->tint = *value;
}

auto interop::ui_image_load_sprite(std::uint64_t uuid, managed::utf8_view path) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (!component) {
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  component->sprite = assets_module.load_texture(std::filesystem::path{path.view()});
}

auto interop::ui_image_set_sprite(std::uint64_t uuid, std::uint64_t texture_uuid) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (!component) {
    return;
  }

  if (texture_uuid == 0u) {
    component->sprite = assets::texture2d_handle{};

    return;
  }

  component->sprite = core::engine::get_module<assets::assets_module>().find_texture(math::uuid::from_value(texture_uuid));
}

auto interop::ui_image_get_uv_rect(std::uint64_t uuid, math::vector4* out_value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (out_value && component) {
    *out_value = component->uv_rect;
  }
}

auto interop::ui_image_set_uv_rect(std::uint64_t uuid, math::vector4* value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (value && component) {
    component->uv_rect = *value;
  }
}

auto interop::ui_image_get_type(std::uint64_t uuid) -> std::uint32_t {
  auto component = component_of<canvas::ui_image>(uuid);

  return component ? static_cast<std::uint32_t>(component->type) : 0u;
}

auto interop::ui_image_set_type(std::uint64_t uuid, std::uint32_t value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (component && value <= static_cast<std::uint32_t>(canvas::image_type::sliced)) {
    component->type = static_cast<canvas::image_type>(value);
  }
}

auto interop::ui_image_get_fill_amount(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (out_value && component) {
    *out_value = component->fill_amount;
  }
}

auto interop::ui_image_set_fill_amount(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (component) {
    component->fill_amount = std::clamp(value, 0.0f, 1.0f);
  }
}

auto interop::ui_image_get_fill_reverse(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_image>(uuid);

  return component && component->fill_reverse;
}

auto interop::ui_image_set_fill_reverse(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (component) {
    component->fill_reverse = value;
  }
}

auto interop::ui_image_get_border(std::uint64_t uuid, math::vector4* out_value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (out_value && component) {
    *out_value = component->border;
  }
}

auto interop::ui_image_set_border(std::uint64_t uuid, math::vector4* value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (value && component) {
    component->border = *value;
  }
}

auto interop::ui_image_get_border_uv(std::uint64_t uuid, math::vector4* out_value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (out_value && component) {
    *out_value = component->border_uv;
  }
}

auto interop::ui_image_set_border_uv(std::uint64_t uuid, math::vector4* value) -> void {
  auto component = component_of<canvas::ui_image>(uuid);

  if (value && component) {
    component->border_uv = *value;
  }
}

auto interop::ui_text_get_text(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!component) {
    return result.write("");
  }

  return result.write(component->text);
}

auto interop::ui_text_set_text(std::uint64_t uuid, managed::utf8_view value) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!component) {
    return;
  }

  component->text = value.str();
}

auto interop::ui_text_get_font_size(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->font_size;
}

auto interop::ui_text_set_font_size(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!component) {
    return;
  }

  component->font_size = value;
}

auto interop::ui_text_load_font(std::uint64_t uuid, managed::utf8_view path) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!component) {
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  component->font = assets_module.load_font(std::filesystem::path{path.view()});
}

auto interop::ui_text_get_color(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->color;
}

auto interop::ui_text_set_color(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!value || !component) {
    return;
  }

  component->color = *value;
}

auto interop::ui_button_get_interactable(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_button>(uuid);

  return component && component->interactable;
}

auto interop::ui_button_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!component) {
    return;
  }

  component->interactable = value;
}

auto interop::ui_button_get_normal_color(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->normal_color;
}

auto interop::ui_button_set_normal_color(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!value || !component) {
    return;
  }

  component->normal_color = *value;
}

auto interop::ui_button_get_hovered_color(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->hovered_color;
}

auto interop::ui_button_set_hovered_color(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!value || !component) {
    return;
  }

  component->hovered_color = *value;
}

auto interop::ui_button_get_pressed_color(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->pressed_color;
}

auto interop::ui_button_set_pressed_color(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_button>(uuid);

  if (!value || !component) {
    return;
  }

  component->pressed_color = *value;
}

auto interop::ui_button_get_is_hovered(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_button>(uuid);

  return component && component->is_hovered;
}

auto interop::ui_button_get_is_pressed(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_button>(uuid);

  return component && component->is_pressed;
}

auto interop::ui_button_get_was_clicked(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_button>(uuid);

  return component && component->was_clicked;
}

auto interop::canvas_group_get_alpha(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::canvas_group>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->alpha;
}

auto interop::canvas_group_set_alpha(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::canvas_group>(uuid);

  if (!component) {
    return;
  }

  component->alpha = value;
}

auto interop::canvas_group_get_interactable(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::canvas_group>(uuid);

  return component && component->interactable;
}

auto interop::canvas_group_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::canvas_group>(uuid);

  if (!component) {
    return;
  }

  component->interactable = value;
}

auto interop::canvas_group_get_blocks_raycasts(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::canvas_group>(uuid);

  return component && component->blocks_raycasts;
}

auto interop::canvas_group_set_blocks_raycasts(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::canvas_group>(uuid);

  if (!component) {
    return;
  }

  component->blocks_raycasts = value;
}

auto interop::canvas_group_get_ignore_parent_groups(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::canvas_group>(uuid);

  return component && component->ignore_parent_groups;
}

auto interop::canvas_group_set_ignore_parent_groups(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::canvas_group>(uuid);

  if (!component) {
    return;
  }

  component->ignore_parent_groups = value;
}

auto interop::canvas_scaler_get_mode(std::uint64_t uuid) -> std::uint32_t {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  return component ? static_cast<std::uint32_t>(component->mode) : 0u;
}

auto interop::canvas_scaler_set_mode(std::uint64_t uuid, std::uint32_t value) -> void {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  if (!component || value > static_cast<std::uint32_t>(canvas::canvas_scale_mode::constant_physical_size)) {
    return;
  }

  component->mode = static_cast<canvas::canvas_scale_mode>(value);
}

auto interop::canvas_scaler_get_reference_resolution(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->reference_resolution;
}

auto interop::canvas_scaler_set_reference_resolution(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  if (!value || !component) {
    return;
  }

  component->reference_resolution = *value;
}

auto interop::canvas_scaler_get_match_width_or_height(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->match_width_or_height;
}

auto interop::canvas_scaler_set_match_width_or_height(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  if (!component) {
    return;
  }

  component->match_width_or_height = value;
}

auto interop::canvas_scaler_get_scale_factor(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::canvas_scaler>(uuid);

  if (!out_value || !component) {
    return;
  }

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  const auto& extent = scenes_module.view().target_extent;

  *out_value = canvas::resolve_scale_factor(*component, math::vector2{static_cast<std::float_t>(extent.x()), static_cast<std::float_t>(extent.y())});
}

auto interop::canvas_wants_pointer_capture() -> managed::bool32 {
  auto& canvas_module = core::engine::get_module<canvas::canvas_module>();

  return canvas_module.wants_pointer_capture();
}

auto interop::ui_toggle_get_is_on(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_toggle>(uuid);

  return component && component->is_on;
}

auto interop::ui_toggle_set_is_on(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_toggle>(uuid);

  if (!component) {
    return;
  }

  component->is_on = value;
}

auto interop::ui_toggle_get_interactable(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_toggle>(uuid);

  return component && component->interactable;
}

auto interop::ui_toggle_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_toggle>(uuid);

  if (!component) {
    return;
  }

  component->interactable = value;
}

auto interop::ui_slider_get_value(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->value;
}

auto interop::ui_slider_set_value(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!component) {
    return;
  }

  component->value = value;
}

auto interop::ui_slider_get_min_value(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->min_value;
}

auto interop::ui_slider_set_min_value(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!component) {
    return;
  }

  component->min_value = value;
}

auto interop::ui_slider_get_max_value(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->max_value;
}

auto interop::ui_slider_set_max_value(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!component) {
    return;
  }

  component->max_value = value;
}

auto interop::ui_slider_get_whole_numbers(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_slider>(uuid);

  return component && component->whole_numbers;
}

auto interop::ui_slider_set_whole_numbers(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!component) {
    return;
  }

  component->whole_numbers = value;
}

auto interop::ui_slider_get_interactable(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_slider>(uuid);

  return component && component->interactable;
}

auto interop::ui_slider_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_slider>(uuid);

  if (!component) {
    return;
  }

  component->interactable = value;
}

auto interop::ui_scrollbar_get_value(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_scrollbar>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->value;
}

auto interop::ui_scrollbar_set_value(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_scrollbar>(uuid);

  if (!component) {
    return;
  }

  component->value = value;
}

auto interop::ui_scrollbar_get_size(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_scrollbar>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->size;
}

auto interop::ui_scrollbar_set_size(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_scrollbar>(uuid);

  if (!component) {
    return;
  }

  component->size = value;
}

auto interop::ui_scrollbar_get_interactable(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_scrollbar>(uuid);

  return component && component->interactable;
}

auto interop::ui_scrollbar_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_scrollbar>(uuid);

  if (!component) {
    return;
  }

  component->interactable = value;
}

auto interop::ui_scroll_rect_get_normalized_position(std::uint64_t uuid, math::vector2* out_value) -> void {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->normalized_position;
}

auto interop::ui_scroll_rect_set_normalized_position(std::uint64_t uuid, math::vector2* value) -> void {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  if (!value || !component) {
    return;
  }

  component->normalized_position = *value;
}

auto interop::ui_scroll_rect_get_horizontal(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  return component && component->horizontal;
}

auto interop::ui_scroll_rect_set_horizontal(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  if (!component) {
    return;
  }

  component->horizontal = value;
}

auto interop::ui_scroll_rect_get_vertical(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  return component && component->vertical;
}

auto interop::ui_scroll_rect_set_vertical(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  if (!component) {
    return;
  }

  component->vertical = value;
}

auto interop::ui_scroll_rect_set_content(std::uint64_t uuid, std::uint64_t content) -> void {
  auto component = component_of<canvas::ui_scroll_rect>(uuid);

  if (!component) {
    return;
  }

  component->content = math::uuid::from_value(content);
}

auto interop::ui_text_get_alignment(std::uint64_t uuid, std::uint32_t* out_horizontal, std::uint32_t* out_vertical) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!out_horizontal || !out_vertical || !component) {
    return;
  }

  *out_horizontal = static_cast<std::uint32_t>(component->horizontal_align);
  *out_vertical = static_cast<std::uint32_t>(component->vertical_align);
}

auto interop::ui_text_set_alignment(std::uint64_t uuid, std::uint32_t horizontal, std::uint32_t vertical) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!component) {
    return;
  }

  component->horizontal_align = static_cast<canvas::text_align>(horizontal);
  component->vertical_align = static_cast<canvas::text_align>(vertical);
}

auto interop::ui_input_field_get_text(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return result.write("");
  }

  return result.write(component->text);
}

auto interop::ui_input_field_set_text(std::uint64_t uuid, managed::utf8_view value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return;
  }

  component->text = value.str();
}

auto interop::ui_input_field_get_placeholder(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return result.write("");
  }

  return result.write(component->placeholder);
}

auto interop::ui_input_field_set_placeholder(std::uint64_t uuid, managed::utf8_view value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return;
  }

  component->placeholder = value.str();
}

auto interop::ui_input_field_get_options(std::uint64_t uuid, std::uint32_t* out_content_type, std::uint32_t* out_character_limit, std::uint32_t* out_flags) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!out_content_type || !out_character_limit || !out_flags || !component) {
    return;
  }

  *out_content_type = static_cast<std::uint32_t>(component->content_type);
  *out_character_limit = component->character_limit;
  *out_flags = (component->multi_line ? 1u : 0u) | (component->read_only ? 2u : 0u) | (component->interactable ? 4u : 0u);
}

auto interop::ui_input_field_set_options(std::uint64_t uuid, std::uint32_t content_type, std::uint32_t character_limit, std::uint32_t flags) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return;
  }

  component->content_type = static_cast<canvas::input_content_type>(content_type);
  component->character_limit = character_limit;
  component->multi_line = (flags & 1u) != 0u;
  component->read_only = (flags & 2u) != 0u;
  component->interactable = (flags & 4u) != 0u;
}

auto interop::ui_input_field_load_font(std::uint64_t uuid, managed::utf8_view path) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  component->font = assets_module.load_font(std::filesystem::path{path.view()});
}

auto interop::ui_input_field_get_font_size(std::uint64_t uuid, std::float_t* out_value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->font_size;
}

auto interop::ui_input_field_set_font_size(std::uint64_t uuid, std::float_t value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!component) {
    return;
  }

  component->font_size = value;
}

auto interop::ui_input_field_get_text_color(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->text_color;
}

auto interop::ui_input_field_set_text_color(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!value || !component) {
    return;
  }

  component->text_color = *value;
  component->caret_color = *value;
}

auto interop::ui_input_field_get_background_color(std::uint64_t uuid, math::color* out_value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = component->background_color;
}

auto interop::ui_input_field_set_background_color(std::uint64_t uuid, math::color* value) -> void {
  auto component = component_of<canvas::ui_input_field>(uuid);

  if (!value || !component) {
    return;
  }

  component->background_color = *value;
}

auto interop::ui_input_field_is_editing(std::uint64_t uuid) -> managed::bool32 {
  const auto& canvas_module = core::engine::get_module<canvas::canvas_module>();

  return canvas_module.editing() == math::uuid::from_value(uuid);
}

auto interop::ui_input_field_set_editing(std::uint64_t uuid, managed::bool32 is_editing) -> void {
  auto& canvas_module = core::engine::get_module<canvas::canvas_module>();

  const auto id = math::uuid::from_value(uuid);

  if (is_editing) {
    canvas_module.begin_edit(id);
  } else if (canvas_module.editing() == id) {
    canvas_module.end_edit();
  }
}

auto interop::ui_dropdown_get_options(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t {
  auto component = component_of<canvas::ui_dropdown>(uuid);

  if (!component) {
    return result.write("");
  }

  return result.write(std::views::join_with(component->options, '\n') | std::ranges::to<std::string>());
}

auto interop::ui_dropdown_set_options(std::uint64_t uuid, managed::utf8_view value) -> void {
  auto component = component_of<canvas::ui_dropdown>(uuid);

  if (!component) {
    return;
  }

  const auto text = value.str();

  component->options.clear();

  if (text.empty()) {
    return;
  }

  for (const auto line : std::views::split(text, '\n')) {
    component->options.emplace_back(line.begin(), line.end());
  }
}

auto interop::ui_dropdown_get_value(std::uint64_t uuid) -> std::int32_t {
  auto component = component_of<canvas::ui_dropdown>(uuid);

  return component ? component->value : 0;
}

auto interop::ui_dropdown_set_value(std::uint64_t uuid, std::int32_t value) -> void {
  auto component = component_of<canvas::ui_dropdown>(uuid);

  if (!component) {
    return;
  }

  component->value = value;
}

auto interop::ui_text_get_formatting(std::uint64_t uuid, std::uint32_t* out_rich_text, std::uint32_t* out_wrap, std::uint32_t* out_overflow) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!out_rich_text || !out_wrap || !out_overflow || !component) {
    return;
  }

  *out_rich_text = component->rich_text ? 1u : 0u;
  *out_wrap = component->wrap ? 1u : 0u;
  *out_overflow = static_cast<std::uint32_t>(component->overflow);
}

auto interop::ui_text_set_formatting(std::uint64_t uuid, std::uint32_t rich_text, std::uint32_t wrap, std::uint32_t overflow) -> void {
  auto component = component_of<canvas::ui_text>(uuid);

  if (!component) {
    return;
  }

  component->rich_text = rich_text != 0u;
  component->wrap = wrap != 0u;
  component->overflow = static_cast<canvas::text_overflow>(overflow);
}

auto interop::ui_mask_get_show_mask_graphic(std::uint64_t uuid) -> managed::bool32 {
  auto component = component_of<canvas::ui_mask>(uuid);

  return component && component->show_mask_graphic;
}

auto interop::ui_mask_set_show_mask_graphic(std::uint64_t uuid, managed::bool32 value) -> void {
  auto component = component_of<canvas::ui_mask>(uuid);

  if (!component) {
    return;
  }

  component->show_mask_graphic = value;
}

// horizontal_layout_group and vertical_layout_group share every field.
template<typename Group>
auto read_layout_group(const Group& group) -> layout_group_data {
  return layout_group_data{
    .spacing = group.spacing,
    .padding_left = group.padding.x(),
    .padding_top = group.padding.y(),
    .padding_right = group.padding.z(),
    .padding_bottom = group.padding.w(),
    .child_alignment = static_cast<std::uint32_t>(group.child_alignment),
    .control_child_width = group.control_child_width ? 1u : 0u,
    .control_child_height = group.control_child_height ? 1u : 0u,
    .child_force_expand_width = group.child_force_expand_width ? 1u : 0u,
    .child_force_expand_height = group.child_force_expand_height ? 1u : 0u
  };
}

template<typename Group>
auto write_layout_group(Group& group, const layout_group_data& value) -> void {
  group.spacing = value.spacing;
  group.padding = math::vector4{value.padding_left, value.padding_top, value.padding_right, value.padding_bottom};
  group.child_alignment = static_cast<canvas::layout_alignment>(value.child_alignment);
  group.control_child_width = value.control_child_width != 0u;
  group.control_child_height = value.control_child_height != 0u;
  group.child_force_expand_width = value.child_force_expand_width != 0u;
  group.child_force_expand_height = value.child_force_expand_height != 0u;
}

auto interop::layout_group_get(std::uint64_t uuid, managed::bool32 vertical, layout_group_data* out_value) -> void {
  auto node = resolve_node(uuid);

  if (!out_value || !node.is_valid()) {
    return;
  }

  if (vertical) {
    if (auto component = node.try_get_component<canvas::vertical_layout_group>()) {
      *out_value = read_layout_group(*component);
    }
  } else if (auto component = node.try_get_component<canvas::horizontal_layout_group>()) {
    *out_value = read_layout_group(*component);
  }
}

auto interop::layout_group_set(std::uint64_t uuid, managed::bool32 vertical, const layout_group_data* value) -> void {
  auto node = resolve_node(uuid);

  if (!value || !node.is_valid()) {
    return;
  }

  if (vertical) {
    if (auto component = node.try_get_component<canvas::vertical_layout_group>()) {
      write_layout_group(*component, *value);
    }
  } else if (auto component = node.try_get_component<canvas::horizontal_layout_group>()) {
    write_layout_group(*component, *value);
  }
}

auto interop::layout_element_get(std::uint64_t uuid, layout_element_data* out_value) -> void {
  auto component = component_of<canvas::layout_element>(uuid);

  if (!out_value || !component) {
    return;
  }

  *out_value = layout_element_data{
    .min_width = component->min_width,
    .min_height = component->min_height,
    .preferred_width = component->preferred_width,
    .preferred_height = component->preferred_height,
    .flexible_width = component->flexible_width,
    .flexible_height = component->flexible_height,
    .ignore_layout = component->ignore_layout ? 1u : 0u
  };
}

auto interop::layout_element_set(std::uint64_t uuid, const layout_element_data* value) -> void {
  auto component = component_of<canvas::layout_element>(uuid);

  if (!value || !component) {
    return;
  }

  component->min_width = value->min_width;
  component->min_height = value->min_height;
  component->preferred_width = value->preferred_width;
  component->preferred_height = value->preferred_height;
  component->flexible_width = value->flexible_width;
  component->flexible_height = value->flexible_height;
  component->ignore_layout = value->ignore_layout != 0u;
}

auto interop::content_size_fitter_get(std::uint64_t uuid, std::uint32_t* out_horizontal, std::uint32_t* out_vertical) -> void {
  auto component = component_of<canvas::content_size_fitter>(uuid);

  if (!out_horizontal || !out_vertical || !component) {
    return;
  }

  *out_horizontal = static_cast<std::uint32_t>(component->horizontal_fit);
  *out_vertical = static_cast<std::uint32_t>(component->vertical_fit);
}

auto interop::content_size_fitter_set(std::uint64_t uuid, std::uint32_t horizontal, std::uint32_t vertical) -> void {
  auto component = component_of<canvas::content_size_fitter>(uuid);

  if (!component) {
    return;
  }

  component->horizontal_fit = static_cast<canvas::content_fit_mode>(horizontal);
  component->vertical_fit = static_cast<canvas::content_fit_mode>(vertical);
}

} // namespace sbx::scripting
