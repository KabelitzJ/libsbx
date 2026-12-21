// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

#include <gtest/gtest.h>

#include <libsbx/assets/asset_cooker.hpp>
#include <libsbx/assets/import_settings.hpp>

using namespace sbx::assets;

static auto touch(const std::filesystem::path& path, const std::string& content = "x") -> void {
  std::filesystem::create_directories(path.parent_path());
  auto out = std::ofstream{path, std::ios::binary};
  out << content;
}

TEST(authored_lod_test, a_file_named_lod1_or_higher_is_a_lod_source_by_default) {
  const auto options = mesh_import_options{};

  EXPECT_TRUE(asset_cooker::is_lod_source("Birch_A_LOD1.glb", options));
  EXPECT_TRUE(asset_cooker::is_lod_source("Birch_A_LOD2.glb", options));
  EXPECT_TRUE(asset_cooker::is_lod_source("trees/Birch_A_lod3.glb", options));

  EXPECT_FALSE(asset_cooker::is_lod_source("Birch_A_LOD0.glb", options));
  EXPECT_FALSE(asset_cooker::is_lod_source("Birch_A.glb", options));
  EXPECT_FALSE(asset_cooker::is_lod_source("Birch_A_LODX.glb", options));
}

TEST(authored_lod_test, the_role_overrides_the_file_name) {
  auto as_mesh = mesh_import_options{};
  as_mesh.role = model_role::mesh;

  auto as_source = mesh_import_options{};
  as_source.role = model_role::lod_source;

  EXPECT_FALSE(asset_cooker::is_lod_source("Birch_A_LOD1.glb", as_mesh));
  EXPECT_TRUE(asset_cooker::is_lod_source("Birch_A.glb", as_source));
}

TEST(authored_lod_test, finds_levels_by_name_until_one_is_missing) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_authored_lod_test";
  std::filesystem::remove_all(directory);

  touch(directory / "Oak_LOD0.glb");
  touch(directory / "Oak_LOD1.glb");
  touch(directory / "Oak_LOD2.glb");
  touch(directory / "Oak_LOD4.glb");

  const auto found = asset_cooker::find_authored_lods(directory / "Oak_LOD0.glb");

  ASSERT_EQ(found.size(), 2u);
  EXPECT_EQ(found[0], "Oak_LOD1.glb");
  EXPECT_EQ(found[1], "Oak_LOD2.glb");

  // A model without the _LOD0 suffix finds the same levels.
  touch(directory / "Pine.glb");
  touch(directory / "Pine_LOD1.glb");

  const auto pine = asset_cooker::find_authored_lods(directory / "Pine.glb");

  ASSERT_EQ(pine.size(), 1u);
  EXPECT_EQ(pine[0], "Pine_LOD1.glb");

  EXPECT_TRUE(asset_cooker::find_authored_lods(directory / "Missing.glb").empty());
}

TEST(authored_lod_test, authored_levels_round_trip_through_the_meta_file) {
  auto options = mesh_import_options{};
  options.lods = lod_mode::manual;
  options.authored_lods = {authored_lod{"Oak_LOD1.glb", 0.0f}, authored_lod{"Oak_LOD2.glb", 0.05f}};

  const auto decoded = decode_import_settings(asset_type::mesh, encode_import_settings(options));
  const auto* mesh = std::get_if<mesh_import_options>(&decoded);

  ASSERT_NE(mesh, nullptr);
  EXPECT_EQ(mesh->lods, lod_mode::manual);
  ASSERT_EQ(mesh->authored_lods.size(), 2u);
  EXPECT_EQ(mesh->authored_lods[1].file, "Oak_LOD2.glb");
  EXPECT_FLOAT_EQ(mesh->authored_lods[1].error, 0.05f);
}

TEST(authored_lod_test, default_settings_write_nothing_new) {
  const auto encoded = encode_import_settings(mesh_import_options{});

  EXPECT_FALSE(encoded["lods"]);
  EXPECT_FALSE(encoded["authored_lods"]);
}

TEST(authored_lod_test, editing_a_level_file_changes_the_hash_of_the_model) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_authored_lod_hash_test";
  std::filesystem::remove_all(directory);

  const auto model = directory / "Oak_LOD0.glb";
  touch(model);
  touch(directory / "Oak_LOD1.glb", "one");

  auto options = mesh_import_options{};
  options.lods = lod_mode::manual;
  options.authored_lods = {authored_lod{"Oak_LOD1.glb", 0.0f}};

  const auto before = import_settings_hash(import_settings{options}, model);
  EXPECT_EQ(before, import_settings_hash(import_settings{options}, model));

  touch(directory / "Oak_LOD1.glb", "a longer file");

  EXPECT_NE(before, import_settings_hash(import_settings{options}, model));

  // Without authored levels the hash is the one from before, so existing assets are not recooked.
  const auto automatic = import_settings{mesh_import_options{}};
  EXPECT_EQ(import_settings_hash(automatic), import_settings_hash(automatic, model));
}
