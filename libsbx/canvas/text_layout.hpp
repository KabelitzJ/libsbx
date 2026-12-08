// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_TEXT_LAYOUT_HPP_
#define LIBSBX_CANVAS_TEXT_LAYOUT_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/color.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/assets/texture2d.hpp>

#include <libsbx/canvas/components.hpp>
#include <libsbx/canvas/rect_resolve.hpp>

namespace sbx::canvas {

struct text_glyph {
  resolved_rect rect;
  math::vector4 uv_rect;
  memory::observer_ptr<const assets::texture2d> texture;
  assets::texture2d_handle image;
  std::optional<math::color> color;
  std::float_t slant;
  bool is_bold;
}; // struct text_glyph

struct text_caret {
  std::size_t offset;
  math::vector2 position;
  std::float_t height;
}; // struct text_caret

struct shaped_text {
  std::vector<text_glyph> glyphs;
  std::vector<text_caret> carets;
}; // struct shaped_text

[[nodiscard]] auto next_codepoint(const std::string& text, std::size_t& i) -> std::uint32_t;

[[nodiscard]] auto shape_text(const ui_text& text, const resolved_rect& rect) -> shaped_text;

[[nodiscard]] auto caret_at(const shaped_text& shaped, std::size_t offset) -> std::optional<text_caret>;

[[nodiscard]] auto offset_at(const shaped_text& shaped, const math::vector2& point) -> std::size_t;

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_TEXT_LAYOUT_HPP_
