// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/font.hpp>

#include <algorithm>
#include <memory>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

namespace sbx::assets {

auto rasterize_sdf_glyph(const stbtt_fontinfo& info, std::float_t scale, std::uint32_t codepoint) -> sdf_glyph_bitmap {
  auto result = sdf_glyph_bitmap{};

  auto advance_units = std::int32_t{0};
  auto left_side_bearing_units = std::int32_t{0};

  stbtt_GetCodepointHMetrics(&info, static_cast<std::int32_t>(codepoint), &advance_units, &left_side_bearing_units);

  result.advance = static_cast<std::float_t>(advance_units) * scale;

  auto* bitmap = stbtt_GetCodepointSDF(&info, scale, static_cast<std::int32_t>(codepoint), font_sdf_padding, font_sdf_onedge_value, font_sdf_pixel_dist_scale, &result.width, &result.height, &result.xoff, &result.yoff);

  if (bitmap != nullptr) {
    result.pixels.assign(bitmap, bitmap + static_cast<std::size_t>(result.width) * static_cast<std::size_t>(result.height));
    stbtt_FreeSDF(bitmap, nullptr);
  } else {
    result.width = 0;
    result.height = 0;
  }

  return result;
}

auto font::glyph_for(std::uint32_t codepoint) const -> memory::observer_ptr<const glyph> {
  if (const auto own = _own_glyph(codepoint)) {
    return own;
  }

  for (const auto& fallback : _fallbacks) {
    if (!fallback.is_valid()) {
      continue;
    }

    if (const auto found = fallback->_own_glyph(codepoint)) {
      return found;
    }
  }

  return nullptr;
}

auto font::kerning(std::uint32_t left, std::uint32_t right) const -> std::float_t {
  if (_font_data.empty()) {
    return 0.0f;
  }

  return static_cast<std::float_t>(stbtt_GetCodepointKernAdvance(&_info, static_cast<std::int32_t>(left), static_cast<std::int32_t>(right))) * _unit_scale;
}

auto font::_finalize_content(std::vector<glyph> glyphs, std::uint32_t first_codepoint, std::float_t line_height, std::float_t ascent, std::float_t descent, std::float_t reference_size, std::vector<unsigned char> font_data) -> void {
  _font_data = std::move(font_data);
  _reference_size = reference_size;

  if (_font_data.empty() || !stbtt_InitFont(&_info, _font_data.data(), stbtt_GetFontOffsetForIndex(_font_data.data(), 0))) {
    _font_data.clear();
  } else {
    _unit_scale = stbtt_ScaleForPixelHeight(&_info, reference_size) / reference_size;
  }

  _glyphs.clear();

  for (auto index = std::size_t{0u}; index < glyphs.size(); ++index) {
    const auto codepoint = first_codepoint + static_cast<std::uint32_t>(index);

    // A codepoint the font lacks bakes as its missing-glyph box, which would hide the fallback fonts' glyph.
    if (!_font_data.empty() && stbtt_FindGlyphIndex(&_info, static_cast<std::int32_t>(codepoint)) == 0) {
      continue;
    }

    auto& entry = _glyphs.emplace(codepoint, glyphs[index]).first->second;
    entry.texture = memory::make_observer<const texture2d>(*_atlas);
  }

  for (auto& page : _pages) {
    std::ranges::fill(page.pixels, std::byte{0u});
    page.cursor_x = 0u;
    page.cursor_y = 0u;
    page.row_height = 0u;
    page.is_dirty = false;
  }

  _line_height = line_height;
  _ascent = ascent;
  _descent = descent;
  _bump_generation();
}

auto font::_own_glyph(std::uint32_t codepoint) const -> memory::observer_ptr<const glyph> {
  if (const auto entry = _glyphs.find(codepoint); entry != _glyphs.end()) {
    return memory::make_observer<const glyph>(entry->second);
  }

  if (_font_data.empty() || stbtt_FindGlyphIndex(&_info, static_cast<std::int32_t>(codepoint)) == 0) {
    return nullptr;
  }

  const auto bitmap = rasterize_sdf_glyph(_info, _unit_scale * _reference_size, codepoint);

  auto result = glyph{};
  result.advance = bitmap.advance / _reference_size;

  if (bitmap.width > 0 && bitmap.height > 0) {
    auto& target = _place(bitmap.width, bitmap.height);

    const auto origin_x = target.cursor_x;
    const auto origin_y = target.cursor_y;

    for (auto y = std::int32_t{0}; y < bitmap.height; ++y) {
      const auto source = bitmap.pixels.begin() + static_cast<std::ptrdiff_t>(y) * bitmap.width;
      const auto destination = target.pixels.begin() + static_cast<std::ptrdiff_t>((origin_y + static_cast<std::uint32_t>(y)) * font_page_size + origin_x);

      std::transform(source, source + bitmap.width, destination, [](std::uint8_t value) { return std::byte{value}; });
    }

    target.cursor_x += static_cast<std::uint32_t>(bitmap.width) + 1u;
    target.row_height = std::max(target.row_height, static_cast<std::uint32_t>(bitmap.height));
    target.is_dirty = true;

    const auto page_size = static_cast<std::float_t>(font_page_size);

    result.uv_rect = math::vector4{static_cast<std::float_t>(origin_x) / page_size, static_cast<std::float_t>(origin_y) / page_size, static_cast<std::float_t>(origin_x + static_cast<std::uint32_t>(bitmap.width)) / page_size, static_cast<std::float_t>(origin_y + static_cast<std::uint32_t>(bitmap.height)) / page_size};
    result.width = static_cast<std::float_t>(bitmap.width) / _reference_size;
    result.height = static_cast<std::float_t>(bitmap.height) / _reference_size;
    result.bearing_x = static_cast<std::float_t>(bitmap.xoff) / _reference_size;
    result.bearing_y = static_cast<std::float_t>(bitmap.yoff) / _reference_size;
    result.texture = memory::make_observer<const texture2d>(*target.texture);
  }

  return memory::make_observer<const glyph>(_glyphs.emplace(codepoint, result).first->second);
}

auto font::_place(std::int32_t width, std::int32_t height) const -> page& {
  const auto glyph_width = static_cast<std::uint32_t>(width);
  const auto glyph_height = static_cast<std::uint32_t>(height);

  if (!_pages.empty()) {
    auto& last = _pages.back();

    if (last.cursor_x + glyph_width > font_page_size) {
      last.cursor_x = 0u;
      last.cursor_y += last.row_height + 1u;
      last.row_height = 0u;
    }

    if (last.cursor_y + glyph_height <= font_page_size) {
      return last;
    }
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();

  auto& created = _pages.emplace_back();
  created.texture = texture2d_handle{std::make_shared<texture2d>(bindless_table.reserve_sampled_image())};
  created.pixels.resize(static_cast<std::size_t>(font_page_size) * font_page_size, std::byte{0u});

  return created;
}

} // namespace sbx::assets
