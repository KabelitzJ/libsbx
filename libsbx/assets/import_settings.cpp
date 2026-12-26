// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/import_settings.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <system_error>

#include <fmt/format.h>

#include <libsbx/utility/hash.hpp>

namespace sbx::assets {

auto default_texture_type(const std::filesystem::path& path) -> texture_type {
  auto stem = path.stem().string();

  std::ranges::transform(stem, stem.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });

  const auto separator = stem.find_last_of("_- .");
  const auto word = std::string_view{stem}.substr(separator == std::string::npos ? 0u : separator + 1u);

  if (word == "normal" || word == "n" || word == "nrm") {
    return texture_type::normal_map;
  }

  if (word == "orm" || word == "mro" || word == "roughness" || word == "metallic" || word == "ao" || word == "occlusion" || word == "height" || word == "mask") {
    return texture_type::data;
  }

  return texture_type::color;
}

auto resolved_compression(const texture_import_settings& settings) noexcept -> texture_compression {
  if (settings.compression != texture_compression::automatic) {
    return settings.compression;
  }

  return settings.type == texture_type::normal_map ? texture_compression::bc5 : texture_compression::bc7;
}

auto default_import_settings(asset_type type, const std::filesystem::path& path) -> import_settings {
  switch (type) {
    case asset_type::texture: {
      auto texture = texture_import_settings{};
      texture.type = default_texture_type(path);
      return texture;
    }
    case asset_type::mesh: return mesh_import_options{};
    case asset_type::font: return font_import_settings{};
    case asset_type::audio_clip: return audio_clip_import_settings{};
    default: return std::monostate{};
  }
}

auto decode_import_settings(asset_type type, const YAML::Node& node, const std::filesystem::path& path) -> import_settings {
  auto settings = default_import_settings(type, path);

  if (!node || !node.IsMap()) {
    return settings;
  }

  if (auto* texture = std::get_if<texture_import_settings>(&settings)) {
    texture->generate_mipmaps = node["generate_mipmaps"].as<bool>(texture->generate_mipmaps);
    texture->max_size = node["max_size"].as<std::uint32_t>(texture->max_size);
    texture->flip_y = node["flip_y"].as<bool>(texture->flip_y);
    texture->type = reflection::from_string<texture_type>(node["type"].as<std::string>("")).value_or(texture->type);
    texture->compression = reflection::from_string<texture_compression>(node["compression"].as<std::string>("")).value_or(texture->compression);
    texture->quality = reflection::from_string<texture_quality>(node["quality"].as<std::string>("")).value_or(texture->quality);
    texture->preserve_alpha_coverage = node["preserve_alpha_coverage"].as<bool>(texture->preserve_alpha_coverage);
  } else if (auto* mesh = std::get_if<mesh_import_options>(&settings)) {
    mesh->extract_materials = node["extract_materials"].as<bool>(mesh->extract_materials);
    mesh->import_skeleton = node["import_skeleton"].as<bool>(mesh->import_skeleton);
    mesh->role = reflection::from_string<model_role>(node["role"].as<std::string>("")).value_or(mesh->role);
    mesh->included_primitives = node["included_primitives"].as<std::vector<std::size_t>>(mesh->included_primitives);
    mesh->included_animations = node["included_animations"].as<std::vector<std::size_t>>(mesh->included_animations);
    mesh->scale_factor = node["scale_factor"].as<std::float_t>(mesh->scale_factor);
    mesh->flatten = node["flatten"].as<bool>(mesh->flatten);
    mesh->animation_graph = node["animation_graph"].as<math::uuid>(mesh->animation_graph);
    mesh->rotation_y = node["rotation_y"].as<std::float_t>(mesh->rotation_y);
    mesh->generate_lods = node["generate_lods"].as<bool>(mesh->generate_lods);
    mesh->lods = reflection::from_string<lod_mode>(node["lods"].as<std::string>("")).value_or(mesh->lods);

    if (const auto levels = node["authored_lods"]) {
      for (const auto level_node : levels) {
        auto level = authored_lod{};
        level.file = level_node["file"].as<std::string>("");
        level.error = level_node["error"].as<std::float_t>(level.error);
        mesh->authored_lods.push_back(std::move(level));
      }
    }
    mesh->lod_count = node["lod_count"].as<std::uint32_t>(mesh->lod_count);
    mesh->lod_reduction = node["lod_reduction"].as<std::float_t>(mesh->lod_reduction);
    mesh->lod_max_error = node["lod_max_error"].as<std::float_t>(mesh->lod_max_error);
    mesh->lod_bias = node["lod_bias"].as<std::float_t>(mesh->lod_bias);
    mesh->lod_distances = node["lod_distances"].as<std::vector<std::float_t>>(mesh->lod_distances);
    mesh->impostor_color_atlas = node["impostor_color_atlas"].as<math::uuid>(mesh->impostor_color_atlas);
    mesh->impostor_normal_atlas = node["impostor_normal_atlas"].as<math::uuid>(mesh->impostor_normal_atlas);
    mesh->impostor_centre_height = node["impostor_centre_height"].as<std::float_t>(mesh->impostor_centre_height);
    mesh->impostor_radius = node["impostor_radius"].as<std::float_t>(mesh->impostor_radius);
    mesh->impostor_roughness = node["impostor_roughness"].as<std::float_t>(mesh->impostor_roughness);
    mesh->impostor_albedo_scale = node["impostor_albedo_scale"].as<std::float_t>(mesh->impostor_albedo_scale);
    mesh->impostor_distance = node["impostor_distance"].as<std::float_t>(mesh->impostor_distance);

    // Flat x, y pairs.
    if (const auto hull = node["impostor_hull"]; hull && hull.IsSequence()) {
      for (auto index = std::size_t{0u}; index + 1u < hull.size(); index += 2u) {
        mesh->impostor_hull.emplace_back(hull[index].as<std::float_t>(0.0f), hull[index + 1u].as<std::float_t>(0.0f));
      }
    }

    if (const auto clips = node["clip_events"]) {
      for (const auto clip_node : clips) {
        auto clip = animation_clip_events{};
        clip.clip_name = clip_node["clip"].as<std::string>("");

        if (const auto events = clip_node["events"]) {
          for (const auto event_node : events) {
            auto event = animation_event{};
            event.time = event_node["time"].as<std::float_t>(event.time);
            event.name = event_node["name"].as<std::string>("");
            event.float_parameter = event_node["float"].as<std::float_t>(event.float_parameter);
            event.int_parameter = event_node["int"].as<std::int32_t>(event.int_parameter);
            event.string_parameter = event_node["string"].as<std::string>("");
            event.min_weight = event_node["min_weight"].as<std::float_t>(event.min_weight);
            clip.events.push_back(std::move(event));
          }
        }

        mesh->clip_events.push_back(std::move(clip));
      }
    }
  } else if (auto* font = std::get_if<font_import_settings>(&settings)) {
    font->reference_size = node["reference_size"].as<std::float_t>(font->reference_size);
    font->first_codepoint = node["first_codepoint"].as<std::uint32_t>(font->first_codepoint);
    font->codepoint_count = node["codepoint_count"].as<std::uint32_t>(font->codepoint_count);
    font->fallbacks = node["fallbacks"].as<std::vector<math::uuid>>(font->fallbacks);
  } else if (auto* audio = std::get_if<audio_clip_import_settings>(&settings)) {
    audio->load_type = reflection::from_string<audio_load_type>(node["load_type"].as<std::string>("")).value_or(audio->load_type);
    audio->force_mono = node["force_mono"].as<bool>(audio->force_mono);
  }

  return settings;
}

auto encode_import_settings(const import_settings& settings) -> YAML::Node {
  auto node = YAML::Node{};

  if (const auto* texture = std::get_if<texture_import_settings>(&settings)) {
    node["generate_mipmaps"] = texture->generate_mipmaps;
    node["max_size"] = texture->max_size;
    node["flip_y"] = texture->flip_y;
    node["type"] = std::string{reflection::to_string(texture->type)};
    node["compression"] = std::string{reflection::to_string(texture->compression)};
    node["quality"] = std::string{reflection::to_string(texture->quality)};
    node["preserve_alpha_coverage"] = texture->preserve_alpha_coverage;
  } else if (const auto* mesh = std::get_if<mesh_import_options>(&settings)) {
    node["extract_materials"] = mesh->extract_materials;
    node["import_skeleton"] = mesh->import_skeleton;
    node["included_primitives"] = mesh->included_primitives;
    node["included_animations"] = mesh->included_animations;
    node["scale_factor"] = mesh->scale_factor;
    node["generate_lods"] = mesh->generate_lods;

    // Written only when changed, so .meta files and cook hashes from before these existed stay as they were.
    const auto defaults = mesh_import_options{};

    if (mesh->role != defaults.role) node["role"] = std::string{reflection::to_string(mesh->role)};
    if (mesh->flatten != defaults.flatten) node["flatten"] = mesh->flatten;
    if (mesh->animation_graph != defaults.animation_graph) node["animation_graph"] = mesh->animation_graph;
    if (mesh->rotation_y != defaults.rotation_y) node["rotation_y"] = mesh->rotation_y;
    if (mesh->lods != defaults.lods) node["lods"] = std::string{reflection::to_string(mesh->lods)};

    if (!mesh->authored_lods.empty()) {
      auto levels = YAML::Node{YAML::NodeType::Sequence};

      for (const auto& level : mesh->authored_lods) {
        auto level_node = YAML::Node{};
        level_node["file"] = level.file;
        level_node["error"] = level.error;
        levels.push_back(level_node);
      }

      node["authored_lods"] = levels;
    }

    if (mesh->lod_count != defaults.lod_count) node["lod_count"] = mesh->lod_count;
    if (mesh->lod_reduction != defaults.lod_reduction) node["lod_reduction"] = mesh->lod_reduction;
    if (mesh->lod_max_error != defaults.lod_max_error) node["lod_max_error"] = mesh->lod_max_error;
    if (mesh->lod_bias != defaults.lod_bias) node["lod_bias"] = mesh->lod_bias;

    if (!mesh->lod_distances.empty()) {
      auto distances = YAML::Node{YAML::NodeType::Sequence};

      for (const auto distance : mesh->lod_distances) {
        distances.push_back(distance);
      }

      distances.SetStyle(YAML::EmitterStyle::Flow);
      node["lod_distances"] = distances;
    }

    if (mesh->impostor_color_atlas != defaults.impostor_color_atlas) node["impostor_color_atlas"] = mesh->impostor_color_atlas;
    if (mesh->impostor_normal_atlas != defaults.impostor_normal_atlas) node["impostor_normal_atlas"] = mesh->impostor_normal_atlas;
    if (mesh->impostor_centre_height != defaults.impostor_centre_height) node["impostor_centre_height"] = mesh->impostor_centre_height;
    if (mesh->impostor_radius != defaults.impostor_radius) node["impostor_radius"] = mesh->impostor_radius;
    if (mesh->impostor_roughness != defaults.impostor_roughness) node["impostor_roughness"] = mesh->impostor_roughness;
    if (mesh->impostor_albedo_scale != defaults.impostor_albedo_scale) node["impostor_albedo_scale"] = mesh->impostor_albedo_scale;
    if (mesh->impostor_distance != defaults.impostor_distance) node["impostor_distance"] = mesh->impostor_distance;

    if (!mesh->impostor_hull.empty()) {
      auto hull = YAML::Node{YAML::NodeType::Sequence};

      for (const auto& point : mesh->impostor_hull) {
        hull.push_back(point.x());
        hull.push_back(point.y());
      }

      hull.SetStyle(YAML::EmitterStyle::Flow);
      node["impostor_hull"] = hull;
    }

    // Written only when there are any, so .meta files and hashes from before events stay as they were.
    if (!mesh->clip_events.empty()) {
      auto clips = YAML::Node{YAML::NodeType::Sequence};

      for (const auto& clip : mesh->clip_events) {
        auto clip_node = YAML::Node{};
        clip_node["clip"] = clip.clip_name;

        auto events = YAML::Node{YAML::NodeType::Sequence};

        for (const auto& event : clip.events) {
          auto event_node = YAML::Node{};
          event_node["time"] = event.time;
          event_node["name"] = event.name;
          event_node["float"] = event.float_parameter;
          event_node["int"] = event.int_parameter;
          event_node["string"] = event.string_parameter;
          event_node["min_weight"] = event.min_weight;
          events.push_back(event_node);
        }

        clip_node["events"] = events;
        clips.push_back(clip_node);
      }

      node["clip_events"] = clips;
    }
  } else if (const auto* font = std::get_if<font_import_settings>(&settings)) {
    node["reference_size"] = font->reference_size;
    node["first_codepoint"] = font->first_codepoint;
    node["codepoint_count"] = font->codepoint_count;
    node["fallbacks"] = font->fallbacks;
  } else if (const auto* audio = std::get_if<audio_clip_import_settings>(&settings)) {
    node["load_type"] = std::string{reflection::to_string(audio->load_type)};
    node["force_mono"] = audio->force_mono;
  }

  return node;
}

auto import_settings_hash(const import_settings& settings) -> std::uint64_t {
  if (std::holds_alternative<std::monostate>(settings)) {
    return 0u;
  }

  // Clip events and the animation graph never reach the cooked data.
  auto hashed = settings;

  if (auto* mesh = std::get_if<mesh_import_options>(&hashed)) {
    mesh->clip_events.clear();
    mesh->lod_bias = mesh_import_options{}.lod_bias;
    mesh->lod_distances.clear();
    mesh->impostor_color_atlas = mesh_import_options{}.impostor_color_atlas;
    mesh->impostor_normal_atlas = mesh_import_options{}.impostor_normal_atlas;
    mesh->impostor_centre_height = mesh_import_options{}.impostor_centre_height;
    mesh->impostor_radius = mesh_import_options{}.impostor_radius;
    mesh->impostor_roughness = mesh_import_options{}.impostor_roughness;
    mesh->impostor_albedo_scale = mesh_import_options{}.impostor_albedo_scale;
    mesh->impostor_distance = mesh_import_options{}.impostor_distance;
    mesh->impostor_hull.clear();
    mesh->animation_graph = mesh_import_options{}.animation_graph;
  }

  auto emitter = YAML::Emitter{};
  emitter << YAML::Flow << encode_import_settings(hashed);

  return utility::fnv1a_hash<char, std::uint64_t>{}(std::string_view{emitter.c_str()});
}

auto import_settings_hash(const import_settings& settings, const std::filesystem::path& source) -> std::uint64_t {
  auto hash = import_settings_hash(settings);

  const auto* mesh = std::get_if<mesh_import_options>(&settings);

  if (mesh == nullptr || mesh->lods != lod_mode::manual) {
    return hash;
  }

  // Size and modification time stand in for the content, which is too costly to hash each time an asset is checked.
  for (const auto& level : mesh->authored_lods) {
    const auto file = source.parent_path() / level.file;
    auto error = std::error_code{};
    const auto size = std::filesystem::file_size(file, error);
    const auto time = error ? std::filesystem::file_time_type::duration::zero() : std::filesystem::last_write_time(file, error).time_since_epoch();
    const auto signature = fmt::format("{}|{}|{}", level.file, error ? 0u : size, time.count());

    hash ^= utility::fnv1a_hash<char, std::uint64_t>{}(std::string_view{signature}) + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
  }

  return hash;
}

} // namespace sbx::assets
