// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/filesystem/packed_files.hpp>

#include <iterator>
#include <system_error>
#include <utility>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/executable_directory.hpp>

#include <libsbx/filesystem/filesystem_module.hpp>

namespace sbx::filesystem {

// Only a packaged game has packs; the editor, tools and tests never touch the module here, so they work without an engine.
auto read_from_packs(const std::filesystem::path& path) -> std::optional<std::string> {
  if (!core::packaged_data_directory()) {
    return std::nullopt;
  }

  return core::engine::get_module<filesystem_module>().read_packed(path);
}

input_file::input_file(const std::filesystem::path& path)
: std::istream{nullptr} {
  if (auto packed = read_from_packs(path)) {
    _memory.str(std::move(*packed));
    _is_memory = true;
    rdbuf(&_memory);
  } else if (_file.open(path, std::ios::in | std::ios::binary)) {
    rdbuf(&_file);
  } else {
    setstate(std::ios::failbit);
  }
}

input_file::input_file(input_file&& other) noexcept
: std::istream{std::move(other)},
  _file{std::move(other._file)},
  _memory{std::move(other._memory)},
  _is_memory{other._is_memory} {
  set_rdbuf(_is_memory ? static_cast<std::streambuf*>(&_memory) : _file.is_open() ? static_cast<std::streambuf*>(&_file) : nullptr);
}

auto read_file(const std::filesystem::path& path) -> std::optional<std::string> {
  if (auto packed = read_from_packs(path)) {
    return packed;
  }

  auto in = std::ifstream{path, std::ios::binary};

  if (!in) {
    return std::nullopt;
  }

  return std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

auto file_exists(const std::filesystem::path& path) -> bool {
  if (core::packaged_data_directory() && core::engine::get_module<filesystem_module>().is_packed(path)) {
    return true;
  }

  auto error = std::error_code{};

  return std::filesystem::exists(path, error);
}

auto load_yaml(const std::filesystem::path& path) -> YAML::Node {
  auto in = input_file{path};

  if (!in) {
    throw YAML::BadFile{path.string()};
  }

  return YAML::Load(in);
}

} // namespace sbx::filesystem
