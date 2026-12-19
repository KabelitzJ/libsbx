// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ASSETS_ASSET_MANIFEST_HPP_
#define LIBSBX_ASSETS_ASSET_MANIFEST_HPP_

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/math/uuid.hpp>

#include <libsbx/assets/asset_type.hpp>
#include <libsbx/assets/import_settings.hpp>

namespace sbx::assets {

/**
 * @brief The asset database: uuid <-> source path, plus what was cooked (content hash and cooker version) for staleness checks.
 *
 * Main thread only and deliberately lock-free: asset_residency resolves paths and staleness up front and hands only the results to asset_loader's thread.
 *
 * In a packaged build (core::engine::is_packaged) it is read-only: it loads `content.yaml` (uuid and assets-relative path per asset) from the library directory, nothing is ever stale, and nothing is written.
 */
class asset_manifest final : public utility::noncopyable {

public:

  asset_manifest() = default;

  ~asset_manifest();

  /**
   * @brief Registers an asset by path.
   *
   * A packaged build only looks the path up, warning when it isn't part of the build.
   *
   * @param path A cwd-resolvable path, not assets-relative.
   *
   * @return The asset's stable uuid, or nil in a packaged build for a path outside it.
   */
  auto import(const std::filesystem::path& path) -> math::uuid;

  /**
   * @brief Imports every supported asset under a directory.
   *
   * @param root A cwd-resolvable directory. Empty does not mean the whole assets tree; pass `project.assets_directory()` for that.
   */
  auto import_directory(const std::filesystem::path& root = {}) -> void;

  /**
   * @brief The project-relative path an asset was imported from.
   *
   * @param id The asset's uuid.
   *
   * @return The path, or empty if unknown.
   */
  [[nodiscard]] auto path_of(const math::uuid& id) const -> std::filesystem::path;

  /**
   * @brief Every known asset of a type whose source still exists (in a packaged build, every one in the build), as (uuid, assets-relative path).
   *
   * @param type The asset type.
   *
   * @return The entries, unsorted.
   */
  [[nodiscard]] auto entries_of(asset_type type) const -> std::vector<std::pair<math::uuid, std::filesystem::path>>;

  /**
   * @brief The importer settings from the asset's `.meta`, or the type's defaults.
   *
   * @param id The asset's uuid.
   *
   * @return The settings; monostate for types without an importer or unknown uuids.
   */
  [[nodiscard]] auto import_settings_of(const math::uuid& id) -> import_settings;

  /**
   * @brief Writes the settings into the asset's `.meta`, keeping its uuid. The next load sees the cook as stale; call assets_module::reimport to apply now.
   *
   * @param id The asset's uuid.
   * @param settings The new settings.
   */
  auto set_import_settings(const math::uuid& id, const import_settings& settings) -> void;

  /**
   * @brief The uuid already registered for a path, without creating a `.meta`.
   *
   * @param path A cwd-resolvable path.
   *
   * @return The uuid, or nil if the path was never imported.
   */
  [[nodiscard]] auto find(const std::filesystem::path& path) const -> math::uuid;

  /**
   * @brief Registers an id derived from another asset's cook, such as a part mesh of a model, so it resolves to the same source file and import settings as its parent.
   *
   * Derived ids have their own cook records for staleness but are never listed by entries_of and are forgotten, moved and removed with their parent. Persisted, so they resolve after a restart. A no-op in a packaged build, whose content index already holds them.
   *
   * @param derived The derived uuid.
   * @param parent The uuid of the imported asset it derives from; must be known.
   * @param name What the derived asset is called within its parent, such as a part mesh's name; empty for bookkeeping ids.
   */
  auto register_derived(const math::uuid& derived, const math::uuid& parent, std::string name = {}) -> void;

  /**
   * @brief The name a derived id was registered with.
   *
   * @param id Any uuid.
   *
   * @return The name, or empty when @p id is not derived or has none.
   */
  [[nodiscard]] auto derived_name_of(const math::uuid& id) const -> std::string;

  /**
   * @brief The imported asset a derived id belongs to.
   *
   * @param id Any uuid.
   *
   * @return The parent's uuid, or nil when @p id is not derived.
   */
  [[nodiscard]] auto parent_of(const math::uuid& id) const -> math::uuid;

  /**
   * @brief Every id registered with register_derived for a parent.
   *
   * @param parent The imported asset's uuid.
   *
   * @return The derived uuids, unsorted.
   */
  [[nodiscard]] auto derived_of(const math::uuid& parent) const -> std::vector<math::uuid>;

  /**
   * @brief Drops a uuid whose source is already gone from disk, e.g. deleted outside the editor.
   *
   * @param id The asset's uuid.
   */
  auto forget(const math::uuid& id) -> void;

  /** @brief Loads the manifest from disk on the first call; a no-op afterwards. */
  auto ensure_loaded() -> void;

  [[nodiscard]] static auto absolute(const std::filesystem::path& relative) -> std::filesystem::path;

  [[nodiscard]] static auto relative(const std::filesystem::path& absolute) -> std::filesystem::path;

  /**
   * @brief Where an asset's cooked blob lives, whether or not it exists yet.
   *
   * @param id The asset's uuid.
   * @param extension The cooked file extension.
   *
   * @return The cooked path.
   */
  [[nodiscard]] auto cooked_path(const math::uuid& id, std::string_view extension) const -> std::filesystem::path;

  /** @brief Whether `cooked` must be (re)produced: it's missing, the cooker version or import settings changed, or the source changed since the last cook. Always false in a packaged build. */
  [[nodiscard]] auto is_cooked_stale(const math::uuid& id, const std::filesystem::path& source, const std::filesystem::path& cooked, std::uint32_t cooker_version) -> bool;

  /**
   * @brief Records and persists that `id` was just cooked at `cooker_version` from `source`'s current content and import settings.
   *
   * @param id The asset's uuid.
   * @param cooker_version The cooker version used.
   * @param source The source file.
   */
  auto record_cook(const math::uuid& id, std::uint32_t cooker_version, const std::filesystem::path& source) -> void;

  /**
   * @brief Moves a manifested file or directory on disk, keeping uuids by moving `.meta` sidecars along.
   *
   * @param old_path The cwd-resolvable source path.
   * @param new_path The cwd-resolvable destination path.
   * @param moved_assets Receives an assets-relative (old, new) pair for every manifested file that moved.
   *
   * @return False, with nothing touched, if the filesystem rename failed.
   */
  auto move(const std::filesystem::path& old_path, const std::filesystem::path& new_path, std::vector<std::pair<std::filesystem::path, std::filesystem::path>>& moved_assets) -> bool;

  /**
   * @brief Deletes a manifested file or directory with its `.meta` and drops its entries. Cooked blobs are left as orphans.
   *
   * @param path The cwd-resolvable path to delete.
   */
  auto remove(const std::filesystem::path& path) -> void;

private:

  // Durable uuid -> source path index plus the staleness data recorded at the last cook.
  struct manifest_entry {
    std::filesystem::path path{};      // project source path (same form as _paths)
    std::uint32_t cooker_version{0u};  // cooker that produced the cooked output (0 = never)
    std::uint64_t source_hash{0u};     // source content hash at last cook
    std::int64_t source_mtime{0};      // source mtime at last cook, for the fast path
    std::uint64_t settings_hash{0u};   // import_settings_hash at last cook
    math::uuid parent{math::uuid::nil()}; // nil unless this is a derived id, which shares its parent's path
    std::string name{};                   // a derived id's name within its parent
  }; // struct manifest_entry

  auto _drop_derived(const math::uuid& parent) -> void;

  auto _read_or_create_meta(const std::filesystem::path& path) -> math::uuid;

  [[nodiscard]] static auto _meta_path(const std::filesystem::path& path) -> std::filesystem::path;

  [[nodiscard]] auto _manifest_path() const -> std::filesystem::path;

  auto _load_manifest() -> void;

  auto _save_manifest() -> void;

  std::unordered_map<std::string, math::uuid> _uuids{};
  std::unordered_map<math::uuid, std::filesystem::path> _paths{}; // relative to the assets directory
  std::unordered_map<math::uuid, math::uuid> _parents{}; // derived id -> imported asset; derived ids are in _paths but not in _uuids

  std::unordered_map<math::uuid, manifest_entry> _manifest{};
  std::unordered_map<math::uuid, import_settings> _settings{}; // read lazily from .meta
  bool _manifest_loaded{false};
  bool _manifest_dirty{false};

}; // class asset_manifest

} // namespace sbx::assets

#endif // LIBSBX_ASSETS_ASSET_MANIFEST_HPP_
