// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/text_layout.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <libsbx/core/engine.hpp>

#include <libsbx/assets/assets_module.hpp>

namespace sbx::canvas {

inline constexpr auto italic_slant = 0.2f;
inline constexpr auto bold_advance = 0.03f;
inline constexpr auto object_replacement = std::uint32_t{0xfffcu};

struct text_style {
  std::float_t size{0.0f};
  std::optional<math::color> color{};
  bool is_bold{false};
  bool is_italic{false};
}; // struct text_style

struct text_item {
  std::uint32_t codepoint{0u};
  std::size_t offset{0u};
  text_style style{};
  assets::texture2d_handle image{};
  math::vector2 image_size{0.0f, 0.0f};
  memory::observer_ptr<const assets::font::glyph> glyph{};
  std::float_t kerning{0.0f};
  std::float_t advance{0.0f};
}; // struct text_item

struct text_line {
  std::size_t begin{0u};
  std::size_t end{0u};
  std::float_t width{0.0f};
  std::float_t ascent{0.0f};
  std::float_t height{0.0f};
  std::optional<std::size_t> end_offset{};
  std::vector<text_item> suffix{};
}; // struct text_line

struct style_scope {
  std::string_view name;
  text_style saved;
}; // struct style_scope

auto next_codepoint(const std::string& text, std::size_t& i) -> std::uint32_t {
  const auto lead = static_cast<std::uint8_t>(text[i++]);

  if (lead < 0x80u) {
    return lead;
  }

  const auto length = lead >= 0xf0u ? 3u : lead >= 0xe0u ? 2u : lead >= 0xc0u ? 1u : 0u;

  if (length == 0u || i + length > text.size()) {
    return 0xfffdu;
  }

  auto codepoint = static_cast<std::uint32_t>(lead & (0x3fu >> length));

  for (auto k = 0u; k < length; ++k) {
    const auto byte = static_cast<std::uint8_t>(text[i + k]);

    if ((byte & 0xc0u) != 0x80u) {
      return 0xfffdu;
    }

    codepoint = (codepoint << 6u) | (byte & 0x3fu);
  }

  i += length;
  return codepoint;
}

auto is_space(std::uint32_t codepoint) -> bool {
  return codepoint == ' ' || codepoint == '\t' || codepoint == 0x3000u;
}

auto is_ideograph(std::uint32_t codepoint) -> bool {
  return (codepoint >= 0x2e80u && codepoint <= 0x9fffu) || (codepoint >= 0xac00u && codepoint <= 0xd7afu) || (codepoint >= 0xf900u && codepoint <= 0xfaffu) || (codepoint >= 0xff00u && codepoint <= 0xffefu);
}

auto parse_float(std::string_view value) -> std::optional<std::float_t> {
  auto result = 0.0f;
  const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);

  if (error != std::errc{} || end != value.data() + value.size() || result <= 0.0f) {
    return std::nullopt;
  }

  return result;
}

auto parse_color(std::string_view value) -> std::optional<math::color> {
  const auto named = std::array{
    std::pair{std::string_view{"black"}, math::color::black()},
    std::pair{std::string_view{"white"}, math::color::white()},
    std::pair{std::string_view{"red"}, math::color::red()},
    std::pair{std::string_view{"green"}, math::color::green()},
    std::pair{std::string_view{"blue"}, math::color::blue()},
    std::pair{std::string_view{"magenta"}, math::color::magenta()},
    std::pair{std::string_view{"yellow"}, math::color::yellow()},
    std::pair{std::string_view{"cyan"}, math::color::cyan()},
    std::pair{std::string_view{"orange"}, math::color::orange()}
  };

  if (const auto entry = std::ranges::find(named, value, &std::pair<std::string_view, math::color>::first); entry != named.end()) {
    return entry->second;
  }

  if (!value.starts_with('#') || (value.size() != 7u && value.size() != 9u)) {
    return std::nullopt;
  }

  auto bits = std::uint32_t{0u};
  const auto [end, error] = std::from_chars(value.data() + 1, value.data() + value.size(), bits, 16);

  if (error != std::errc{} || end != value.data() + value.size()) {
    return std::nullopt;
  }

  if (value.size() == 7u) {
    bits = (bits << 8u) | 0xffu;
  }

  const auto channel = [bits](std::uint32_t shift) { return static_cast<std::float_t>((bits >> shift) & 0xffu) / 255.0f; };

  return math::color{channel(24u), channel(16u), channel(8u), channel(0u)};
}

auto parse_image_size(std::string_view value, std::float_t fallback) -> math::vector2 {
  if (value.empty()) {
    return math::vector2{fallback, fallback};
  }

  const auto separator = value.find('x');

  if (separator == std::string_view::npos) {
    const auto side = parse_float(value).value_or(fallback);
    return math::vector2{side, side};
  }

  return math::vector2{parse_float(value.substr(0u, separator)).value_or(fallback), parse_float(value.substr(separator + 1u)).value_or(fallback)};
}

auto apply_tag(std::string_view tag, text_style& style, std::vector<style_scope>& scopes) -> bool {
  if (tag.starts_with('/')) {
    const auto name = tag.substr(1u);

    for (auto scope = scopes.size(); scope > 0u; --scope) {
      if (scopes[scope - 1u].name == name) {
        style = scopes[scope - 1u].saved;
        scopes.resize(scope - 1u);
        return true;
      }
    }

    return false;
  }

  const auto equals = tag.find('=');
  const auto name = tag.substr(0u, equals);
  const auto value = equals == std::string_view::npos ? std::string_view{} : tag.substr(equals + 1u);

  auto changed = style;

  if (name == "b" && value.empty()) {
    changed.is_bold = true;
  } else if (name == "i" && value.empty()) {
    changed.is_italic = true;
  } else if (name == "color") {
    const auto color = parse_color(value);

    if (!color) {
      return false;
    }

    changed.color = color;
  } else if (name == "size") {
    const auto size = parse_float(value);

    if (!size) {
      return false;
    }

    changed.size = *size;
  } else {
    return false;
  }

  scopes.push_back(style_scope{name, style});
  style = changed;

  return true;
}

auto parse_items(const ui_text& text) -> std::vector<text_item> {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto source = std::string_view{text.text};

  auto items = std::vector<text_item>{};
  auto style = text_style{text.font_size};
  auto scopes = std::vector<style_scope>{};

  for (auto i = std::size_t{0u}; i < source.size();) {
    const auto close = text.rich_text && source[i] == '[' ? source.find(']', i) : std::string_view::npos;

    if (close != std::string_view::npos) {
      const auto tag = source.substr(i + 1u, close - i - 1u);

      if (tag == "lb" || tag == "rb") {
        items.push_back(text_item{.codepoint = tag == "lb" ? std::uint32_t{'['} : std::uint32_t{']'}, .offset = i, .style = style});
        i = close + 1u;
        continue;
      }

      if (tag == "img" || tag.starts_with("img=")) {
        const auto end = source.find("[/img]", close);

        if (end != std::string_view::npos) {
          auto image = assets_module.load_texture(std::filesystem::path{source.substr(close + 1u, end - close - 1u)});

          if (image.is_valid()) {
            items.push_back(text_item{.codepoint = object_replacement, .offset = i, .style = style, .image = std::move(image), .image_size = parse_image_size(tag.substr(std::min<std::size_t>(tag.size(), 4u)), style.size)});
          }

          i = end + 6u;
          continue;
        }
      }

      if (apply_tag(tag, style, scopes)) {
        i = close + 1u;
        continue;
      }
    }

    const auto offset = i;
    const auto codepoint = next_codepoint(text.text, i);

    items.push_back(text_item{.codepoint = codepoint, .offset = offset, .style = style});
  }

  return items;
}

auto measure_items(const assets::font& font, std::vector<text_item>& items) -> void {
  auto previous = std::uint32_t{0u};

  for (auto& item : items) {
    if (item.image) {
      item.advance = item.image_size.x();
      previous = 0u;
      continue;
    }

    if (item.codepoint == '\n') {
      previous = 0u;
      continue;
    }

    item.glyph = font.glyph_for(item.codepoint);

    if (!item.glyph) {
      continue;
    }

    item.kerning = font.kerning(previous, item.codepoint) * item.style.size;
    item.advance = (item.glyph->advance + (item.style.is_bold ? bold_advance : 0.0f)) * item.style.size;
    previous = item.codepoint;
  }
}

auto span_width(const std::vector<text_item>& items, std::size_t begin, std::size_t end) -> std::float_t {
  while (end > begin && is_space(items[end - 1u].codepoint)) {
    --end;
  }

  const auto span = std::span{items}.subspan(begin, end - begin);

  return std::ranges::fold_left(span, 0.0f, [](std::float_t width, const text_item& item) { return width + item.kerning + item.advance; });
}

auto break_lines(const ui_text& text, const std::vector<text_item>& items, std::float_t max_width) -> std::vector<text_line> {
  auto lines = std::vector<text_line>{};

  auto begin = std::size_t{0u};
  auto width = 0.0f;
  auto last_break = std::size_t{0u};

  for (auto index = std::size_t{0u}; index < items.size(); ++index) {
    const auto& item = items[index];

    if (item.codepoint == '\n' && !item.image) {
      lines.push_back(text_line{.begin = begin, .end = index, .end_offset = item.offset});
      begin = index + 1u;
      width = 0.0f;
      last_break = begin;
      continue;
    }

    if (is_ideograph(item.codepoint)) {
      last_break = index;
    }

    const auto step = item.kerning + item.advance;

    if (text.wrap && index > begin && !is_space(item.codepoint) && width + step > max_width) {
      const auto split = last_break > begin ? last_break : index;

      lines.push_back(text_line{.begin = begin, .end = split});
      begin = split;
      width = span_width(items, split, index);
      last_break = begin;
    }

    width += step;

    if (is_space(item.codepoint) || is_ideograph(item.codepoint)) {
      last_break = index + 1u;
    }
  }

  lines.push_back(text_line{.begin = begin, .end = items.size(), .end_offset = text.text.size()});

  return lines;
}

auto ellipsis_items(const assets::font& font, const text_style& style, std::size_t offset) -> std::vector<text_item> {
  auto items = std::vector<text_item>{};

  if (font.glyph_for(0x2026u)) {
    items.push_back(text_item{.codepoint = 0x2026u, .offset = offset, .style = style});
  } else {
    items.assign(3u, text_item{.codepoint = '.', .offset = offset, .style = style});
  }

  measure_items(font, items);

  return items;
}

auto apply_ellipsis(const assets::font& font, const ui_text& text, const std::vector<text_item>& items, std::vector<text_line>& lines, const resolved_rect& rect) -> void {
  auto total = 0.0f;
  auto kept = std::size_t{0u};

  for (const auto& line : lines) {
    if (kept > 0u && total + line.height > rect.size.y()) {
      break;
    }

    total += line.height;
    ++kept;
  }

  const auto is_truncated = kept < lines.size();

  lines.resize(kept);

  for (auto index = std::size_t{0u}; index < lines.size(); ++index) {
    auto& line = lines[index];

    if (line.width <= rect.size.x() && !(is_truncated && index + 1u == lines.size())) {
      continue;
    }

    const auto style = line.end > line.begin ? items[line.end - 1u].style : text_style{text.font_size};

    line.suffix = ellipsis_items(font, style, line.end > line.begin ? items[line.end - 1u].offset : 0u);

    const auto suffix_width = span_width(line.suffix, 0u, line.suffix.size());

    while (line.end > line.begin && span_width(items, line.begin, line.end) + suffix_width > rect.size.x()) {
      --line.end;
    }

    while (line.end > line.begin && is_space(items[line.end - 1u].codepoint)) {
      --line.end;
    }

    line.width = span_width(items, line.begin, line.end) + suffix_width;
    line.end_offset.reset();
  }
}

auto emit_item(const text_item& item, std::float_t pen_x, std::float_t baseline, std::vector<text_glyph>& glyphs) -> void {
  if (item.image) {
    const auto position = math::vector2{pen_x, baseline - item.image_size.y()};

    glyphs.push_back(text_glyph{resolved_rect{position, item.image_size}, math::vector4{0.0f, 0.0f, 1.0f, 1.0f}, memory::make_observer<const assets::texture2d>(*item.image), item.image, std::nullopt, 0.0f, false});
    return;
  }

  if (!item.glyph || !item.glyph->texture || item.glyph->width <= 0.0f || item.glyph->height <= 0.0f) {
    return;
  }

  const auto& glyph = *item.glyph;
  const auto size = item.style.size;

  auto position = math::vector2{pen_x + item.kerning + glyph.bearing_x * size, baseline + glyph.bearing_y * size};
  const auto extent = math::vector2{glyph.width * size, glyph.height * size};

  auto slant = 0.0f;

  if (item.style.is_italic) {
    slant = italic_slant * extent.y();
    position.x() += italic_slant * (baseline - (position.y() + extent.y()));
  }

  glyphs.push_back(text_glyph{resolved_rect{position, extent}, glyph.uv_rect, glyph.texture, assets::texture2d_handle{}, item.style.color, slant, item.style.is_bold});
}

auto shape_text(const ui_text& text, const resolved_rect& rect) -> shaped_text {
  auto result = shaped_text{};

  if (!text.font || !text.font->is_valid()) {
    return result;
  }

  const auto& font = *text.font;

  auto items = parse_items(text);

  measure_items(font, items);

  auto lines = break_lines(text, items, rect.size.x());

  for (auto& line : lines) {
    line.width = span_width(items, line.begin, line.end);

    auto largest = line.begin < line.end ? 0.0f : text.font_size;

    for (auto index = line.begin; index < line.end; ++index) {
      largest = std::max(largest, items[index].image ? items[index].image_size.y() / std::max(font.ascent(), 1e-3f) : items[index].style.size);
    }

    line.ascent = font.ascent() * largest;
    line.height = font.line_height() * largest * text.line_spacing;
  }

  if (text.overflow == text_overflow::ellipsis) {
    apply_ellipsis(font, text, items, lines, rect);
  }

  auto block_height = 0.0f;

  for (const auto& line : lines) {
    block_height += line.height;
  }

  auto line_top = rect.position.y();

  if (text.vertical_align == text_align::center) {
    line_top += (rect.size.y() - block_height) * 0.5f;
  } else if (text.vertical_align == text_align::end) {
    line_top += rect.size.y() - block_height;
  }

  for (const auto& line : lines) {
    auto pen_x = rect.position.x();

    if (text.horizontal_align == text_align::center) {
      pen_x += (rect.size.x() - line.width) * 0.5f;
    } else if (text.horizontal_align == text_align::end) {
      pen_x += rect.size.x() - line.width;
    }

    const auto baseline = line_top + line.ascent;

    for (auto index = line.begin; index < line.end; ++index) {
      const auto& item = items[index];

      result.carets.push_back(text_caret{item.offset, math::vector2{pen_x, line_top}, line.height});

      emit_item(item, pen_x, baseline, result.glyphs);

      pen_x += item.kerning + item.advance;
    }

    for (const auto& item : line.suffix) {
      emit_item(item, pen_x, baseline, result.glyphs);

      pen_x += item.kerning + item.advance;
    }

    if (line.end_offset) {
      result.carets.push_back(text_caret{*line.end_offset, math::vector2{pen_x, line_top}, line.height});
    } else if (line.suffix.empty() && line.end < items.size()) {
      result.carets.push_back(text_caret{items[line.end].offset, math::vector2{pen_x, line_top}, line.height});
    }

    line_top += line.height;
  }

  return result;
}

auto caret_at(const shaped_text& shaped, std::size_t offset) -> std::optional<text_caret> {
  auto best = std::optional<text_caret>{};

  auto exact = std::optional<text_caret>{};

  for (const auto& caret : shaped.carets) {
    if (caret.offset == offset) {
      exact = caret;
    } else if (caret.offset < offset && (!best || caret.offset > best->offset)) {
      best = caret;
    }
  }

  return exact ? exact : best;
}

auto offset_at(const shaped_text& shaped, const math::vector2& point) -> std::size_t {
  auto best_offset = std::size_t{0u};
  auto best_line_distance = std::numeric_limits<std::float_t>::max();
  auto best_x_distance = std::numeric_limits<std::float_t>::max();

  for (const auto& caret : shaped.carets) {
    const auto top = caret.position.y();
    const auto bottom = top + caret.height;
    const auto line_distance = point.y() < top ? top - point.y() : point.y() > bottom ? point.y() - bottom : 0.0f;
    const auto x_distance = std::abs(point.x() - caret.position.x());

    if (line_distance < best_line_distance || (line_distance == best_line_distance && x_distance < best_x_distance)) {
      best_offset = caret.offset;
      best_line_distance = line_distance;
      best_x_distance = x_distance;
    }
  }

  return best_offset;
}

} // namespace sbx::canvas
