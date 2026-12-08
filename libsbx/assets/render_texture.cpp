// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/render_texture.hpp>

#include <algorithm>
#include <exception>
#include <fstream>
#include <string>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>

#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::assets {

auto load_render_texture_settings(const std::filesystem::path& path) -> render_texture_settings {
  auto settings = render_texture_settings{};

  auto node = YAML::Node{};

  try {
    node = filesystem::load_yaml(path);
  } catch (const std::exception& exception) {
    utility::logger<"assets">::warn("Could not read render texture '{}': {}", path.string(), exception.what());

    return settings;
  }

  if (!node.IsMap()) {
    return settings;
  }

  if (const auto width = node["width"]; width) {
    settings.width = std::clamp(width.as<std::uint32_t>(settings.width), 1u, max_render_texture_size);
  }

  if (const auto height = node["height"]; height) {
    settings.height = std::clamp(height.as<std::uint32_t>(settings.height), 1u, max_render_texture_size);
  }

  if (const auto format = node["format"]; format) {
    settings.format = format.as<std::string>("rgba8") == "rgba16f" ? render_texture_format::rgba16f : render_texture_format::rgba8;
  }

  return settings;
}

auto save_render_texture_settings(const std::filesystem::path& path, const render_texture_settings& settings) -> void {
  auto emitter = YAML::Emitter{};

  emitter << YAML::BeginMap;
  emitter << YAML::Key << "width" << YAML::Value << settings.width;
  emitter << YAML::Key << "height" << YAML::Value << settings.height;
  emitter << YAML::Key << "format" << YAML::Value << (settings.format == render_texture_format::rgba16f ? "rgba16f" : "rgba8");
  emitter << YAML::EndMap;

  auto file = std::ofstream{path};

  file << emitter.c_str() << '\n';
}

auto to_graphics_format(render_texture_format format) -> graphics::format {
  return format == render_texture_format::rgba16f ? graphics::format::r16g16b16a16_sfloat : graphics::format::r8g8b8a8_srgb;
}

} // namespace sbx::assets
