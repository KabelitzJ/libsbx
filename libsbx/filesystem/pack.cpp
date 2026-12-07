// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/filesystem/pack.hpp>

#include <array>
#include <cstring>
#include <span>
#include <stdexcept>

#include <fmt/format.h>

#include <libsbx/utility/compression.hpp>
#include <libsbx/utility/fourcc.hpp>
#include <libsbx/utility/hash.hpp>

namespace sbx::filesystem {

inline constexpr auto pack_magic = utility::fourcc_v<"SPAK">;
inline constexpr auto pack_version = std::uint32_t{1u};
inline constexpr auto pack_alignment = std::uint64_t{4096u};

struct pack_header {
  std::uint32_t magic{0u};
  std::uint32_t version{0u};
  std::uint64_t entry_count{0u};
  std::uint64_t table_offset{0u};
  std::uint64_t table_size{0u};
}; // struct pack_header

auto pack_hash(std::string_view data) -> std::uint64_t {
  return utility::fnv1a_hash<char, std::uint64_t>{}(data);
}

template<typename Type>
auto append_value(std::string& buffer, const Type& value) -> void {
  buffer.append(reinterpret_cast<const char*>(&value), sizeof(Type));
}

template<typename Type>
auto take_value(std::string_view& buffer) -> Type {
  if (buffer.size() < sizeof(Type)) {
    throw std::runtime_error{"truncated table of contents"};
  }

  auto value = Type{};
  std::memcpy(&value, buffer.data(), sizeof(Type));
  buffer.remove_prefix(sizeof(Type));

  return value;
}

pack_writer::pack_writer(const std::filesystem::path& path)
: _stream{path, std::ios::binary | std::ios::trunc},
  _path{path} {
  if (!_stream) {
    throw std::runtime_error{fmt::format("Could not create pack '{}'", path.generic_string())};
  }

  // Patched by finish() once the table's place is known.
  const auto header = pack_header{};
  _stream.write(reinterpret_cast<const char*>(&header), sizeof(header));
  _offset = sizeof(header);
}

auto pack_writer::add(std::string key, std::string_view data) -> void {
  const auto padding = (pack_alignment - _offset % pack_alignment) % pack_alignment;
  static constexpr auto zeros = std::array<char, pack_alignment>{};
  _stream.write(zeros.data(), static_cast<std::streamsize>(padding));
  _offset += padding;

  const auto compressed = utility::zstd_compressor::compress(std::span<const char>{data.data(), data.size()});
  const auto is_compressed = compressed.size() < data.size();
  const auto stored = is_compressed ? std::string_view{compressed.data(), compressed.size()} : data;

  _stream.write(stored.data(), static_cast<std::streamsize>(stored.size()));

  if (!_stream) {
    throw std::runtime_error{fmt::format("Could not write '{}' to pack '{}'", key, _path.generic_string())};
  }

  _entries.emplace_back(std::move(key), pack_entry{.offset = _offset, .stored_size = stored.size(), .size = data.size(), .hash = pack_hash(data)});
  _offset += stored.size();
}

auto pack_writer::finish() -> void {
  auto table = std::string{};

  for (const auto& [key, entry] : _entries) {
    append_value(table, static_cast<std::uint32_t>(key.size()));
    table.append(key);
    append_value(table, entry.offset);
    append_value(table, entry.stored_size);
    append_value(table, entry.size);
    append_value(table, entry.hash);
  }

  const auto header = pack_header{.magic = pack_magic, .version = pack_version, .entry_count = _entries.size(), .table_offset = _offset, .table_size = table.size()};

  _stream.write(table.data(), static_cast<std::streamsize>(table.size()));
  _stream.seekp(0);
  _stream.write(reinterpret_cast<const char*>(&header), sizeof(header));
  _stream.close();

  if (!_stream) {
    throw std::runtime_error{fmt::format("Could not finish pack '{}'", _path.generic_string())};
  }
}

pack_reader::pack_reader(const std::filesystem::path& path)
: _path{path},
  _stream{path, std::ios::binary} {
  if (!_stream) {
    throw std::runtime_error{fmt::format("Could not open pack '{}'", path.generic_string())};
  }

  auto header = pack_header{};
  _stream.read(reinterpret_cast<char*>(&header), sizeof(header));

  if (!_stream || header.magic != pack_magic || header.version != pack_version) {
    throw std::runtime_error{fmt::format("'{}' is not a version {} pack", path.generic_string(), pack_version)};
  }

  auto table = std::string(header.table_size, '\0');
  _stream.seekg(static_cast<std::streamoff>(header.table_offset));
  _stream.read(table.data(), static_cast<std::streamsize>(table.size()));

  if (!_stream) {
    throw std::runtime_error{fmt::format("Could not read the table of contents of pack '{}'", path.generic_string())};
  }

  auto remaining = std::string_view{table};

  _entries.reserve(header.entry_count);

  try {
    for (auto index = std::uint64_t{0u}; index < header.entry_count; ++index) {
      const auto key_size = take_value<std::uint32_t>(remaining);

      if (remaining.size() < key_size) {
        throw std::runtime_error{"truncated table of contents"};
      }

      auto key = std::string{remaining.substr(0u, key_size)};
      remaining.remove_prefix(key_size);

      auto entry = pack_entry{};
      entry.offset = take_value<std::uint64_t>(remaining);
      entry.stored_size = take_value<std::uint64_t>(remaining);
      entry.size = take_value<std::uint64_t>(remaining);
      entry.hash = take_value<std::uint64_t>(remaining);

      _entries.emplace(std::move(key), entry);
    }
  } catch (const std::runtime_error& error) {
    throw std::runtime_error{fmt::format("Pack '{}': {}", path.generic_string(), error.what())};
  }
}

auto pack_reader::find(std::string_view key) const -> std::optional<pack_entry> {
  if (const auto entry = _entries.find(std::string{key}); entry != _entries.end()) {
    return entry->second;
  }

  return std::nullopt;
}

auto pack_reader::read(const pack_entry& entry) const -> std::string {
  auto stored = std::string(entry.stored_size, '\0');

  {
    auto lock = std::scoped_lock{_mutex};

    _stream.clear();
    _stream.seekg(static_cast<std::streamoff>(entry.offset));
    _stream.read(stored.data(), static_cast<std::streamsize>(stored.size()));

    if (!_stream) {
      throw std::runtime_error{fmt::format("Could not read {} bytes at {} from pack '{}'", entry.stored_size, entry.offset, _path.generic_string())};
    }
  }

  auto data = std::string{};

  if (entry.stored_size == entry.size) {
    data = std::move(stored);
  } else {
    data.resize(entry.size);
    utility::zstd_compressor::decompress(std::span<const char>{stored.data(), stored.size()}, std::span<char>{data.data(), data.size()});
  }

  if (pack_hash(data) != entry.hash) {
    throw std::runtime_error{fmt::format("Corrupt entry at {} in pack '{}'", entry.offset, _path.generic_string())};
  }

  return data;
}

} // namespace sbx::filesystem
