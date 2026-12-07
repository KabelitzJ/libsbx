// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_BUILD_PIPELINE_HPP_
#define EDITOR_BUILD_PIPELINE_HPP_

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <libsbx/math/uuid.hpp>

namespace editor {

/** @brief What to build: a runtime template, where to, and what to call the executable. */
struct build_settings {
  std::string platform{};
  std::filesystem::path output_directory{};
  std::string executable_name{};
}; // struct build_settings

/**
 * @brief Turns the open project into a standalone game folder from a runtime template (File > Build, `editor --build`).
 *
 * Main thread only, like the asset manifest it cooks through.
 * The work is split into steps so the editor can draw progress between them; the headless build just calls step() until it's done.
 * Everything is written to `<output>.tmp` and renamed into place at the end, so a failed build leaves nothing half-written.
 */
class build_pipeline final {

public:

  /**
   * @brief The runtime templates installed next to the engine data, by platform name.
   *
   * @return The platform names, e.g. "linux-x86_64", sorted.
   */
  [[nodiscard]] static auto available_platforms() -> std::vector<std::string>;

  /**
   * @brief The platform this editor runs on, whose builds Build And Run can start.
   *
   * @return The host platform name.
   */
  [[nodiscard]] static auto host_platform() -> std::string;

  /**
   * @brief Starts a build: recompiles the scripts and lists every asset to cook.
   *
   * Fails right away (see error()) when the template is missing, the output folder isn't safe to replace, or the scripts don't compile.
   *
   * @param settings What to build.
   */
  auto start(build_settings settings) -> void;

  /** @brief Does about one frame's worth of work: cooks assets for a few milliseconds, or writes the build folder once everything is cooked. */
  auto step() -> void;

  /**
   * @brief Whether a build has started and not yet finished or failed.
   *
   * @return True while step() has work left.
   */
  [[nodiscard]] auto is_running() const noexcept -> bool {
    return _stage == stage::cooking || _stage == stage::writing;
  }

  /**
   * @brief How far the running or last build got.
   *
   * @return A fraction from 0 to 1.
   */
  [[nodiscard]] auto progress() const noexcept -> std::float_t;

  /**
   * @brief What the build is doing right now, for a progress bar.
   *
   * @return A short status line.
   */
  [[nodiscard]] auto status() const -> const std::string& {
    return _status;
  }

  /**
   * @brief Why the last build failed.
   *
   * @return The error, or nullopt if it hasn't failed.
   */
  [[nodiscard]] auto error() const -> const std::optional<std::string>& {
    return _error;
  }

  /**
   * @brief Whether the last build finished successfully.
   *
   * @return True once a build is written and in place.
   */
  [[nodiscard]] auto succeeded() const noexcept -> bool {
    return _stage == stage::done;
  }

  /**
   * @brief The built game's executable, valid once succeeded() is true.
   *
   * @return The executable path.
   */
  [[nodiscard]] auto executable_path() const -> std::filesystem::path;

private:

  enum class stage {
    idle,
    cooking,
    writing,
    done,
    failed
  }; // enum class stage

  /**
   * @brief Ends the build as failed and removes its staging folder.
   *
   * @param message Why it failed.
   */
  auto _fail(std::string message) -> void;

  /** @brief Writes the whole game folder into staging and moves it into place; throws std::filesystem::filesystem_error on an I/O failure. */
  auto _write() -> void;

  /**
   * @brief The executable's file name for the chosen platform.
   *
   * @return The sanitized name, with `.exe` on Windows.
   */
  [[nodiscard]] auto _executable_file_name() const -> std::string;

  build_settings _settings{};
  stage _stage{stage::idle};
  std::vector<std::pair<sbx::math::uuid, std::filesystem::path>> _assets{};
  std::size_t _next_asset{0u};
  std::string _status{};
  std::optional<std::string> _error{};

}; // class build_pipeline

/**
 * @brief Runs a whole build to completion without the editor loop, for `editor --build`; logs the outcome.
 *
 * @param settings What to build.
 *
 * @return True if the build succeeded.
 */
[[nodiscard]] auto run_build(build_settings settings) -> bool;

} // namespace editor

#endif // EDITOR_BUILD_PIPELINE_HPP_
