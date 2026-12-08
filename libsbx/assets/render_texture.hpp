// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_RENDER_TEXTURE_HPP_
#define LIBSBX_ASSETS_RENDER_TEXTURE_HPP_

#include <cstdint>
#include <filesystem>

#include <libsbx/graphics/types.hpp>

namespace sbx::assets {

enum class render_texture_format : std::uint8_t {
  rgba8,
  rgba16f
}; // enum class render_texture_format

// Large enough for any screen, small enough that a typo can't exhaust memory.
inline constexpr auto max_render_texture_size = std::uint32_t{8192u};

/** @brief A `.rendertexture` asset: a texture a camera renders into, sampled like any other texture. */
struct render_texture_settings {
  std::uint32_t width{512u};
  std::uint32_t height{512u};
  render_texture_format format{render_texture_format::rgba8};
}; // struct render_texture_settings

/**
 * @brief Reads a `.rendertexture` file, defaulting missing or invalid fields, and every field when the file can't be read.
 *
 * @param path The file.
 *
 * @return The settings.
 */
[[nodiscard]] auto load_render_texture_settings(const std::filesystem::path& path) -> render_texture_settings;

/**
 * @brief Writes a `.rendertexture` file.
 *
 * @param path The file.
 * @param settings The settings.
 */
auto save_render_texture_settings(const std::filesystem::path& path, const render_texture_settings& settings) -> void;

/**
 * @brief The image format a render texture format is created with; color is stored sRGB-encoded like every other color texture.
 *
 * @param format The render texture format.
 *
 * @return The image format.
 */
[[nodiscard]] auto to_graphics_format(render_texture_format format) -> graphics::format;

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_RENDER_TEXTURE_HPP_
