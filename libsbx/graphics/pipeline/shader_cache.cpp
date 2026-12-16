// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/graphics/pipeline/shader_cache.hpp>

#include <system_error>
#include <utility>

#include <libsbx/utility/hash.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/filesystem/filesystem_module.hpp>

#include <libsbx/graphics/graphics_module.hpp>

namespace sbx::graphics {

static auto stamp_of(const std::filesystem::path& path) -> file_stamp {
  // A missing file reads as fixed error values, so its appearing counts as a change.
  auto time_error = std::error_code{};
  auto size_error = std::error_code{};

  const auto write_time = std::filesystem::last_write_time(path, time_error);
  const auto size = std::filesystem::file_size(path, size_error);

  return file_stamp{write_time, size};
}

shader_cache::shader_cache() {

}

auto shader_cache::get(const request& request) -> memory::observer_ptr<const shader> {
  // Keyed on the request path as written (e.g. "engine://shaders/passes/shadow.slang"), so the
  // cache key stays stable regardless of where the "engine://" mount happens to point.
  auto lookup = key{request.path.generic_string(), request.entry_points, request.generation};

  if (auto entry = _shaders.find(lookup); entry != _shaders.end()) {
    return memory::make_observer<const shader>(entry->second.get());
  }

  if (auto entry = _failures.find(lookup); entry != _failures.end()) {
    if (stamp_of(entry->second.path) == entry->second.stamp) {
      return {};
    }

    _failures.erase(entry);
  }

  auto& filesystem_module = core::engine::get_module<filesystem::filesystem_module>();
  const auto resolved_path = filesystem_module.native_path_of(request.path);

  // Taken before compiling, so a file rewritten while it compiles is tried again.
  const auto stamp = stamp_of(resolved_path);

  auto compiled = std::unique_ptr<shader>{};

  try {
    compiled = std::make_unique<shader>(resolved_path, request.entry_points, _next_id++, request.material_loader);
  } catch (...) {
    _failures.emplace(std::move(lookup), failure{resolved_path, stamp});
    throw;
  }

  auto [entry, _] = _shaders.emplace(std::move(lookup), std::move(compiled));

  return memory::make_observer<const shader>(entry->second.get());
}

auto shader_cache::key_hash::operator()(const key& key) const noexcept -> std::size_t {
  auto seed = std::size_t{0u};

  utility::hash_combine(seed, key.path, key.generation);

  for (const auto& entry_point : key.entry_points) {
    utility::hash_combine(seed, entry_point.name, static_cast<std::uint32_t>(entry_point.stage), entry_point.specialization.value_or(std::string{}));
  }

  return seed;
}

} // namespace sbx::graphics
