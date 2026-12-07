// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CORE_USER_DATA_DIRECTORY_HPP_
#define LIBSBX_CORE_USER_DATA_DIRECTORY_HPP_

#include <filesystem>
#include <string>
#include <string_view>

namespace sbx::core {

/**
 * @brief Where per-user, cross-project engine state lives — today just @ref projects_module's
 * recent-projects list. Deliberately never inside any project (it has to be readable before one
 * is open, e.g. by the launcher). `#ifdef`-branched per OS the same way filesystem_module's
 * dormant `_executable_directory()` is: `%APPDATA%\libsbx` on Windows, `~/Library/Application
 * Support/libsbx` on macOS, `$XDG_CONFIG_HOME/libsbx` (falling back to `~/.config/libsbx`) on
 * Linux. Does not create the directory — callers create it on first write.
 */
[[nodiscard]] auto user_data_directory() -> std::filesystem::path;

/**
 * @brief A user-entered name made safe as one file or directory name on every platform.
 *
 * Characters invalid in Windows file names (`<>:"/\\|?*` and control characters) and a trailing dot or space become `_`; empty becomes `_`; case is kept.
 *
 * @param name The name, e.g. a product name.
 *
 * @return The safe name.
 */
[[nodiscard]] auto file_name_safe(std::string_view name) -> std::string;

/**
 * @brief Where a game keeps its per-user data (logs, caches, saves), like Unity's persistentDataPath.
 *
 * `%APPDATA%\\<company>\\<product>` on Windows, `$XDG_DATA_HOME/<company>/<product>` (falling back to `~/.local/share/<company>/<product>`) on Linux.
 * Characters that can't appear in a file name are replaced by `_`; case is kept.
 * Does not create the directory.
 *
 * @param company The project's company name.
 * @param product The project's product name.
 *
 * @return The game's per-user data directory.
 *
 * @throws std::runtime_error If the platform's base directory can't be determined.
 */
[[nodiscard]] auto game_data_directory(std::string_view company, std::string_view product) -> std::filesystem::path;

/**
 * @brief The current user's home directory (`%USERPROFILE%` on Windows, `$HOME` elsewhere) —
 * unlike @ref user_data_directory, this is the plain home directory itself, not an
 * application-specific subfolder of it. Used to resolve dev-time default project locations
 * (e.g. `<home>/Development/<project>`) without hardcoding a path.
 */
[[nodiscard]] auto user_home_directory() -> std::filesystem::path;

} // namespace sbx::core

#endif // LIBSBX_CORE_USER_DATA_DIRECTORY_HPP_
