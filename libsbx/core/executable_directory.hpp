// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CORE_EXECUTABLE_DIRECTORY_HPP_
#define LIBSBX_CORE_EXECUTABLE_DIRECTORY_HPP_

#include <filesystem>
#include <optional>
#include <string_view>

namespace sbx::core {

/** @brief The file inside a packaged game's `data/` folder whose presence marks the build as packaged. */
inline constexpr auto packaged_build_file_name = std::string_view{"build.yaml"};

/**
 * @brief The directory containing the running executable.
 *
 * Resolved through the OS (`GetModuleFileNameW` on Windows, `_NSGetExecutablePath` on macOS, `/proc/self/exe` on Linux), never from `argv[0]` or the working directory, so it's right however the executable was launched.
 *
 * @return The executable's directory.
 *
 * @throws std::runtime_error If the OS can't report the executable's path.
 */
[[nodiscard]] auto executable_directory() -> std::filesystem::path;

/**
 * @brief The `data/` folder of a packaged game, if this executable is one.
 *
 * A build is packaged when `<executable_directory()>/data/build.yaml` exists.
 * Checked once per process.
 *
 * @return The packaged data directory, or `std::nullopt` for a dev or tool executable.
 *
 * @throws std::runtime_error If the OS can't report the executable's path.
 */
[[nodiscard]] auto packaged_data_directory() -> const std::optional<std::filesystem::path>&;

} // namespace sbx::core

#endif // LIBSBX_CORE_EXECUTABLE_DIRECTORY_HPP_
