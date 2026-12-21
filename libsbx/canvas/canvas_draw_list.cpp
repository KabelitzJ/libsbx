// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/canvas_draw_list.hpp>

namespace sbx::canvas {

auto to_ndc(const math::vector2& pixel, const math::vector2& screen_size) -> math::vector4 {
  return math::vector4{
    (pixel.x() / screen_size.x()) * 2.0f - 1.0f,
    (pixel.y() / screen_size.y()) * 2.0f - 1.0f,
    0.0f,
    1.0f
  };
}

auto push_quad(std::vector<canvas_vertex>& vertices, const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, std::float_t slant = 0.0f) -> void {
  const auto top_right = math::vector2{top_left.x() + size.x() + slant, top_left.y()};
  const auto bottom_left = math::vector2{top_left.x(), top_left.y() + size.y()};
  const auto bottom_right = math::vector2{top_left.x() + size.x(), top_left.y() + size.y()};

  const auto ndc_top_left = to_ndc(math::vector2{top_left.x() + slant, top_left.y()}, screen_size);
  const auto ndc_top_right = to_ndc(top_right, screen_size);
  const auto ndc_bottom_left = to_ndc(bottom_left, screen_size);
  const auto ndc_bottom_right = to_ndc(bottom_right, screen_size);

  const auto uv_top_left = math::vector2{uv_rect.x(), uv_rect.y()};
  const auto uv_top_right = math::vector2{uv_rect.z(), uv_rect.y()};
  const auto uv_bottom_left = math::vector2{uv_rect.x(), uv_rect.w()};
  const auto uv_bottom_right = math::vector2{uv_rect.z(), uv_rect.w()};

  vertices.push_back(canvas_vertex{ndc_top_left, color, uv_top_left, texture_index, 0u, clip_rect});
  vertices.push_back(canvas_vertex{ndc_bottom_left, color, uv_bottom_left, texture_index, 0u, clip_rect});
  vertices.push_back(canvas_vertex{ndc_top_right, color, uv_top_right, texture_index, 0u, clip_rect});

  vertices.push_back(canvas_vertex{ndc_top_right, color, uv_top_right, texture_index, 0u, clip_rect});
  vertices.push_back(canvas_vertex{ndc_bottom_left, color, uv_bottom_left, texture_index, 0u, clip_rect});
  vertices.push_back(canvas_vertex{ndc_bottom_right, color, uv_bottom_right, texture_index, 0u, clip_rect});
}

auto canvas_draw_list::add_quad(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect) -> void {
  push_quad(_is_overlay ? _overlay_vertices : _vertices, top_left, size, uv_rect, texture_index, color, screen_size, clip_rect);
}

auto canvas_draw_list::add_glyph_quad(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect, std::float_t slant) -> void {
  push_quad(_is_overlay ? _overlay_glyph_vertices : _glyph_vertices, top_left, size, uv_rect, texture_index, color, screen_size, clip_rect, slant);
}

static auto fan_uv(const math::vector2& unit, const math::vector4& uv_rect) -> math::vector2 {
  return math::vector2{uv_rect.x() + (uv_rect.z() - uv_rect.x()) * unit.x(), uv_rect.y() + (uv_rect.w() - uv_rect.y()) * unit.y()};
}

auto canvas_draw_list::add_fan(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::span<const math::vector2> points, std::uint32_t texture_index, const math::color& color, const math::vector2& screen_size, const math::vector4& clip_rect) -> void {
  auto& vertices = _is_overlay ? _overlay_vertices : _vertices;

  const auto center = math::vector2{0.5f, 0.5f};

  const auto push = [&](const math::vector2& unit) {
    const auto pixel = math::vector2{top_left.x() + unit.x() * size.x(), top_left.y() + unit.y() * size.y()};

    vertices.push_back(canvas_vertex{to_ndc(pixel, screen_size), color, fan_uv(unit, uv_rect), texture_index, 0u, clip_rect});
  };

  for (auto i = std::size_t{1}; i < points.size(); ++i) {
    push(center);
    push(points[i - 1u]);
    push(points[i]);
  }
}

auto to_world_position(const math::vector2& local_position, const math::matrix4x4& to_world) -> math::vector4 {
  return to_world * math::vector4{local_position.x(), local_position.y(), 0.0f, 1.0f};
}

auto push_quad_world(std::vector<canvas_vertex>& vertices, const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect, std::float_t slant = 0.0f) -> void {
  const auto top_right = math::vector2{top_left.x() + size.x() + slant, top_left.y()};
  const auto bottom_left = math::vector2{top_left.x(), top_left.y() + size.y()};
  const auto bottom_right = math::vector2{top_left.x() + size.x(), top_left.y() + size.y()};

  const auto world_top_left = to_world_position(math::vector2{top_left.x() + slant, top_left.y()}, to_world);
  const auto world_top_right = to_world_position(top_right, to_world);
  const auto world_bottom_left = to_world_position(bottom_left, to_world);
  const auto world_bottom_right = to_world_position(bottom_right, to_world);

  const auto uv_top_left = math::vector2{uv_rect.x(), uv_rect.y()};
  const auto uv_top_right = math::vector2{uv_rect.z(), uv_rect.y()};
  const auto uv_bottom_left = math::vector2{uv_rect.x(), uv_rect.w()};
  const auto uv_bottom_right = math::vector2{uv_rect.z(), uv_rect.w()};

  vertices.push_back(canvas_vertex{world_top_left, color, uv_top_left, texture_index, filter, clip_rect});
  vertices.push_back(canvas_vertex{world_bottom_left, color, uv_bottom_left, texture_index, filter, clip_rect});
  vertices.push_back(canvas_vertex{world_top_right, color, uv_top_right, texture_index, filter, clip_rect});

  vertices.push_back(canvas_vertex{world_top_right, color, uv_top_right, texture_index, filter, clip_rect});
  vertices.push_back(canvas_vertex{world_bottom_left, color, uv_bottom_left, texture_index, filter, clip_rect});
  vertices.push_back(canvas_vertex{world_bottom_right, color, uv_bottom_right, texture_index, filter, clip_rect});
}

auto canvas_draw_list::add_quad_world(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect) -> void {
  push_quad_world(_world_vertices, top_left, size, uv_rect, texture_index, color, to_world, filter, clip_rect);
}

auto canvas_draw_list::add_fan_world(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::span<const math::vector2> points, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect) -> void {
  const auto center = math::vector2{0.5f, 0.5f};

  const auto push = [&](const math::vector2& unit) {
    const auto local = math::vector2{top_left.x() + unit.x() * size.x(), top_left.y() + unit.y() * size.y()};

    _world_vertices.push_back(canvas_vertex{to_world_position(local, to_world), color, fan_uv(unit, uv_rect), texture_index, filter, clip_rect});
  };

  for (auto i = std::size_t{1}; i < points.size(); ++i) {
    push(center);
    push(points[i - 1u]);
    push(points[i]);
  }
}

auto canvas_draw_list::add_glyph_quad_world(const math::vector2& top_left, const math::vector2& size, const math::vector4& uv_rect, std::uint32_t texture_index, const math::color& color, const math::matrix4x4& to_world, std::uint32_t filter, const math::vector4& clip_rect, std::float_t slant) -> void {
  push_quad_world(_world_glyph_vertices, top_left, size, uv_rect, texture_index, color, to_world, filter, clip_rect, slant);
}

auto to_billboard(std::vector<canvas_vertex>& vertices, std::size_t first, const math::vector3& pivot, const math::matrix4x4& camera_world) -> void {
  const auto right = math::vector3::normalized(math::vector3{camera_world[0]});
  const auto up = math::vector3::normalized(math::vector3{camera_world[1]});
  const auto back = math::vector3::normalized(math::vector3{camera_world[2]});

  for (auto index = first; index < vertices.size(); ++index) {
    auto& vertex = vertices[index];

    const auto offset = math::vector3{vertex.position} - pivot;

    vertex.position = math::vector4{math::vector3::dot(offset, right), math::vector3::dot(offset, up), math::vector3::dot(offset, back), 1.0f};
    vertex.filter |= billboard_filter_bit;
    vertex.clip_rect = math::vector4{pivot, 0.0f};
  }
}

auto canvas_draw_list::make_billboards(std::size_t first_vertex, std::size_t first_glyph_vertex, const math::vector3& pivot, const math::matrix4x4& camera_world) -> void {
  to_billboard(_world_vertices, first_vertex, pivot, camera_world);
  to_billboard(_world_glyph_vertices, first_glyph_vertex, pivot, camera_world);
}

} // namespace sbx::canvas
