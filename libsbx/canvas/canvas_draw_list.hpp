// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_CANVAS_DRAW_LIST_HPP_
#define LIBSBX_CANVAS_CANVAS_DRAW_LIST_HPP_

#include <cstddef>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/color.hpp>
#include <libsbx/math/matrix4x4.hpp>

namespace sbx::canvas {

struct canvas_vertex {
  math::vector4 position;
  math::color color;
  math::vector2 uv;
  std::uint32_t texture_index;
  std::uint32_t filter;
  math::vector4 clip_rect;
}; // struct canvas_vertex

inline constexpr auto camera_filter_bit = std::uint32_t{0x80000000u};
inline constexpr auto billboard_filter_bit = std::uint32_t{0x40000000u};
inline constexpr auto bold_glyph_bit = std::uint32_t{0x80000000u};

static_assert(sizeof(canvas_vertex) == 64u, "canvas_vertex must stay byte-mirrored with shaders/passes/canvas.slang's canvas_vertex struct");

class canvas_draw_list final {

public:

  auto add_quad(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect) -> void;

  /** @brief Draws the triangle fan between the center of the rect and each pair of consecutive points, which are given in unit square coordinates of the rect, with texture coordinates interpolated from uv_rect. */
  auto add_fan(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::span<const math::vector2> points, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect) -> void;

  /** @brief add_fan() for a canvas placed in the world. */
  auto add_fan_world(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::span<const math::vector2> points, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect) -> void;

  auto add_glyph_quad(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, std::float_t slant) -> void;

  auto add_quad_world(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect) -> void;

  auto add_glyph_quad_world(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect, std::float_t slant) -> void;

  auto make_billboards(std::size_t first_vertex, std::size_t first_glyph_vertex, const math::vector3& pivot, const math::matrix4x4& camera_world) -> void;

  [[nodiscard]] auto vertices() const noexcept -> const std::vector<canvas_vertex>& {
    return _vertices;
  }

  [[nodiscard]] auto glyph_vertices() const noexcept -> const std::vector<canvas_vertex>& {
    return _glyph_vertices;
  }

  [[nodiscard]] auto overlay_vertices() const noexcept -> const std::vector<canvas_vertex>& {
    return _overlay_vertices;
  }

  [[nodiscard]] auto overlay_glyph_vertices() const noexcept -> const std::vector<canvas_vertex>& {
    return _overlay_glyph_vertices;
  }

  auto set_overlay(bool is_overlay) noexcept -> void {
    _is_overlay = is_overlay;
  }

  [[nodiscard]] auto world_vertices() const noexcept -> const std::vector<canvas_vertex>& {
    return _world_vertices;
  }

  [[nodiscard]] auto world_glyph_vertices() const noexcept -> const std::vector<canvas_vertex>& {
    return _world_glyph_vertices;
  }

  auto clear() noexcept -> void {
    _vertices.clear();
    _glyph_vertices.clear();
    _overlay_vertices.clear();
    _overlay_glyph_vertices.clear();
    _is_overlay = false;
    _world_vertices.clear();
    _world_glyph_vertices.clear();
  }

private:

  std::vector<canvas_vertex> _vertices{};
  std::vector<canvas_vertex> _glyph_vertices{};
  std::vector<canvas_vertex> _overlay_vertices{};
  std::vector<canvas_vertex> _overlay_glyph_vertices{};
  bool _is_overlay{false};
  std::vector<canvas_vertex> _world_vertices{};
  std::vector<canvas_vertex> _world_glyph_vertices{};

}; // class canvas_draw_list

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_CANVAS_DRAW_LIST_HPP_
