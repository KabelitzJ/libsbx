// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_COMPONENTS_HPP_
#define LIBSBX_CANVAS_COMPONENTS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/color.hpp>
#include <libsbx/math/uuid.hpp>

#include <libsbx/assets/texture2d.hpp>
#include <libsbx/assets/font.hpp>

#include <libsbx/reflection/annotations.hpp>

#include <libsbx/scenes/annotations.hpp>

namespace sbx::canvas {

enum class [[=reflection::named]] render_mode : std::uint8_t {
  screen_space_overlay,
  screen_space_camera,
  world_space,
}; // enum class render_mode

enum class [[=reflection::named]] text_align : std::uint8_t {
  start,
  center,
  end,
}; // enum class text_align

enum class [[=reflection::named]] text_overflow : std::uint8_t {
  overflow,
  ellipsis,
}; // enum class text_overflow

struct canvas {
  render_mode mode{render_mode::screen_space_overlay};
  [[=scenes::node_reference]] math::uuid camera{};
  std::int32_t sort_order{0};
  std::float_t plane_distance{10.0f};
  std::float_t world_scale{0.001f};
  bool billboard{false};
}; // struct canvas

enum class [[=reflection::named]] canvas_scale_mode : std::uint8_t {
  constant_pixel_size,
  scale_with_screen_size,
  constant_physical_size,
}; // enum class canvas_scale_mode

struct canvas_scaler {
  canvas_scale_mode mode{canvas_scale_mode::constant_pixel_size};
  math::vector2 reference_resolution{1920.0f, 1080.0f};
  std::float_t match_width_or_height{0.0f};
}; // struct canvas_scaler

struct rect_transform {
  math::vector2 anchor_min{0.5f, 0.5f};
  math::vector2 anchor_max{0.5f, 0.5f};
  math::vector2 anchored_position{0.0f, 0.0f};
  math::vector2 size_delta{100.0f, 30.0f};
  math::vector2 pivot{0.5f, 0.5f};
}; // struct rect_transform

struct canvas_group {
  [[=reflection::range(0.0f, 1.0f)]] std::float_t alpha{1.0f};
  bool interactable{true};
  bool blocks_raycasts{true};
  bool ignore_parent_groups{false};
}; // struct canvas_group

enum class [[=reflection::named]] image_type : std::uint8_t {
  simple,
  filled_horizontal,
  filled_vertical,
  filled_radial,
  sliced,
}; // enum class image_type

/**
 * @brief A tinted rectangle or sprite.
 *
 * uv_rect holds the two corners (u0, v0, u1, v1) of the sprite part to draw, v0 at the top, so an atlas cell is a rect and swapping u0 and u1 mirrors the image.
 */
struct ui_image {
  assets::texture2d_handle sprite{};
  math::color tint{1.0f, 1.0f, 1.0f, 1.0f};
  math::vector4 uv_rect{0.0f, 0.0f, 1.0f, 1.0f};
  bool raycast_target{true};

  /** @brief How the image fills its rectangle: stretched, cut by fill_amount from one side or in a sweep around the center starting at the top, or sliced so its border keeps its size. */
  image_type type{image_type::simple};

  /** @brief How much of the image is drawn for the filled types, 0 to 1. */
  [[=reflection::range(0.0f, 1.0f)]] std::float_t fill_amount{1.0f};

  /** @brief Fills from the right, from the top, or counter clockwise instead of from the left, from the bottom, or clockwise. */
  bool fill_reverse{false};

  /** @brief Width of the left, top, right and bottom border on the canvas, for the sliced type. The corners keep this size, and only the edges and the middle stretch. */
  math::vector4 border{0.0f, 0.0f, 0.0f, 0.0f};

  /** @brief The same four borders in the sprite, as shares of uv_rect from 0 to 1. */
  math::vector4 border_uv{0.0f, 0.0f, 0.0f, 0.0f};
}; // struct ui_image

struct ui_text {
  std::string text{};
  assets::font_handle font{};
  std::float_t font_size{16.0f};
  math::color color{1.0f, 1.0f, 1.0f, 1.0f};
  text_align horizontal_align{text_align::start};
  text_align vertical_align{text_align::start};
  std::float_t line_spacing{1.0f};
  bool rich_text{false};
  bool wrap{false};
  text_overflow overflow{text_overflow::overflow};
  bool raycast_target{true};
}; // struct ui_text

struct ui_button {
  bool interactable{true};
  math::color normal_color{0.25f, 0.25f, 0.25f, 1.0f};
  math::color hovered_color{0.35f, 0.35f, 0.35f, 1.0f};
  math::color pressed_color{0.15f, 0.15f, 0.15f, 1.0f};

  [[=reflection::skip]] bool is_hovered{false};
  [[=reflection::skip]] bool is_pressed{false};
  [[=reflection::skip]] bool was_clicked{false};
}; // struct ui_button

struct ui_toggle {
  bool is_on{false};
  bool interactable{true};
  math::color on_color{0.20f, 0.55f, 0.85f, 1.0f};
  math::color off_color{0.25f, 0.25f, 0.25f, 1.0f};
  [[=scenes::node_reference]] math::uuid group{};

  [[=reflection::skip]] bool is_pressed{false};
}; // struct ui_toggle

enum class [[=reflection::named]] slider_direction : std::uint8_t {
  horizontal,
  vertical,
}; // enum class slider_direction

struct ui_slider {
  std::float_t value{0.0f};
  std::float_t min_value{0.0f};
  std::float_t max_value{1.0f};
  bool whole_numbers{false};
  bool interactable{true};
  slider_direction direction{slider_direction::horizontal};
  math::color track_color{0.15f, 0.15f, 0.15f, 1.0f};
  math::color fill_color{0.20f, 0.55f, 0.85f, 1.0f};

  [[=reflection::skip]] bool is_dragging{false};
}; // struct ui_slider

struct ui_scrollbar {
  [[=reflection::range(0.0f, 1.0f)]] std::float_t value{0.0f};
  [[=reflection::range(0.0f, 1.0f)]] std::float_t size{0.2f};
  bool interactable{true};
  slider_direction direction{slider_direction::horizontal};
  math::color track_color{0.15f, 0.15f, 0.15f, 1.0f};
  math::color handle_color{0.35f, 0.35f, 0.35f, 1.0f};

  [[=reflection::skip]] bool is_dragging{false};
}; // struct ui_scrollbar

struct ui_scroll_rect {
  [[=scenes::node_reference]] math::uuid content{};
  bool horizontal{true};
  bool vertical{true};
  math::vector2 normalized_position{0.0f, 0.0f};

  [[=reflection::skip]] bool is_dragging{false};
  [[=reflection::skip]] bool has_moved{false}; // whether the drag went far enough to scroll instead of being a click
  [[=reflection::skip]] math::vector2 drag_start_mouse{0.0f, 0.0f};
  [[=reflection::skip]] math::vector2 drag_start_normalized{0.0f, 0.0f};
}; // struct ui_scroll_rect

struct layout_element {
  std::float_t min_width{-1.0f};
  std::float_t min_height{-1.0f};
  std::float_t preferred_width{-1.0f};
  std::float_t preferred_height{-1.0f};
  std::float_t flexible_width{-1.0f};
  std::float_t flexible_height{-1.0f};
  bool ignore_layout{false};
}; // struct layout_element

enum class [[=reflection::named]] content_fit_mode : std::uint8_t {
  unconstrained,
  min_size,
  preferred_size,
}; // enum class content_fit_mode

struct content_size_fitter {
  content_fit_mode horizontal_fit{content_fit_mode::unconstrained};
  content_fit_mode vertical_fit{content_fit_mode::unconstrained};
}; // struct content_size_fitter

enum class [[=reflection::named]] layout_alignment : std::uint8_t {
  upper_left, upper_center, upper_right,
  middle_left, middle_center, middle_right,
  lower_left, lower_center, lower_right,
}; // enum class layout_alignment

struct horizontal_layout_group {
  std::float_t spacing{0.0f};
  math::vector4 padding{0.0f, 0.0f, 0.0f, 0.0f};
  layout_alignment child_alignment{layout_alignment::upper_left};
  bool control_child_width{true};
  bool control_child_height{true};
  bool child_force_expand_width{false};
  bool child_force_expand_height{false};
}; // struct horizontal_layout_group

struct vertical_layout_group {
  std::float_t spacing{0.0f};
  math::vector4 padding{0.0f, 0.0f, 0.0f, 0.0f};
  layout_alignment child_alignment{layout_alignment::upper_left};
  bool control_child_width{true};
  bool control_child_height{true};
  bool child_force_expand_width{false};
  bool child_force_expand_height{false};
}; // struct vertical_layout_group

enum class [[=reflection::named]] grid_start_corner : std::uint8_t {
  upper_left,
  upper_right,
  lower_left,
  lower_right,
}; // enum class grid_start_corner

enum class [[=reflection::named]] grid_start_axis : std::uint8_t {
  horizontal,
  vertical,
}; // enum class grid_start_axis

enum class [[=reflection::named]] grid_constraint : std::uint8_t {
  flexible,
  fixed_column_count,
  fixed_row_count,
}; // enum class grid_constraint

struct grid_layout_group {
  math::vector2 cell_size{100.0f, 100.0f};
  math::vector2 spacing{0.0f, 0.0f};
  math::vector4 padding{0.0f, 0.0f, 0.0f, 0.0f};
  layout_alignment child_alignment{layout_alignment::upper_left};
  grid_start_corner start_corner{grid_start_corner::upper_left};
  grid_start_axis start_axis{grid_start_axis::horizontal};
  grid_constraint constraint{grid_constraint::flexible};
  std::int32_t constraint_count{1};
}; // struct grid_layout_group

struct ui_mask {
  bool show_mask_graphic{false};
}; // struct ui_mask

enum class [[=reflection::named]] input_content_type : std::uint8_t {
  standard,
  integer,
  decimal,
  alphanumeric,
  email,
  password,
}; // enum class input_content_type

struct ui_input_field {
  std::string text{};
  std::string placeholder{"Enter text..."};
  assets::font_handle font{};
  std::float_t font_size{16.0f};
  math::color text_color{0.1f, 0.1f, 0.1f, 1.0f};
  math::color placeholder_color{0.5f, 0.5f, 0.5f, 1.0f};
  math::color background_color{1.0f, 1.0f, 1.0f, 1.0f};
  math::color caret_color{0.1f, 0.1f, 0.1f, 1.0f};
  math::color selection_color{0.65f, 0.8f, 1.0f, 0.75f};
  math::vector2 padding{8.0f, 4.0f};
  std::uint32_t character_limit{0u};
  input_content_type content_type{input_content_type::standard};
  bool multi_line{false};
  bool read_only{false};
  bool interactable{true};
}; // struct ui_input_field

struct ui_dropdown {
  std::vector<std::string> options{};
  std::int32_t value{0};
  assets::font_handle font{};
  std::float_t font_size{16.0f};
  math::color text_color{0.1f, 0.1f, 0.1f, 1.0f};
  math::color background_color{1.0f, 1.0f, 1.0f, 1.0f};
  math::color list_color{1.0f, 1.0f, 1.0f, 1.0f};
  math::color highlight_color{0.65f, 0.8f, 1.0f, 1.0f};
  math::vector2 padding{8.0f, 4.0f};
  std::float_t item_height{28.0f};
  std::uint32_t max_visible_items{8u};
  bool interactable{true};
}; // struct ui_dropdown

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_COMPONENTS_HPP_
