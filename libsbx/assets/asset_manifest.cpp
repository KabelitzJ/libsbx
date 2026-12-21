// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/asset_manifest.hpp>

#include <algorithm>
#include <fstream>
#include <limits>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/hash.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::assets {

static constexpr auto unknown_settings_hash = std::numeric_limits<std::uint64_t>::max();

asset_manifest::~asset_manifest() {
  _save_manifest();
}

auto asset_manifest::import(const std::filesystem::path& path) -> math::uuid {
  ensure_loaded();

  // A packaged build's content is fixed: a path either is in the build or isn't, and nothing gets a new .meta.
  if (core::engine::is_packaged()) {
    const auto uuid = find(path);

    if (uuid == math::uuid::nil()) {
      utility::logger<"assets">::warn("'{}' is not part of this build", relative(path).generic_string());
    }

    return uuid;
  }

  const auto key = path.generic_string();

  if (const auto entry = _uuids.find(key); entry != _uuids.end()) {
    return entry->second;
  }

  const auto uuid = _read_or_create_meta(path);

  _uuids.emplace(key, uuid);
  _paths.emplace(uuid, path);

  auto& entry = _manifest[uuid];
  if (entry.path.empty()) {
    entry.path = path;
    _manifest_dirty = true;
  }

  return uuid;
}

auto asset_manifest::import_directory(const std::filesystem::path& root) -> void {
  ensure_loaded();

  if (!std::filesystem::exists(root)) {
    utility::logger<"assets">::warn("Asset root '{}' does not exist", root.generic_string());

    return;
  }

  for (const auto& entry : std::filesystem::recursive_directory_iterator{root}) {
    if (!entry.is_regular_file()) {
      continue;
    }

    if (is_manifested(asset_type_of(entry.path()))) {
      import(entry.path());
    }
  }
}

auto asset_manifest::entries_of(asset_type type) const -> std::vector<std::pair<math::uuid, std::filesystem::path>> {
  auto entries = std::vector<std::pair<math::uuid, std::filesystem::path>>{};

  for (const auto& [id, path] : _paths) {
    if (_parents.contains(id)) {
      continue;
    }

    auto error = std::error_code{};

    // A packaged build ships only the cooked form of most assets, so their sources are never on disk there.
    if (asset_type_of(path) == type && (core::engine::is_packaged() || std::filesystem::exists(path, error))) {
      entries.emplace_back(id, relative(path));
    }
  }

  return entries;
}

auto asset_manifest::import_settings_of(const math::uuid& id) -> import_settings {
  if (const auto parent = parent_of(id); parent != math::uuid::nil()) {
    return import_settings_of(parent);
  }

  if (const auto cached = _settings.find(id); cached != _settings.end()) {
    return cached->second;
  }

  const auto path = path_of(id);

  if (path.empty()) {
    return std::monostate{};
  }

  const auto type = asset_type_of(path);
  auto settings = default_import_settings(type, path);

  if (has_import_settings(type)) {
    try {
      settings = decode_import_settings(type, filesystem::load_yaml(_meta_path(path))["importer"], path);
    } catch (const std::exception& exception) {
      utility::logger<"assets">::warn("Could not read import settings from '{}' ({}); using defaults", _meta_path(path).generic_string(), exception.what());
    }
  }

  _settings.emplace(id, settings);

  return settings;
}

auto asset_manifest::set_import_settings(const math::uuid& id, const import_settings& settings) -> void {
  utility::assert_that(!core::engine::is_packaged(), "A packaged build's import settings are read-only");

  const auto path = path_of(id);

  if (path.empty()) {
    utility::logger<"assets">::warn("set_import_settings: unknown uuid {}", id);
    return;
  }

  const auto meta_path = _meta_path(path);

  auto node = YAML::Node{};

  try {
    node = YAML::LoadFile(meta_path.string());
  } catch (const std::exception&) {
    node = YAML::Node{};
  }

  node["uuid"] = id;
  node["importer"] = encode_import_settings(settings);

  auto out = std::ofstream{meta_path};
  out << node;

  _settings[id] = settings;
}

auto asset_manifest::find(const std::filesystem::path& path) const -> math::uuid {
  const auto entry = _uuids.find(path.generic_string());

  return entry != _uuids.end() ? entry->second : math::uuid::nil();
}

auto asset_manifest::register_derived(const math::uuid& derived, const math::uuid& parent, std::string name) -> void {
  ensure_loaded();

  if (core::engine::is_packaged()) {
    return;
  }

  const auto path = _paths.find(parent);

  if (path == _paths.end()) {
    utility::logger<"assets">::warn("register_derived: unknown parent {}", parent);
    return;
  }

  _paths[derived] = path->second;
  _parents[derived] = parent;

  auto& entry = _manifest[derived];

  if (entry.path != path->second || entry.parent != parent || entry.name != name) {
    entry.path = path->second;
    entry.parent = parent;
    entry.name = std::move(name);
    _manifest_dirty = true;
  }
}

auto asset_manifest::derived_name_of(const math::uuid& id) const -> std::string {
  const auto entry = _manifest.find(id);

  return entry != _manifest.end() ? entry->second.name : std::string{};
}

auto asset_manifest::parent_of(const math::uuid& id) const -> math::uuid {
  const auto entry = _parents.find(id);

  return entry != _parents.end() ? entry->second : math::uuid::nil();
}

auto asset_manifest::derived_of(const math::uuid& parent) const -> std::vector<math::uuid> {
  auto derived = std::vector<math::uuid>{};

  for (const auto& [id, owner] : _parents) {
    if (owner == parent) {
      derived.push_back(id);
    }
  }

  return derived;
}

auto asset_manifest::forget(const math::uuid& id) -> void {
  _drop_derived(id);
  _manifest_dirty = true;

  if (const auto path = _paths.find(id); path != _paths.end()) {
    _uuids.erase(path->second.generic_string());
    _paths.erase(path);
  }

  _settings.erase(id);

  if (_manifest.erase(id) > 0u) {
    _manifest_dirty = true;
    _save_manifest();
  }
}

auto asset_manifest::path_of(const math::uuid& id) const -> std::filesystem::path {
  if (const auto entry = _paths.find(id); entry != _paths.end()) {
    return entry->second;
  }

  return {};
}

auto asset_manifest::ensure_loaded() -> void {
  if (_manifest_loaded) {
    return;
  }

  _manifest_loaded = true;

  _load_manifest();
}

auto asset_manifest::absolute(const std::filesystem::path& relative) -> std::filesystem::path {
  const auto& project = core::engine::project();

  return project.assets_directory() / relative;
}

// Inverse of absolute(): a path relative to assets_directory(), as stored in e.g. .material texture slots.
auto asset_manifest::relative(const std::filesystem::path& absolute) -> std::filesystem::path {
  const auto& project = core::engine::project();

  return std::filesystem::relative(absolute, project.assets_directory());
}

auto asset_manifest::cooked_path(const math::uuid& id, std::string_view extension) const -> std::filesystem::path {
  const auto& project = core::engine::project();

  return project.library_directory() / fmt::format("{}{}", id.value(), extension);
}

auto asset_manifest::is_cooked_stale(const math::uuid& id, const std::filesystem::path& source, const std::filesystem::path& cooked, std::uint32_t cooker_version) -> bool {
  // A packaged build has no sources to recook from; a missing cooked file fails at load instead.
  if (core::engine::is_packaged()) {
    return false;
  }

  if (!std::filesystem::exists(cooked)) {
    return true;
  }

  const auto entry = _manifest.find(id);

  if (entry == _manifest.end() || entry->second.cooker_version != cooker_version) {
    return true;
  }

  const auto settings_hash = import_settings_hash(import_settings_of(id), source);

  // unknown_settings_hash: cooked before settings were tracked; trust that cook rather than recooking every asset once.
  if (entry->second.settings_hash == unknown_settings_hash) {
    entry->second.settings_hash = settings_hash;
    _manifest_dirty = true;
  } else if (entry->second.settings_hash != settings_hash) {
    return true;
  }

  auto error = std::error_code{};
  const auto mtime = std::filesystem::last_write_time(source, error);

  if (error) {
    return true;
  }

  const auto mtime_count = mtime.time_since_epoch().count();

  if (entry->second.source_mtime == mtime_count) {
    return false; // fast path: unchanged since last cook
  }

  // mtime changed: confirm with a content hash before recooking.
  if (entry->second.source_hash == utility::hash_file(source)) {
    entry->second.source_mtime = mtime_count; // touched, not changed
    _manifest_dirty = true;
    return false;
  }

  return true;
}

auto asset_manifest::record_cook(const math::uuid& id, std::uint32_t cooker_version, const std::filesystem::path& source) -> void {
  auto error = std::error_code{};
  const auto mtime = std::filesystem::last_write_time(source, error);
  const auto mtime_count = error ? std::int64_t{0} : mtime.time_since_epoch().count();
  const auto hash = utility::hash_file(source);

  auto& entry = _manifest[id];
  entry.cooker_version = cooker_version;
  entry.source_hash = hash;
  entry.source_mtime = mtime_count;
  entry.settings_hash = import_settings_hash(import_settings_of(id), source);
  _manifest_dirty = true;

  _save_manifest();
}

auto asset_manifest::_manifest_path() const -> std::filesystem::path {
  // A packaged build's manifest is its content index, written by the build step.
  return core::engine::project().library_directory() / (core::engine::is_packaged() ? "content.yaml" : "manifest.yaml");
}

auto asset_manifest::_load_manifest() -> void {
  const auto path = _manifest_path();

  if (!filesystem::file_exists(path)) {
    return;
  }

  auto root = YAML::Node{};

  try {
    root = filesystem::load_yaml(path);
  } catch (const std::exception& exception) {
    utility::logger<"assets">::warn("Could not read asset manifest '{}' ({})", path.generic_string(), exception.what());
    return;
  }

  const auto assets = root["assets"];

  if (!assets) {
    return;
  }

  const auto is_packaged = core::engine::is_packaged();

  for (const auto node : assets) {
    const auto uuid = node["uuid"].as<math::uuid>();

    auto entry = manifest_entry{};

    // content.yaml stores assets-relative paths and nothing about cooking, since a packaged build never recooks.
    if (is_packaged) {
      entry.path = absolute(node["path"].as<std::string>());
    } else {
      entry.path = node["path"].as<std::string>();
      entry.cooker_version = node["cooker_version"].as<std::uint32_t>();
      entry.source_hash = node["source_hash"].as<std::uint64_t>();
      entry.source_mtime = node["source_mtime"].as<std::int64_t>();
      entry.settings_hash = node["settings_hash"].as<std::uint64_t>(unknown_settings_hash);
    }

    if (const auto parent = node["parent"]) {
      entry.parent = parent.as<math::uuid>();
      entry.name = node["name"].as<std::string>("");
      _parents.emplace(uuid, entry.parent);
    } else {
      _uuids.emplace(entry.path.generic_string(), uuid);
    }

    _paths.emplace(uuid, entry.path);
    _manifest.emplace(uuid, std::move(entry));
  }

  utility::logger<"assets">::debug("Loaded asset manifest: {} entries", _manifest.size());
}

auto asset_manifest::_save_manifest() -> void {
  if (!_manifest_dirty || core::engine::is_packaged()) {
    return;
  }

  auto emitter = YAML::Emitter{};

  emitter << YAML::BeginMap;
  emitter << YAML::Key << "version" << YAML::Value << 1u;
  emitter << YAML::Key << "assets" << YAML::Value << YAML::BeginSeq;

  for (const auto& [uuid, entry] : _manifest) {
    emitter << YAML::BeginMap;
    emitter << YAML::Key << "uuid" << YAML::Value << uuid.value();
    emitter << YAML::Key << "path" << YAML::Value << entry.path.generic_string();
    emitter << YAML::Key << "cooker_version" << YAML::Value << entry.cooker_version;
    emitter << YAML::Key << "source_hash" << YAML::Value << entry.source_hash;
    emitter << YAML::Key << "source_mtime" << YAML::Value << entry.source_mtime;
    emitter << YAML::Key << "settings_hash" << YAML::Value << entry.settings_hash;

    if (entry.parent != math::uuid::nil()) {
      emitter << YAML::Key << "parent" << YAML::Value << entry.parent.value();

      if (!entry.name.empty()) {
        emitter << YAML::Key << "name" << YAML::Value << entry.name;
      }
    }

    emitter << YAML::EndMap;
  }

  emitter << YAML::EndSeq;
  emitter << YAML::EndMap;

  auto error = std::error_code{};
  std::filesystem::create_directories(_manifest_path().parent_path(), error);

  auto out = std::ofstream{_manifest_path()};
  out << emitter.c_str();

  _manifest_dirty = false;
}

auto asset_manifest::move(const std::filesystem::path& old_path, const std::filesystem::path& new_path, std::vector<std::pair<std::filesystem::path, std::filesystem::path>>& moved_assets) -> bool {
  utility::assert_that(!core::engine::is_packaged(), "A packaged build's content can't be moved");

  ensure_loaded();

  auto ec = std::error_code{};
  std::filesystem::rename(old_path, new_path, ec);

  if (ec) {
    return false;
  }

  // The .meta has already moved next to `to` with the rename.
  const auto remap_one = [this, &moved_assets](const std::filesystem::path& from, const std::filesystem::path& to) {
    const auto entry = _uuids.find(from.generic_string());

    if (entry == _uuids.end()) {
      return; // never imported
    }

    const auto uuid = entry->second;
    _uuids.erase(entry);
    _uuids.emplace(to.generic_string(), uuid);
    _paths[uuid] = to;

    if (auto manifest_entry = _manifest.find(uuid); manifest_entry != _manifest.end()) {
      manifest_entry->second.path = to;
    }

    for (const auto& [derived, parent] : _parents) {
      if (parent == uuid) {
        _paths[derived] = to;
        _manifest[derived].path = to;
      }
    }

    moved_assets.emplace_back(relative(from), relative(to));
    _manifest_dirty = true;
  };

  auto is_directory_ec = std::error_code{};
  const auto is_directory = std::filesystem::is_directory(new_path, is_directory_ec);

  if (!is_directory) {
    auto old_meta = old_path;
    old_meta += ".meta";

    if (std::filesystem::exists(old_meta)) {
      auto new_meta = new_path;
      new_meta += ".meta";

      auto meta_ec = std::error_code{};
      std::filesystem::rename(old_meta, new_meta, meta_ec);
    }

    remap_one(old_path, new_path);
  } else {
    // Collect first: remapping _uuids while iterating it would invalidate the loop.
    const auto old_prefix = old_path.generic_string() + "/";

    auto affected = std::vector<std::pair<std::filesystem::path, std::filesystem::path>>{};

    for (const auto& [key, uuid] : _uuids) {
      if (key.starts_with(old_prefix)) {
        auto new_child = new_path / std::filesystem::path{key.substr(old_prefix.size())};
        affected.emplace_back(std::filesystem::path{key}, std::move(new_child));
      }
    }

    for (const auto& [from, to] : affected) {
      remap_one(from, to);
    }
  }

  _save_manifest();

  return true;
}

auto asset_manifest::remove(const std::filesystem::path& path) -> void {
  utility::assert_that(!core::engine::is_packaged(), "A packaged build's content can't be removed");

  ensure_loaded();

  auto ec = std::error_code{};
  const auto is_directory = std::filesystem::is_directory(path, ec);

  if (is_directory) {
    const auto prefix = path.generic_string() + "/";

    for (const auto& [key, uuid] : _uuids) {
      if (key.starts_with(prefix)) {
        _paths.erase(uuid);
        _settings.erase(uuid);
        _manifest.erase(uuid);
        _manifest_dirty = true;

        _drop_derived(uuid);
      }
    }

    std::erase_if(_uuids, [&prefix](const auto& item) { return item.first.starts_with(prefix); });

    std::filesystem::remove_all(path, ec);
  } else {
    const auto entry = _uuids.find(path.generic_string());

    if (entry != _uuids.end()) {
      const auto uuid = entry->second;
      _uuids.erase(entry);
      _paths.erase(uuid);
      _settings.erase(uuid);
      _manifest.erase(uuid);
      _manifest_dirty = true;

      _drop_derived(uuid);
    }

    auto meta_path = path;
    meta_path += ".meta";
    std::filesystem::remove(meta_path, ec);

    std::filesystem::remove(path, ec);
  }

  _save_manifest();
}

auto asset_manifest::_drop_derived(const math::uuid& parent) -> void {
  std::erase_if(_parents, [&](const auto& item) {
    if (item.second != parent) {
      return false;
    }

    _paths.erase(item.first);
    _manifest.erase(item.first);

    return true;
  });
}

auto asset_manifest::_meta_path(const std::filesystem::path& path) -> std::filesystem::path {
  auto meta_path = path;
  meta_path += ".meta";

  return meta_path;
}

auto asset_manifest::_read_or_create_meta(const std::filesystem::path& path) -> math::uuid {
  const auto meta_path = _meta_path(path);

  if (std::filesystem::exists(meta_path)) {
    try {
      const auto node = YAML::LoadFile(meta_path.string());
      return node["uuid"].as<math::uuid>();
    } catch (const std::exception& exception) {
      utility::logger<"assets">::warn("Invalid meta '{}' ({}); regenerating", meta_path.generic_string(), exception.what());
    }
  }

  const auto uuid = math::uuid::create();

  auto node = YAML::Node{};
  node["uuid"] = uuid;

  // Written out so the settings are visible and diffable next to the asset, like Unity's importer blocks.
  if (const auto type = asset_type_of(path); has_import_settings(type)) {
    node["importer"] = encode_import_settings(default_import_settings(type, path));
  }

  auto out = std::ofstream{meta_path};
  out << node;

  utility::logger<"assets">::debug("Imported '{}' as {}", path.generic_string(), uuid);

  return uuid;
}

} // namespace sbx::assets
