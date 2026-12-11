// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include <libsbx/filesystem/pack.hpp>
#include <libsbx/filesystem/packed_files.hpp>

using namespace sbx::filesystem;

TEST(pack_test, files_round_trip_compressed_or_stored_and_unknown_keys_miss) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_pack_test";
  std::filesystem::create_directories(directory);

  const auto path = directory / "content_000.sbxpak";

  const auto compressible = std::string(100000u, 'a');
  const auto tiny = std::string{"x"};
  const auto empty = std::string{};

  {
    auto writer = pack_writer{path};
    writer.add("content/a.scene", compressible);
    writer.add("content/b.meta", tiny);
    writer.add("content/c.txt", empty);
    writer.finish();
  }

  {
    const auto reader = pack_reader{path};

    ASSERT_EQ(reader.entries().size(), 3u);

    const auto a = reader.find("content/a.scene");
    ASSERT_TRUE(a.has_value());
    EXPECT_LT(a->stored_size, a->size);
    EXPECT_EQ(a->offset % 4096u, 0u);
    EXPECT_EQ(reader.read(*a), compressible);

    const auto b = reader.find("content/b.meta");
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b->stored_size, b->size);
    EXPECT_EQ(reader.read(*b), tiny);

    const auto c = reader.find("content/c.txt");
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(reader.read(*c), empty);

    EXPECT_FALSE(reader.find("content/missing").has_value());
  }

  std::filesystem::remove_all(directory);
}

TEST(pack_test, a_corrupt_entry_fails_its_hash_check) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_pack_corrupt_test";
  std::filesystem::create_directories(directory);

  const auto path = directory / "engine.sbxpak";

  {
    auto writer = pack_writer{path};
    writer.add("engine/manifest.txt", "x");
    writer.finish();
  }

  const auto entry = pack_reader{path}.find("engine/manifest.txt");
  ASSERT_TRUE(entry.has_value());

  {
    auto file = std::fstream{path, std::ios::in | std::ios::out | std::ios::binary};
    file.seekp(static_cast<std::streamoff>(entry->offset));
    file.put('y');
  }

  EXPECT_THROW(static_cast<void>(pack_reader{path}.read(*entry)), std::runtime_error);

  std::filesystem::remove_all(directory);
}

TEST(pack_test, input_file_reads_loose_files_outside_a_packaged_game) {
  const auto path = std::filesystem::temp_directory_path() / "libsbx_input_file_test.txt";

  {
    auto out = std::ofstream{path, std::ios::binary};
    out << "hello";
  }

  {
    auto in = input_file{path};
    ASSERT_TRUE(in);

    auto text = std::string{};
    in >> text;
    EXPECT_EQ(text, "hello");

    auto moved = std::move(in);
    EXPECT_TRUE(moved);
  }

  EXPECT_FALSE(input_file{path.parent_path() / "libsbx_input_file_missing.txt"});

  std::filesystem::remove(path);
}
