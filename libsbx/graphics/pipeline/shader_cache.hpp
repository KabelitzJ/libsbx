// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_GRAPHICS_PIPELINE_SHADER_CACHE_HPP_
#define LIBSBX_GRAPHICS_PIPELINE_SHADER_CACHE_HPP_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/graphics/pipeline/shader.hpp>
#include <libsbx/graphics/pipeline/shader_compiler.hpp>

namespace sbx::graphics {

/** @brief A file's last write time and size, to notice that it changed. */
struct file_stamp {
  std::filesystem::file_time_type write_time{};
  std::uintmax_t size{0u};

  auto operator==(const file_stamp&) const -> bool = default;
}; // struct file_stamp

/**
 * @brief Owns every compiled shader for the run, deduplicated by source path and requested entry points.
 *
 * Each distinct shader gets a stable @ref shader::id_type that pipelines key on. Not thread-safe — compilation is a render-thread operation, like the resource pool.
 */
class shader_cache : public utility::noncopyable {

public:

  struct request {
    std::filesystem::path path;
    std::vector<shader_compiler::entry_point_request> entry_points;
    // Part of the key only: a new generation of an edited file compiles anew instead of hitting the stale entry.
    std::uint64_t generation{0u};
    // Passed to shader_compiler::compile on a miss; not part of the key, since the loader only changes with the generation.
    std::string_view material_loader{};
  }; // struct request

  explicit shader_cache();

  ~shader_cache() = default;

  /**
   * @brief The shader for a request, compiled on first use.
   *
   * A failed compile is remembered and not repeated until the entry file changes.
   * A change in an included file alone does not retry it.
   *
   * @param request The source file, entry points and generation.
   *
   * @return The shader, or null if an earlier compile of it failed.
   *
   * @throws utility::runtime_error If this call compiles the shader and fails.
   */
  [[nodiscard]] auto get(const request& request) -> memory::observer_ptr<const shader>;

private:

  struct key {
    std::string path;
    std::vector<shader_compiler::entry_point_request> entry_points;
    std::uint64_t generation;

    auto operator==(const key&) const -> bool = default;
  }; // struct key

  struct key_hash {
    auto operator()(const key& key) const noexcept -> std::size_t;
  }; // struct key_hash

  struct failure {
    std::filesystem::path path;
    file_stamp stamp;
  }; // struct failure

  std::unordered_map<key, std::unique_ptr<shader>, key_hash> _shaders{};
  std::unordered_map<key, failure, key_hash> _failures{};
  shader::id_type _next_id{1u};

}; // class shader_cache

} // namespace sbx::graphics

#endif // LIBSBX_GRAPHICS_PIPELINE_SHADER_CACHE_HPP_
