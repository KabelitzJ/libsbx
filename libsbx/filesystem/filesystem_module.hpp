// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_FILESYSTEM_FILESYSTEM_MODULE_HPP_
#define LIBSBX_FILESYSTEM_FILESYSTEM_MODULE_HPP_

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <filesystem>

#include <libsbx/core/module.hpp>
#include <libsbx/core/engine.hpp>

#include <libsbx/filesystem/alias.hpp>
#include <libsbx/filesystem/virtual_filesystem.hpp>
#include <libsbx/filesystem/filesystem_base.hpp>
#include <libsbx/filesystem/file_base.hpp>
#include <libsbx/filesystem/pack.hpp>

namespace sbx::filesystem {

/**
 * @brief The root of the engine's shipped runtime data (`shaders/`, `dotnet/`, ...) — the same
 * directory the `engine://` alias is mounted at. Resolved independently of the `filesystem_module`
 * instance (and of whether its `engine://` mount succeeded), so it can be called from anywhere,
 * including before the module exists.
 *
 * Search order: `<data>/engine` in a packaged game (see core::packaged_data_directory), else the `SBX_DATA_DIR` environment variable, else `<core::executable_directory()>/../share/libsbx`
 * — the same relative layout in both the build tree and an installed prefix, validated by the
 * presence of a `manifest.txt`. Throws if neither is found.
 */
[[nodiscard]] auto engine_data_directory() -> std::filesystem::path;

/**
 * @brief Where shader graphs write their generated Slang source, which `engine://shaders/generated/` resolves to.
 *
 * `<engine data>/shaders/generated` in a dev build.
 * A packaged build's engine data is read-only, so there it's `<persistent data>/cache/shaders/generated`, mounted over that alias by filesystem_module.
 *
 * @return The generated shader directory, not necessarily created yet.
 *
 * @throws std::runtime_error If the engine data directory or the per-user directory can't be found.
 */
[[nodiscard]] auto generated_shaders_directory() -> std::filesystem::path;

class filesystem_module final : public utility::noncopyable {
    
public:

  filesystem_module();

  ~filesystem_module();

  auto update() -> void;

  template<typename Type, typename... Args>
  requires (std::is_base_of_v<filesystem_base, Type>)
  auto create_filesystem(const alias& alias, Args&&... args) -> std::shared_ptr<Type> {
    return _filesystem->create_filesystem<Type>(alias, std::forward<Args>(args)...);
  }

  template<typename Type, typename... Args>
  auto create_filesystem(std::string&& alias, Args&&... args) -> std::shared_ptr<Type> {
    return _filesystem->create_filesystem<Type>(std::move(alias), std::forward<Args>(args)...);
  }

  auto open_file(const std::string& path, const file_base::mode mode) -> file_ptr {
    return _filesystem->open_file(path, mode);
  }

  auto create_file(const std::string& path) -> file_ptr {
    return _filesystem->create_file(path);
  }

  auto exists(const std::string& path) const -> bool {
    return _filesystem->exists(path);
  }

  auto all_files() const -> std::vector<std::string> {
    return _filesystem->all_files();
  }

  auto unregister_alias(const alias& alias) -> void {
    _filesystem->unregister_alias(alias);
  }

  auto is_alias_registered(const alias& alias) const -> bool {
    return _filesystem->is_alias_registered(alias);
  }

  auto native_path_of(const std::string& virtual_path) const -> std::filesystem::path {
    return _filesystem->native_path_of(virtual_path);
  }

  auto native_path_of(const std::filesystem::path& virtual_path) const -> std::filesystem::path {
    return _filesystem->native_path_of(virtual_path);
  }

  /**
   * @brief Reads a packaged game's file from its `override/` folder or, failing that, its packs.
   *
   * Safe from any thread: the packs are mounted once, when the module is constructed.
   *
   * @param path An absolute path under the packaged data folder, e.g. `<data>/content/scenes/demo.scene`.
   *
   * @return The file's bytes, or nullopt if neither has it, in which case it may still be a loose file on disk.
   *
   * @throws std::runtime_error If the file is packed but can't be read back.
   */
  [[nodiscard]] auto read_packed(const std::filesystem::path& path) const -> std::optional<std::string>;

  /**
   * @brief Whether read_packed() would find a file, without reading it.
   *
   * @param path An absolute path under the packaged data folder.
   *
   * @return True if the file is in the `override/` folder or a pack.
   */
  [[nodiscard]] auto is_packed(const std::filesystem::path& path) const -> bool;

private:

  /**
   * @brief Opens every `*.sbxpak` in the packaged data folder; on a key in two packs, the one whose name sorts last wins.
   *
   * @throws std::runtime_error If a pack can't be read.
   */
  auto _mount_packs() -> void;

  /**
   * @brief A path's key in the packs: its place under the packaged data folder.
   *
   * @param path An absolute path.
   *
   * @return The key with forward slashes, or nullopt if the path is outside the data folder.
   */
  [[nodiscard]] auto _pack_key(const std::filesystem::path& path) const -> std::optional<std::string>;

  std::unique_ptr<virtual_filesystem> _filesystem;
  std::vector<std::unique_ptr<pack_reader>> _packs{};
  std::unordered_map<std::string, std::pair<std::size_t, pack_entry>> _packed_files{};
  std::filesystem::path _override_directory{};

}; // class filesystem_module

} // namespace sbx::filesystem

#endif // LIBSBX_FILESYSTEM_FILESYSTEM_MODULE_HPP_
