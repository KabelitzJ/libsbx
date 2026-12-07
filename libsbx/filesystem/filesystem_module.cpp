// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/filesystem/filesystem_module.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ranges>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/exception.hpp>

#include <libsbx/core/executable_directory.hpp>

#include <libsbx/filesystem/native_filesystem.hpp>

namespace sbx::filesystem {

auto _has_marker(const std::filesystem::path& candidate) -> bool {
  auto ec = std::error_code{};
  return std::filesystem::exists(candidate / "manifest.txt", ec);
}

auto engine_data_directory() -> std::filesystem::path {
  static const auto root = []() -> std::filesystem::path {
    // A packaged game always uses its own engine data, never a dev tree an environment variable points at.
    if (const auto& packaged = core::packaged_data_directory()) {
      return *packaged / "engine";
    }

    if (auto* env = std::getenv("SBX_DATA_DIR")) return env;

    // The build tree mirrors the installed layout, so there's exactly one candidate to check:
    // share/libsbx next to the executable's bin/ directory, dev or installed alike.
    if (auto candidate = core::executable_directory() / ".." / "share" / "libsbx"; _has_marker(candidate)) {
      return std::filesystem::canonical(candidate);
    }

    throw std::runtime_error{"engine data directory not found"};
  }();

  return root;
}

auto generated_shaders_directory() -> std::filesystem::path {
  if (core::engine::is_packaged()) {
    return core::engine::persistent_data_directory() / "cache" / "shaders" / "generated";
  }

  return engine_data_directory() / "shaders" / "generated";
}

filesystem_module::filesystem_module()
: _filesystem{std::make_unique<virtual_filesystem>()} {
  // Every engine-internal file (shaders, dotnet assemblies, ...) is loaded through the
  // 'engine://' mount now, so a missing data directory is a hard startup failure, not a
  // degrade-with-a-warning -- there's nothing useful the engine can do without it.
  const auto data_directory = engine_data_directory();

  const auto mount = _filesystem->create_filesystem<native_filesystem>(alias{"engine://"}, data_directory.string());

  if (!mount) {
    throw utility::runtime_error{"Failed to register 'engine://' mount at '{}'", data_directory.string()};
  }

  utility::logger<"filesystem">::debug("Registered 'engine://' mount at '{}'", data_directory.string());

  // Longest alias wins, so this sends only generated shader source to a writable directory.
  if (core::engine::is_packaged()) {
    const auto generated = generated_shaders_directory();

    auto error = std::error_code{};
    std::filesystem::create_directories(generated, error);

    if (!_filesystem->create_filesystem<native_filesystem>(alias{"engine://shaders/generated/"}, generated.string())) {
      throw utility::runtime_error{"Failed to register 'engine://shaders/generated/' mount at '{}'", generated.string()};
    }

    _mount_packs();
  }
}

auto filesystem_module::_mount_packs() -> void {
  const auto& data = *core::packaged_data_directory();

  auto pack_paths = std::vector<std::filesystem::path>{};

  for (const auto& entry : std::filesystem::directory_iterator{data}) {
    if (entry.is_regular_file() && entry.path().extension() == pack_extension) {
      pack_paths.push_back(entry.path());
    }
  }

  std::ranges::sort(pack_paths);

  for (const auto& pack_path : pack_paths) {
    _packs.push_back(std::make_unique<pack_reader>(pack_path));

    for (const auto& [key, entry] : _packs.back()->entries()) {
      _packed_files.insert_or_assign(key, std::pair{_packs.size() - 1u, entry});
    }

    utility::logger<"filesystem">::debug("Mounted pack '{}' ({} files)", pack_path.filename().generic_string(), _packs.back()->entries().size());
  }

  // Checked once: a game without hotfixes or mods shouldn't pay a stat per file read.
  if (auto error = std::error_code{}; std::filesystem::is_directory(data / "override", error)) {
    _override_directory = data / "override";

    utility::logger<"filesystem">::info("Files in '{}' override the packs", _override_directory.generic_string());
  }
}

auto filesystem_module::_pack_key(const std::filesystem::path& path) const -> std::optional<std::string> {
  const auto& data = core::packaged_data_directory();

  if (!data) {
    return std::nullopt;
  }

  const auto relative = path.lexically_normal().lexically_relative(*data);

  if (relative.empty() || *relative.begin() == "..") {
    return std::nullopt;
  }

  return relative.generic_string();
}

auto filesystem_module::read_packed(const std::filesystem::path& path) const -> std::optional<std::string> {
  const auto key = _pack_key(path);

  if (!key) {
    return std::nullopt;
  }

  if (!_override_directory.empty()) {
    if (auto in = std::ifstream{_override_directory / *key, std::ios::binary}; in) {
      return std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    }
  }

  const auto entry = _packed_files.find(*key);

  if (entry == _packed_files.end()) {
    return std::nullopt;
  }

  const auto& [pack, location] = entry->second;

  return _packs[pack]->read(location);
}

auto filesystem_module::is_packed(const std::filesystem::path& path) const -> bool {
  const auto key = _pack_key(path);

  if (!key) {
    return false;
  }

  if (auto error = std::error_code{}; !_override_directory.empty() && std::filesystem::is_regular_file(_override_directory / *key, error)) {
    return true;
  }

  return _packed_files.contains(*key);
}

filesystem_module::~filesystem_module() {

}

auto filesystem_module::update() -> void {
  SBX_PROFILE_SCOPE("filesystem_module::update");
}

} // namespace sbx::filesystem
