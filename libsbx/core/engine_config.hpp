// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CORE_ENGINE_CONFIG_HPP_
#define LIBSBX_CORE_ENGINE_CONFIG_HPP_

#include <filesystem>
#include <cstdint>
#include <optional>
#include <string>

#include <libsbx/math/vector2.hpp>

#include <libsbx/core/threading_policy.hpp>

namespace sbx::core {

/**
 * @brief Specifies the project to open (or scaffold, if it doesn't exist yet) at engine
 * construction. See @ref engine_config::project.
 */
struct project_config {
  std::filesystem::path root{};
  std::string name{"Untitled"};
}; // struct project_config

/**
 * @brief Engine-wide settings, set once at construction and queryable from anywhere via
 * `engine::config()`. Plain aggregate — free to grow with more fields later.
 */
struct engine_config {
  core::threading_policy threading{threading_policy::multi_threaded};

  /** @brief async_module's worker threads. Unset: one per core left after the main thread and, with multi_threaded, the render thread. 0 runs every job on the thread that waits for it. */
  std::optional<std::uint32_t> worker_count{};

  /**
   * @brief The project to open at startup. Resolved by `engine`'s own constructor — before
   * any module constructs — so `engine::project()` is available from the very first module
   * onward. Unset models a future projectless/launcher flow; not implemented yet.
   */
  std::optional<project_config> project{};

  /**
   * @brief Whether this process is the game itself (the runtime player) rather than a tool like the editor or launcher.
   * A game keeps its logs and caches in its own per-user directory (see engine::persistent_data_directory); tools share `user_data_directory()`.
   */
  bool is_game{false};

  /**
   * @brief The OS window's size, in windowed mode (see platform::window::windowed_create_info).
   * Read by platform_module's constructor; unset falls back to its own default (a large, roughly
   * full-HD-ish window, right for a 3D-content app like editor/demo). The launcher sets this
   * explicitly to something much smaller — it's a project picker, not a 3D viewport, and
   * shouldn't default to filling the screen.
   */
  std::optional<math::vector2u> window_size{};
}; // struct engine_config

} // namespace sbx::core

#endif // LIBSBX_CORE_ENGINE_CONFIG_HPP_
