// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/asset_cooker.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <system_error>
#include <thread>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>

#include <bc7enc.h>
#include <rgbcx.h>

#include <libsbx/utility/fourcc.hpp>
#include <libsbx/utility/logger.hpp>
#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::assets {

inline constexpr auto texture_magic = utility::fourcc_v<"SBTX">;
inline constexpr auto environment_magic = utility::fourcc_v<"SBEN">;

struct texture_header {
  std::uint32_t magic;
  std::uint32_t version;
  std::uint32_t width;
  std::uint32_t height;
  std::uint32_t codec;       // texture_codec
  std::uint32_t level_count; // levels packed after the header, largest first
  std::uint32_t data_size;   // bytes of level data following the header
}; // struct texture_header

auto texture_level_layout(const texture_codec codec, const std::uint32_t width, const std::uint32_t height, const std::uint32_t level_count) -> std::vector<texture_level> {
  auto levels = std::vector<texture_level>{};
  levels.reserve(level_count);

  auto offset = std::uint64_t{0u};

  for (auto level = std::uint32_t{0u}; level < level_count; ++level) {
    const auto level_width = std::max(width >> level, 1u);
    const auto level_height = std::max(height >> level, 1u);

    const auto block_bytes = codec == texture_codec::bc1 ? 8u : 16u;
    const auto size = codec == texture_codec::rgba8
      ? std::uint64_t{level_width} * level_height * 4u
      : std::uint64_t{(level_width + 3u) / 4u} * ((level_height + 3u) / 4u) * block_bytes;

    levels.push_back(texture_level{offset, size, level_width, level_height});

    offset += size;
  }

  return levels;
}

static auto resize_texture_level(const stbi_uc* source, const std::int32_t source_width, const std::int32_t source_height, const std::int32_t width, const std::int32_t height, const texture_type type) -> std::vector<stbi_uc> {
  auto resized = std::vector<stbi_uc>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);

  // Color is averaged in linear light, alpha as is. Data and normals are already linear.
  const auto* result = type == texture_type::color
    ? stbir_resize_uint8_srgb(source, source_width, source_height, 0, resized.data(), width, height, 0, STBIR_RGBA)
    : stbir_resize_uint8_linear(source, source_width, source_height, 0, resized.data(), width, height, 0, STBIR_RGBA);

  if (result == nullptr) {
    return {};
  }

  if (type == texture_type::normal_map) {
    for (auto texel = std::size_t{0u}; texel < resized.size(); texel += 4u) {
      auto x = static_cast<std::float_t>(resized[texel]) / 127.5f - 1.0f;
      auto y = static_cast<std::float_t>(resized[texel + 1u]) / 127.5f - 1.0f;
      auto z = static_cast<std::float_t>(resized[texel + 2u]) / 127.5f - 1.0f;

      const auto length = std::sqrt(x * x + y * y + z * z);

      if (length > 1e-6f) {
        x /= length;
        y /= length;
        z /= length;
      }

      resized[texel] = static_cast<stbi_uc>(std::clamp((x * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f));
      resized[texel + 1u] = static_cast<stbi_uc>(std::clamp((y * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f));
      resized[texel + 2u] = static_cast<stbi_uc>(std::clamp((z * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f));
    }
  }

  return resized;
}

// The share of texels whose alpha, times scale, is above one half.
static auto texture_alpha_coverage(const std::vector<stbi_uc>& pixels, const std::float_t scale) -> std::float_t {
  auto covered = std::size_t{0u};

  for (auto texel = std::size_t{3u}; texel < pixels.size(); texel += 4u) {
    covered += (static_cast<std::float_t>(pixels[texel]) * scale > 127.5f) ? 1u : 0u;
  }

  return static_cast<std::float_t>(covered) / static_cast<std::float_t>(pixels.size() / 4u);
}

// Scales alpha so the share of texels above one half matches target; coverage only grows with the scale, so it is found by bisection.
static auto restore_alpha_coverage(std::vector<stbi_uc>& pixels, const std::float_t target) -> void {
  auto low = 0.0f;
  auto high = 8.0f;

  for (auto step = 0u; step < 16u; ++step) {
    const auto middle = (low + high) * 0.5f;

    if (texture_alpha_coverage(pixels, middle) < target) {
      low = middle;
    } else {
      high = middle;
    }
  }

  for (auto texel = std::size_t{3u}; texel < pixels.size(); texel += 4u) {
    pixels[texel] = static_cast<stbi_uc>(std::min(static_cast<std::float_t>(pixels[texel]) * high + 0.5f, 255.0f));
  }
}

// Calls function(row) for every row in [0, rows), spread over the machine's cores.
template<typename Function>
static auto texture_for_each_row(const std::uint32_t rows, Function&& function) -> void {
  const auto workers = rows < 16u ? 1u : std::min(rows, std::max(std::thread::hardware_concurrency(), 1u));

  auto next = std::atomic<std::uint32_t>{0u};

  const auto run = [&] {
    for (auto row = next.fetch_add(1u); row < rows; row = next.fetch_add(1u)) {
      function(row);
    }
  };

  auto threads = std::vector<std::jthread>{};

  for (auto worker = 1u; worker < workers; ++worker) {
    threads.emplace_back(run);
  }

  run();
}

static auto initialize_block_encoders() -> void {
  // Fill the encoders' global tables once, before any thread encodes.
  static const auto initialized = [] {
    bc7enc_compress_block_init();
    rgbcx::init();
    return true;
  }();

  static_cast<void>(initialized);
}

// Encodes one level into out, which holds texture_level_layout's size for it.
static auto encode_texture_level(const std::vector<stbi_uc>& pixels, const std::uint32_t width, const std::uint32_t height, const texture_codec codec, const texture_quality quality, const texture_type type, std::byte* out) -> void {
  initialize_block_encoders();

  auto parameters = bc7enc_compress_block_params{};
  bc7enc_compress_block_params_init(&parameters);

  if (type != texture_type::color) {
    bc7enc_compress_block_params_init_linear_weights(&parameters);
  }

  parameters.m_uber_level = quality == texture_quality::high ? 4u : quality == texture_quality::normal ? 1u : 0u;
  parameters.m_max_partitions = quality == texture_quality::high ? 64u : quality == texture_quality::normal ? 32u : 16u;

  const auto bc1_level = quality == texture_quality::high ? 14u : quality == texture_quality::normal ? 8u : 3u;

  const auto block_bytes = codec == texture_codec::bc1 ? 8u : 16u;
  const auto blocks_x = (width + 3u) / 4u;
  const auto blocks_y = (height + 3u) / 4u;

  texture_for_each_row(blocks_y, [&](const std::uint32_t block_y) {
    auto block = std::array<stbi_uc, 64u>{};

    for (auto block_x = std::uint32_t{0u}; block_x < blocks_x; ++block_x) {
      // Blocks that hang over the edge repeat the edge texels.
      for (auto y = std::uint32_t{0u}; y < 4u; ++y) {
        for (auto x = std::uint32_t{0u}; x < 4u; ++x) {
          const auto source = (static_cast<std::size_t>(std::min(block_y * 4u + y, height - 1u)) * width + std::min(block_x * 4u + x, width - 1u)) * 4u;

          std::memcpy(&block[(y * 4u + x) * 4u], &pixels[source], 4u);
        }
      }

      auto* destination = out + (static_cast<std::size_t>(block_y) * blocks_x + block_x) * block_bytes;

      switch (codec) {
        case texture_codec::bc7: {
          bc7enc_compress_block(destination, block.data(), &parameters);
          break;
        }
        case texture_codec::bc5: {
          if (quality == texture_quality::fast) {
            rgbcx::encode_bc5(destination, block.data());
          } else {
            rgbcx::encode_bc5_hq(destination, block.data());
          }
          break;
        }
        case texture_codec::bc1: {
          rgbcx::encode_bc1(bc1_level, destination, block.data(), quality != texture_quality::fast, false);
          break;
        }
        case texture_codec::rgba8: {
          break;
        }
      }
    }
  });
}

auto asset_cooker::resolve_texture(const std::filesystem::path& source, const std::filesystem::path& cooked, const texture_import_settings& settings, bool needs_cook, bool& did_cook) -> std::optional<pixel_data> {
  did_cook = false;

  if (needs_cook) {
    if (!_cook_texture(source, cooked, settings)) {
      utility::logger<"assets">::warn("Could not cook texture '{}'", source.generic_string());
      return std::nullopt;
    }
    did_cook = true;
  }

  auto data = pixel_data{};

  // Unreadable or outdated blob: recook once.
  if (!_load_cooked_texture(cooked, data)) {
    if (!_cook_texture(source, cooked, settings) || !_load_cooked_texture(cooked, data)) {
      utility::logger<"assets">::warn("Could not load cooked texture '{}'", cooked.generic_string());
      return std::nullopt;
    }
    did_cook = true;
  }

  return data;
}

auto asset_cooker::resolve_environment(const std::filesystem::path& source, const std::filesystem::path& cooked, bool needs_cook, bool& did_cook) -> std::optional<pixel_data> {
  did_cook = false;

  if (needs_cook) {
    if (!_cook_environment_map(source, cooked)) {
      utility::logger<"assets">::warn("Could not cook environment map '{}'", source.generic_string());
      return std::nullopt;
    }
    did_cook = true;
  }

  auto data = pixel_data{};

  if (!_load_cooked_environment_map(cooked, data.pixels, data.width, data.height)) {
    if (!_cook_environment_map(source, cooked) || !_load_cooked_environment_map(cooked, data.pixels, data.width, data.height)) {
      utility::logger<"assets">::warn("Could not load cooked environment map '{}'", cooked.generic_string());
      return std::nullopt;
    }
    did_cook = true;
  }

  return data;
}

auto asset_cooker::_cook_texture(const std::filesystem::path& source, const std::filesystem::path& cooked, const texture_import_settings& settings) -> bool {
  auto width = std::int32_t{0};
  auto height = std::int32_t{0};
  auto channels = std::int32_t{0};

  stbi_set_flip_vertically_on_load_thread(settings.flip_y ? 1 : 0);

  auto* decoded = stbi_load(source.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);

  stbi_set_flip_vertically_on_load_thread(0);

  if (decoded == nullptr) {
    utility::logger<"assets">::warn("Cook: could not decode '{}'", source.generic_string());
    return false;
  }

  auto base = std::vector<stbi_uc>(decoded, decoded + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);

  stbi_image_free(decoded);

  const auto longest_side = static_cast<std::uint32_t>(std::max(width, height));

  if (settings.max_size != 0u && longest_side > settings.max_size) {
    const auto ratio = static_cast<std::float_t>(settings.max_size) / static_cast<std::float_t>(longest_side);
    const auto resized_width = std::max(1, static_cast<std::int32_t>(static_cast<std::float_t>(width) * ratio));
    const auto resized_height = std::max(1, static_cast<std::int32_t>(static_cast<std::float_t>(height) * ratio));

    auto resized = resize_texture_level(base.data(), width, height, resized_width, resized_height, settings.type);

    if (!resized.empty()) {
      base = std::move(resized);
      width = resized_width;
      height = resized_height;
    } else {
      utility::logger<"assets">::warn("Cook: could not downscale '{}'; keeping the source size", source.generic_string());
    }
  }

  const auto compression = resolved_compression(settings);

  const auto codec = compression == texture_compression::bc1 ? texture_codec::bc1 : compression == texture_compression::bc5 ? texture_codec::bc5 : compression == texture_compression::bc7 ? texture_codec::bc7 : texture_codec::rgba8;

  // Uncompressed textures keep one level; the GPU builds their mips (see asset_residency::process_uploads).
  const auto level_count = (codec != texture_codec::rgba8 && settings.generate_mipmaps) ? static_cast<std::uint32_t>(std::bit_width(static_cast<std::uint32_t>(std::max(width, height)))) : 1u;

  const auto layout = texture_level_layout(codec, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), level_count);

  auto data = std::vector<std::byte>(static_cast<std::size_t>(layout.back().offset + layout.back().size));

  if (codec == texture_codec::rgba8) {
    std::memcpy(data.data(), base.data(), data.size());
  } else {
    const auto target_coverage = settings.preserve_alpha_coverage ? texture_alpha_coverage(base, 1.0f) : 0.0f;

    for (auto level = std::uint32_t{0u}; level < level_count; ++level) {
      const auto& entry = layout[level];

      auto pixels = std::vector<stbi_uc>{};

      if (level == 0u) {
        pixels = base;
      } else {
        // Every level is filtered from the base, not from the level above, so the error does not pile up.
        pixels = resize_texture_level(base.data(), width, height, static_cast<std::int32_t>(entry.width), static_cast<std::int32_t>(entry.height), settings.type);

        if (pixels.empty()) {
          utility::logger<"assets">::warn("Cook: could not build mip {} of '{}'", level, source.generic_string());
          return false;
        }

        if (settings.preserve_alpha_coverage) {
          restore_alpha_coverage(pixels, target_coverage);
        }
      }

      encode_texture_level(pixels, entry.width, entry.height, codec, settings.quality, settings.type, data.data() + entry.offset);
    }
  }

  const auto header = texture_header{
    texture_magic,
    texture_cook_version,
    static_cast<std::uint32_t>(width),
    static_cast<std::uint32_t>(height),
    static_cast<std::uint32_t>(codec),
    level_count,
    static_cast<std::uint32_t>(data.size())
  };

  auto error = std::error_code{};
  std::filesystem::create_directories(cooked.parent_path(), error);

  auto out = std::ofstream{cooked, std::ios::binary};

  if (!out) {
    utility::logger<"assets">::warn("Cook: could not write '{}'", cooked.generic_string());
    return false;
  }

  out.write(reinterpret_cast<const char*>(&header), sizeof(header));
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));

  utility::logger<"assets">::debug("Cooked texture '{}' -> '{}' ({}x{}, {} levels, {} KiB)", source.generic_string(), cooked.generic_string(), width, height, level_count, data.size() / 1024u);

  return true;
}

auto asset_cooker::_load_cooked_texture(const std::filesystem::path& cooked, pixel_data& data) -> bool {
  auto in = filesystem::input_file{cooked};

  if (!in) {
    return false;
  }

  auto header = texture_header{};
  in.read(reinterpret_cast<char*>(&header), sizeof(header));

  if (!in || header.magic != texture_magic || header.version != texture_cook_version || header.codec > static_cast<std::uint32_t>(texture_codec::bc7) || header.level_count == 0u) {
    return false; // missing, corrupt or stale: the caller recooks
  }

  const auto codec = static_cast<texture_codec>(header.codec);
  const auto layout = texture_level_layout(codec, header.width, header.height, header.level_count);

  if (layout.back().offset + layout.back().size != header.data_size) {
    return false;
  }

  data.pixels.resize(header.data_size);
  in.read(reinterpret_cast<char*>(data.pixels.data()), static_cast<std::streamsize>(header.data_size));

  if (!in) {
    return false;
  }

  data.width = header.width;
  data.height = header.height;
  data.codec = codec;
  data.level_count = header.level_count;

  return true;
}

auto asset_cooker::_cook_environment_map(const std::filesystem::path& source, const std::filesystem::path& cooked) -> bool {
  auto width = std::int32_t{0};
  auto height = std::int32_t{0};
  auto channels = std::int32_t{0};

  auto* data = stbi_loadf(source.string().c_str(), &width, &height, &channels, 4);

  if (data == nullptr) {
    utility::logger<"assets">::warn("Cook: could not decode HDR '{}'", source.generic_string());
    return false;
  }

  const auto data_size = static_cast<std::uint32_t>(width) * static_cast<std::uint32_t>(height) * 4u * static_cast<std::uint32_t>(sizeof(std::float_t));

  const auto header = texture_header{environment_magic, environment_cook_version, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), static_cast<std::uint32_t>(texture_codec::rgba8), 1u, data_size};

  auto error = std::error_code{};
  std::filesystem::create_directories(cooked.parent_path(), error);

  auto out = std::ofstream{cooked, std::ios::binary};

  if (!out) {
    utility::logger<"assets">::warn("Cook: could not write '{}'", cooked.generic_string());
    stbi_image_free(data);
    return false;
  }

  out.write(reinterpret_cast<const char*>(&header), sizeof(header));
  out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(data_size));

  stbi_image_free(data);

  utility::logger<"assets">::debug("Cooked environment '{}' -> '{}'", source.generic_string(), cooked.generic_string());
  return true;
}

auto asset_cooker::_load_cooked_environment_map(const std::filesystem::path& cooked, std::vector<std::byte>& pixels, std::uint32_t& width, std::uint32_t& height) -> bool {
  auto in = filesystem::input_file{cooked};

  if (!in) {
    return false;
  }

  auto header = texture_header{};
  in.read(reinterpret_cast<char*>(&header), sizeof(header));

  if (!in || header.magic != environment_magic || header.version != environment_cook_version) {
    return false;
  }

  pixels.resize(header.data_size);
  in.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(header.data_size));

  if (!in) {
    return false;
  }

  width = header.width;
  height = header.height;

  return true;
}


} // namespace sbx::assets
