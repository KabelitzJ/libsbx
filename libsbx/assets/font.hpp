// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_FONT_HPP_
#define LIBSBX_ASSETS_FONT_HPP_

#include <cstdint>
#include <cmath>
#include <unordered_map>
#include <vector>

#include <stb_truetype.h>

#include <libsbx/math/vector4.hpp>
#include <libsbx/math/uuid.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/assets/asset_handle.hpp>
#include <libsbx/assets/loadable.hpp>
#include <libsbx/assets/texture2d.hpp>

namespace sbx::assets {

inline constexpr auto font_sdf_padding = 4;
inline constexpr auto font_sdf_onedge_value = std::uint8_t{128u};
inline constexpr auto font_sdf_pixel_dist_scale = 32.0f;

/** @brief The width and height of each atlas page that holds glyphs rasterized at runtime. */
inline constexpr auto font_page_size = std::uint32_t{1024u};

/** @brief One glyph's signed distance field, in pixels at the raster scale. */
struct sdf_glyph_bitmap {
  std::vector<std::uint8_t> pixels{};
  std::int32_t width{0};
  std::int32_t height{0};
  std::int32_t xoff{0};
  std::int32_t yoff{0};
  std::float_t advance{0.0f};
}; // struct sdf_glyph_bitmap

/**
 * @brief Rasterizes one codepoint as a signed distance field.
 *
 * @param info The parsed font.
 * @param scale The font units to pixels scale.
 * @param codepoint The codepoint to rasterize.
 *
 * @return The bitmap, empty for glyphs without an outline such as the space.
 */
auto rasterize_sdf_glyph(const stbtt_fontinfo& info, std::float_t scale, std::uint32_t codepoint) -> sdf_glyph_bitmap;

class font final : public loadable {

  friend class asset_residency;

public:

  struct glyph {
    math::vector4 uv_rect{0.0f, 0.0f, 0.0f, 0.0f};
    std::float_t width{0.0f};
    std::float_t height{0.0f};
    std::float_t bearing_x{0.0f};
    std::float_t bearing_y{0.0f};
    std::float_t advance{0.0f};
    memory::observer_ptr<const texture2d> texture{};
  }; // struct glyph

  font() = default;

  [[nodiscard]] auto is_valid() const noexcept -> bool {
    return _atlas.is_valid() && _atlas->is_valid();
  }

  /** @brief The atlas page baked at import, which holds the import settings' codepoint range. */
  [[nodiscard]] auto atlas() const noexcept -> const texture2d_handle& {
    return _atlas;
  }

  /**
   * @brief Finds the glyph for a codepoint, rasterizing it on first use, then trying the fallback fonts in order.
   *
   * Call from the main thread only.
   * A glyph's metrics are per unit of font size, so a fallback font's glyph lays out like one of this font.
   *
   * @param codepoint The codepoint to look up.
   *
   * @return The glyph, or null when neither this font nor a fallback has it.
   */
  [[nodiscard]] auto glyph_for(std::uint32_t codepoint) const -> memory::observer_ptr<const glyph>;

  /**
   * @brief The horizontal adjustment between two adjacent codepoints, per unit of font size.
   *
   * @param left The codepoint before.
   * @param right The codepoint after.
   *
   * @return The adjustment to add to the advance of @p left, usually zero or negative.
   */
  [[nodiscard]] auto kerning(std::uint32_t left, std::uint32_t right) const -> std::float_t;

  [[nodiscard]] auto line_height() const noexcept -> std::float_t {
    return _line_height;
  }

  [[nodiscard]] auto ascent() const noexcept -> std::float_t {
    return _ascent;
  }

  [[nodiscard]] auto descent() const noexcept -> std::float_t {
    return _descent;
  }

  [[nodiscard]] auto id() const noexcept -> const math::uuid& {
    return _id;
  }

private:

  struct page {
    texture2d_handle texture{};
    std::vector<std::byte> pixels{};
    std::uint32_t cursor_x{0u};
    std::uint32_t cursor_y{0u};
    std::uint32_t row_height{0u};
    bool is_dirty{false};
  }; // struct page

  auto _finalize_content(std::vector<glyph> glyphs, std::uint32_t first_codepoint, std::float_t line_height, std::float_t ascent, std::float_t descent, std::float_t reference_size, std::vector<unsigned char> font_data) -> void;

  auto _own_glyph(std::uint32_t codepoint) const -> memory::observer_ptr<const glyph>;

  auto _place(std::int32_t width, std::int32_t height) const -> page&;

  texture2d_handle _atlas{};
  mutable std::unordered_map<std::uint32_t, glyph> _glyphs{};
  mutable std::vector<page> _pages{};
  std::vector<asset_handle<font>> _fallbacks{};
  std::vector<unsigned char> _font_data{};
  stbtt_fontinfo _info{};
  std::float_t _reference_size{0.0f};
  std::float_t _unit_scale{0.0f};
  std::float_t _line_height{0.0f};
  std::float_t _ascent{0.0f};
  std::float_t _descent{0.0f};
  math::uuid _id{math::uuid::nil()};

}; // class font

using font_handle = asset_handle<font>;

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_FONT_HPP_
