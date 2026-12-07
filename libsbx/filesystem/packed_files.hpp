// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_FILESYSTEM_PACKED_FILES_HPP_
#define LIBSBX_FILESYSTEM_PACKED_FILES_HPP_

#include <filesystem>
#include <fstream>
#include <istream>
#include <optional>
#include <sstream>
#include <string>

#include <yaml-cpp/yaml.h>

namespace sbx::filesystem {

/**
 * @brief A binary input stream over a file that may be in a packaged game's packs: a drop-in for `std::ifstream{path, std::ios::binary}`.
 *
 * In a packaged game, a file under the data folder is read from its `override/` folder or its packs (see filesystem_module::read_packed), whole and decompressed, before falling back to the disk.
 * Anywhere else it is a plain file stream.
 * Test it like an ifstream: a missing file leaves the stream failed.
 */
class input_file final : public std::istream {

public:

  /**
   * @brief Opens a file for reading.
   *
   * @param path An absolute path.
   *
   * @throws std::runtime_error If the file is packed but can't be read back.
   */
  explicit input_file(const std::filesystem::path& path);

  /**
   * @brief Takes over another stream's file and position.
   *
   * @param other The stream to move from; left without a file.
   */
  input_file(input_file&& other) noexcept;

  input_file(const input_file&) = delete;

  ~input_file() override = default;

  auto operator=(const input_file&) -> input_file& = delete;

  auto operator=(input_file&&) -> input_file& = delete;

private:

  std::filebuf _file{};
  std::stringbuf _memory{std::ios::in};
  bool _is_memory{false};

}; // class input_file

/**
 * @brief Reads a whole file, from a packaged game's packs if it is in them.
 *
 * @param path An absolute path.
 *
 * @return The file's bytes, or nullopt if it doesn't exist.
 *
 * @throws std::runtime_error If the file is packed but can't be read back.
 */
[[nodiscard]] auto read_file(const std::filesystem::path& path) -> std::optional<std::string>;

/**
 * @brief Whether a file exists, in a packaged game's packs or on disk.
 *
 * @param path An absolute path.
 *
 * @return True if read_file() would find it.
 */
[[nodiscard]] auto file_exists(const std::filesystem::path& path) -> bool;

/**
 * @brief Parses a YAML file, from a packaged game's packs if it is in them: a drop-in for `YAML::LoadFile`.
 *
 * @param path An absolute path.
 *
 * @return The parsed document.
 *
 * @throws YAML::BadFile If the file doesn't exist.
 * @throws YAML::ParserException If the file isn't valid YAML.
 * @throws std::runtime_error If the file is packed but can't be read back.
 */
[[nodiscard]] auto load_yaml(const std::filesystem::path& path) -> YAML::Node;

} // namespace sbx::filesystem

#endif // LIBSBX_FILESYSTEM_PACKED_FILES_HPP_
