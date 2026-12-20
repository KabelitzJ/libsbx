// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include <libsbx/assets/asset_cooker.hpp>

using namespace sbx::assets;

// A 5x3 PPM, which stb_image reads without needing an image writer.
static auto write_texture(const std::filesystem::path& path) -> void {
  auto out = std::ofstream{path, std::ios::binary};

  out << "P6\n5 3\n255\n";

  for (auto texel = 0; texel < 15; ++texel) {
    out << static_cast<char>(texel * 16) << static_cast<char>(128) << static_cast<char>(255 - texel * 16);
  }
}

static auto cook(const std::string& name, const texture_import_settings& settings) -> pixel_data {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_texture_cooker_test";
  std::filesystem::create_directories(directory);

  const auto source = directory / (name + ".ppm");
  write_texture(source);

  auto did_cook = false;
  const auto data = asset_cooker::resolve_texture(source, directory / (name + ".sbxtex"), settings, true, did_cook);

  EXPECT_TRUE(did_cook);
  EXPECT_TRUE(data.has_value());

  return data.value_or(pixel_data{});
}

TEST(texture_cooker_test, level_layout_packs_whole_blocks_down_to_one_texel) {
  const auto levels = texture_level_layout(texture_codec::bc7, 5u, 3u, 3u);

  ASSERT_EQ(levels.size(), 3u);
  EXPECT_EQ(levels[0].size, 32u); // 2x1 blocks
  EXPECT_EQ(levels[1].offset, 32u);
  EXPECT_EQ(levels[1].width, 2u);
  EXPECT_EQ(levels[1].size, 16u);
  EXPECT_EQ(levels[2].width, 1u);
  EXPECT_EQ(levels[2].height, 1u);
  EXPECT_EQ(levels[2].offset + levels[2].size, 64u);

  EXPECT_EQ(texture_level_layout(texture_codec::bc1, 8u, 8u, 1u)[0].size, 32u);
  EXPECT_EQ(texture_level_layout(texture_codec::rgba8, 5u, 3u, 1u)[0].size, 60u);
}

TEST(texture_cooker_test, color_textures_cook_to_bc7_with_a_full_mip_chain) {
  const auto data = cook("color", texture_import_settings{});

  EXPECT_EQ(data.codec, texture_codec::bc7);
  EXPECT_EQ(data.width, 5u);
  EXPECT_EQ(data.height, 3u);
  EXPECT_EQ(data.level_count, 3u);
  EXPECT_EQ(data.pixels.size(), 64u);
}

TEST(texture_cooker_test, normal_maps_cook_to_bc5) {
  auto settings = texture_import_settings{};
  settings.type = texture_type::normal_map;

  const auto data = cook("normal", settings);

  EXPECT_EQ(data.codec, texture_codec::bc5);
  EXPECT_EQ(data.pixels.size(), 64u);
}

TEST(texture_cooker_test, bc1_takes_half_the_space_and_no_mips_keeps_one_level) {
  auto settings = texture_import_settings{};
  settings.compression = texture_compression::bc1;

  EXPECT_EQ(cook("bc1", settings).pixels.size(), 32u);

  settings.generate_mipmaps = false;

  const auto single = cook("bc1_single", settings);

  EXPECT_EQ(single.level_count, 1u);
  EXPECT_EQ(single.pixels.size(), 16u);
}

TEST(texture_cooker_test, uncompressed_textures_keep_rgba8_and_one_level) {
  auto settings = texture_import_settings{};
  settings.compression = texture_compression::none;

  const auto data = cook("none", settings);

  EXPECT_EQ(data.codec, texture_codec::rgba8);
  EXPECT_EQ(data.level_count, 1u);
  EXPECT_EQ(data.pixels.size(), 60u);
}

TEST(texture_cooker_test, the_file_name_suffix_picks_the_default_type) {
  EXPECT_EQ(default_texture_type("Hull_Normal.png"), texture_type::normal_map);
  EXPECT_EQ(default_texture_type("Hull_ORM.png"), texture_type::data);
  EXPECT_EQ(default_texture_type("Hull_BaseColor.png"), texture_type::color);
  EXPECT_EQ(default_texture_type("Normal.png"), texture_type::normal_map);
}
