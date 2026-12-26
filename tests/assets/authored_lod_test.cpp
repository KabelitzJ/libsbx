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

TEST(authored_lod_test, distances_are_saved_and_never_recook) {
  auto options = mesh_import_options{};
  options.lod_distances = {40.0f, 0.0f, 90.0f};

  const auto decoded = decode_import_settings(asset_type::mesh, encode_import_settings(import_settings{options}), "Oak.glb");

  EXPECT_EQ(std::get<mesh_import_options>(decoded).lod_distances, options.lod_distances);
  EXPECT_EQ(import_settings_hash(import_settings{options}), import_settings_hash(import_settings{mesh_import_options{}}));
}

// A tree with two coarser levels in the wrong order, a stump without levels, and a mesh that is named like a level but has no full detail mesh.
static auto write_model_with_levels(const std::filesystem::path& path) -> void {
  touch(path, R"({
    "asset": {"version": "2.0"},
    "scene": 0,
    "scenes": [{"nodes": [0, 5]}],
    "nodes": [
      {"name": "Tree", "children": [1, 2, 3, 4]},
      {"name": "Tree_LOD2", "mesh": 2},
      {"name": "Tree_LOD0", "mesh": 0},
      {"name": "Tree_LOD1", "mesh": 1},
      {"name": "Stump", "mesh": 3},
      {"name": "Rock_LOD1", "mesh": 4}
    ],
    "meshes": [
      {"name": "Tree_LOD0", "primitives": [{"attributes": {"POSITION": 0}}]},
      {"name": "Tree_LOD1", "primitives": [{"attributes": {"POSITION": 0}}]},
      {"name": "Tree_LOD2", "primitives": [{"attributes": {"POSITION": 0}}]},
      {"name": "Stump", "primitives": [{"attributes": {"POSITION": 0}}]},
      {"name": "Rock_LOD1", "primitives": [{"attributes": {"POSITION": 0}}]}
    ],
    "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [0, 0, 0]}],
    "bufferViews": [{"buffer": 0, "byteLength": 36}],
    "buffers": [{"byteLength": 36, "uri": "data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"}]
  })");
}

TEST(authored_lod_test, levels_in_the_same_file_are_not_meshes_of_their_own) {
  const auto source = std::filesystem::temp_directory_path() / "libsbx_embedded_lod_test" / "Tree.gltf";
  write_model_with_levels(source);

  const auto summary = asset_cooker::inspect_mesh_source(source);

  ASSERT_TRUE(summary.has_value());
  ASSERT_EQ(summary->primitives.size(), 3u);
  EXPECT_EQ(summary->primitives[0].mesh_name, "Tree_LOD0");
  EXPECT_EQ(summary->primitives[1].mesh_name, "Stump");
  EXPECT_EQ(summary->primitives[2].mesh_name, "Rock_LOD1");
}

TEST(authored_lod_test, levels_in_the_same_file_leave_no_nodes_in_the_hierarchy) {
  const auto source = std::filesystem::temp_directory_path() / "libsbx_embedded_lod_test" / "Tree.gltf";
  write_model_with_levels(source);

  const auto id = sbx::math::uuid::from_value(42u);
  const auto hierarchy = asset_cooker::describe_model_hierarchy(source, id, mesh_import_options{});

  ASSERT_TRUE(hierarchy.has_value());
  ASSERT_EQ(hierarchy->nodes.size(), 4u);
  EXPECT_EQ(hierarchy->nodes[0].name, "Tree");
  EXPECT_EQ(hierarchy->nodes[1].name, "Tree_LOD0");
  EXPECT_EQ(hierarchy->nodes[1].mesh, asset_cooker::derive_part_mesh_uuid(id, 0u));
  EXPECT_EQ(hierarchy->nodes[2].name, "Stump");
  EXPECT_EQ(hierarchy->nodes[3].name, "Rock_LOD1");
}
