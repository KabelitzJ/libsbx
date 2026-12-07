// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_FILESYSTEM_PACK_HPP_
#define LIBSBX_FILESYSTEM_PACK_HPP_

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sbx::filesystem {

/** @brief File extension of a pack, e.g. `content_000.sbxpak`. */
inline constexpr auto pack_extension = std::string_view{".sbxpak"};

/** @brief Where one file's bytes are inside a pack. */
struct pack_entry {
  std::uint64_t offset{0u};
  std::uint64_t stored_size{0u};
  std::uint64_t size{0u};
  std::uint64_t hash{0u};
}; // struct pack_entry

/**
 * @brief Writes a `.sbxpak`: files keyed by their path, each compressed on its own with zstd and starting on a 4 KiB boundary.
 *
 * Entries are written in the order they are added; add them sorted, so a build that changes one file changes one region of the pack and a binary diff stays small.
 * A file that doesn't get smaller is stored as it is.
 */
class pack_writer final {

public:

  /**
   * @brief Creates the pack file, replacing one that exists.
   *
   * @param path Where to write the pack.
   *
   * @throws std::runtime_error If the file can't be created.
   */
  explicit pack_writer(const std::filesystem::path& path);

  /**
   * @brief Appends one file.
   *
   * @param key The file's path relative to the folder the pack stands in for, with forward slashes, e.g. `content/scenes/demo.scene`; unique within the pack.
   * @param data The file's bytes.
   *
   * @throws std::runtime_error If the write fails.
   */
  auto add(std::string key, std::string_view data) -> void;

  /**
   * @brief Writes the table of contents; the pack is unreadable until this is called.
   *
   * @throws std::runtime_error If the write fails.
   */
  auto finish() -> void;

  /**
   * @brief How many bytes the pack has so far, for splitting content across packs.
   *
   * @return The current file size.
   */
  [[nodiscard]] auto size() const noexcept -> std::uint64_t {
    return _offset;
  }

private:

  std::ofstream _stream;
  std::filesystem::path _path;
  std::uint64_t _offset{0u};
  std::vector<std::pair<std::string, pack_entry>> _entries{};

}; // class pack_writer

/**
 * @brief Reads a `.sbxpak` written by pack_writer.
 *
 * Reads are safe from any thread: the file is shared behind a lock, and decompression happens outside it.
 */
class pack_reader final {

public:

  /**
   * @brief Opens a pack and reads its table of contents.
   *
   * @param path The pack file.
   *
   * @throws std::runtime_error If the file can't be opened or isn't a pack of this version.
   */
  explicit pack_reader(const std::filesystem::path& path);

  /**
   * @brief Looks up a file.
   *
   * @param key The file's path as it was added.
   *
   * @return Where the file is, or nullopt if the pack doesn't have it.
   */
  [[nodiscard]] auto find(std::string_view key) const -> std::optional<pack_entry>;

  /**
   * @brief Reads and decompresses one file.
   *
   * @param entry The file, from find().
   *
   * @return The file's bytes.
   *
   * @throws std::runtime_error If the read fails or the bytes don't match the hash they were written with.
   */
  [[nodiscard]] auto read(const pack_entry& entry) const -> std::string;

  /**
   * @brief Every file in the pack.
   *
   * @return The keys and where each file is.
   */
  [[nodiscard]] auto entries() const -> const std::unordered_map<std::string, pack_entry>& {
    return _entries;
  }

private:

  std::filesystem::path _path;
  mutable std::ifstream _stream;
  mutable std::mutex _mutex{};
  std::unordered_map<std::string, pack_entry> _entries{};

}; // class pack_reader

} // namespace sbx::filesystem

#endif // LIBSBX_FILESYSTEM_PACK_HPP_
