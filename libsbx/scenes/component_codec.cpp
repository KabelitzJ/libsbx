// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scenes/component_codec.hpp>

#include <fmt/format.h>

#include <libsbx/assets/primitive_meshes.hpp>

namespace sbx::scenes {

auto mesh_asset_name(const math::uuid& id) -> std::string {
  if (const auto kind = assets::primitive_mesh_kind_of(id); kind.has_value()) {
    return std::string{assets::primitive_mesh_name(*kind)};
  }

  const auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto path = assets_module.path_of(id);

  // A model's part meshes share its file, so the part's own name tells them apart.
  if (const auto part = assets_module.derived_name_of(id); !part.empty()) {
    return fmt::format("{}/{}", path.stem().string(), part);
  }

  return path.stem().string();
}

serialization_context::serialization_context(const YAML::Node& document) {
  const auto assets_node = document["assets"];

  if (!assets_node) {
    return;
  }

  for (const auto table : asset_tables) {
    if (const auto sequence = assets_node[std::string{table}]) {
      _tables[std::string{table}] = YAML::Clone(sequence);

      for (const auto entry : sequence) {
        const auto key = entry["key"].as<std::string>();

        _keys.emplace(entry["uuid"].as<math::uuid>(), key);
        _used_keys.insert(key);
      }
    }
  }
}

auto serialization_context::key_of(std::string_view table, const math::uuid& id, const std::string& name) -> std::string {
  if (const auto found = _keys.find(id); found != _keys.end()) {
    return found->second;
  }

  auto key = name.empty() ? std::string{"asset"} : name;
  auto suffix = 1;

  while (_used_keys.contains(key)) {
    key = fmt::format("{}_{}", name, suffix++);
  }

  _used_keys.insert(key);
  _keys.emplace(id, key);

  auto entry = YAML::Node{};
  entry["key"] = key;
  entry["name"] = name;
  entry["uuid"] = id.value();

  _tables[std::string{table}].push_back(entry);

  return key;
}

auto serialization_context::has_key(const math::uuid& id) const -> bool {
  return _keys.contains(id);
}

auto serialization_context::assets() const -> YAML::Node {
  auto result = YAML::Node{};

  for (const auto table : asset_tables) {
    const auto found = _tables.find(std::string{table});

    result[std::string{table}] = (found != _tables.end()) ? found->second : YAML::Node{YAML::NodeType::Sequence};
  }

  return result;
}

deserialization_context::deserialization_context(const YAML::Node& document) {
  // Indexing a missing key of a const node throws, so a document without the table has no keys instead.
  const auto assets_node = document["assets"];

  if (!assets_node) {
    return;
  }

  for (const auto table : asset_tables) {
    if (const auto sequence = assets_node[std::string{table}]) {
      for (const auto entry : sequence) {
        _uuids.emplace(entry["key"].as<std::string>(), entry["uuid"].as<math::uuid>());
      }
    }
  }
}

} // namespace sbx::scenes
