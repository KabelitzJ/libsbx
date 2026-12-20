// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include <libsbx/assets/asset_cooker.hpp>

using namespace sbx::assets;

// Two wheels sharing one mesh under an empty body, plus an empty socket beside it. 36 zero bytes of position data.
static auto write_model(const std::filesystem::path& path, const std::string& extra_node, const std::string& animations = "") -> void {
  auto out = std::ofstream{path};

  out << R"({
    "asset": {"version": "2.0"},
    "scene": 0,
    "scenes": [{"nodes": [0, 3]}],
    "nodes": [
      {"name": "Body", "children": [1, 2], "translation": [0, 1, 0]},
      {"name": "WheelL", "mesh": 0, "translation": [1, 0, 0]},
      {"name": "WheelR", "mesh": 0, "translation": [-1, 0, 0]},
      {"name": "Socket"})" << extra_node << R"(
    ],
    "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
    "accessors": [
      {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [0, 0, 0]},
      {"bufferView": 0, "componentType": 5126, "count": 2, "type": "SCALAR"},
      {"bufferView": 0, "componentType": 5126, "count": 2, "type": "VEC4"}
    ],
    "bufferViews": [{"buffer": 0, "byteLength": 36}],
    "buffers": [{"byteLength": 36, "uri": "data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"}]
    )" << animations << R"(
  })";
}

TEST(model_hierarchy_test, keeps_nodes_empties_and_shares_one_part_per_gltf_mesh) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_model_hierarchy_test";
  std::filesystem::create_directories(directory);

  const auto source = directory / "truck.gltf";
  write_model(source, "");

  const auto id = sbx::math::uuid::from_value(42u);

  auto options = mesh_import_options{};
  options.scale_factor = 2.0f;

  const auto hierarchy = asset_cooker::describe_model_hierarchy(source, id, options);

  ASSERT_TRUE(hierarchy.has_value());
  ASSERT_EQ(hierarchy->nodes.size(), 4u);

  EXPECT_EQ(hierarchy->nodes[0].name, "Body");
  EXPECT_EQ(hierarchy->nodes[0].parent, -1);
  EXPECT_EQ(hierarchy->nodes[1].parent, 0);
  EXPECT_EQ(hierarchy->nodes[2].parent, 0);
  EXPECT_EQ(hierarchy->nodes[3].name, "Socket");
  EXPECT_EQ(hierarchy->nodes[3].parent, -1);

  // Empties stay nodes without a mesh; both wheels draw the same part.
  EXPECT_EQ(hierarchy->nodes[0].mesh, sbx::math::uuid::nil());
  EXPECT_EQ(hierarchy->nodes[3].mesh, sbx::math::uuid::nil());
  EXPECT_NE(hierarchy->nodes[1].mesh, sbx::math::uuid::nil());
  EXPECT_EQ(hierarchy->nodes[1].mesh, hierarchy->nodes[2].mesh);
  EXPECT_EQ(hierarchy->nodes[1].mesh, asset_cooker::derive_part_mesh_uuid(id, 0u));

  // The glTF mesh is unnamed, so the first node that draws it names the part, for both wheels.
  EXPECT_EQ(hierarchy->nodes[1].mesh_name, "WheelL");
  EXPECT_EQ(hierarchy->nodes[2].mesh_name, "WheelL");
  EXPECT_TRUE(hierarchy->nodes[0].mesh_name.empty());

  // Translations take the import scale, so the nodes still line up with the scaled part vertices.
  EXPECT_FLOAT_EQ(hierarchy->nodes[1].translation.x(), 2.0f);
  EXPECT_FLOAT_EQ(hierarchy->nodes[2].translation.x(), -2.0f);
  EXPECT_FLOAT_EQ(hierarchy->nodes[0].translation.y(), 2.0f);
}

TEST(model_hierarchy_test, flatten_and_primitive_selection_import_as_one_mesh) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_model_hierarchy_test";
  std::filesystem::create_directories(directory);

  const auto source = directory / "truck_flat.gltf";
  write_model(source, "");

  const auto id = sbx::math::uuid::from_value(42u);

  auto flattened = mesh_import_options{};
  flattened.flatten = true;

  EXPECT_FALSE(asset_cooker::describe_model_hierarchy(source, id, flattened).has_value());

  auto selected = mesh_import_options{};
  selected.included_primitives = {0u};

  EXPECT_FALSE(asset_cooker::describe_model_hierarchy(source, id, selected).has_value());
}

TEST(model_hierarchy_test, part_and_group_uuids_are_distinct_and_stable) {
  const auto id = sbx::math::uuid::from_value(42u);

  EXPECT_EQ(asset_cooker::derive_part_mesh_uuid(id, 3u), asset_cooker::derive_part_mesh_uuid(id, 3u));
  EXPECT_NE(asset_cooker::derive_part_mesh_uuid(id, 3u), asset_cooker::derive_part_mesh_uuid(id, 4u));
  EXPECT_NE(asset_cooker::derive_part_mesh_uuid(id, 0u), asset_cooker::derive_model_parts_uuid(id));
  EXPECT_NE(asset_cooker::derive_part_mesh_uuid(id, 0u), asset_cooker::derive_material_uuid(id, 0u));
}

// Node 1 is WheelL. Only the first animation turns a node by a supported sampler: one drives morph target weights, one uses a cubic spline.
TEST(model_hierarchy_test, lists_the_animations_that_drive_nodes) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_model_hierarchy_test";
  std::filesystem::create_directories(directory);

  const auto source = directory / "animated_truck.gltf";

  write_model(source, "", R"(, "animations": [
    {"name": "Spin", "samplers": [{"input": 1, "output": 2}], "channels": [{"sampler": 0, "target": {"node": 1, "path": "rotation"}}]},
    {"name": "Morph", "samplers": [{"input": 1, "output": 2}], "channels": [{"sampler": 0, "target": {"node": 1, "path": "weights"}}]},
    {"name": "Cubic", "samplers": [{"input": 1, "output": 2, "interpolation": "CUBICSPLINE"}], "channels": [{"sampler": 0, "target": {"node": 1, "path": "rotation"}}]}
  ])");

  const auto id = sbx::math::uuid::from_value(42u);

  const auto hierarchy = asset_cooker::describe_model_hierarchy(source, id, mesh_import_options{});

  ASSERT_TRUE(hierarchy.has_value());
  ASSERT_EQ(hierarchy->clips.size(), 1u);

  EXPECT_EQ(hierarchy->clips[0].name, "Spin");
  EXPECT_EQ(hierarchy->clips[0].id, asset_cooker::derive_animation_clip_uuid(id, 0u));

  // A selection of animations that leaves Spin out leaves the model without clips.
  auto options = mesh_import_options{};
  options.included_animations = {1u};

  const auto filtered = asset_cooker::describe_model_hierarchy(source, id, options);

  ASSERT_TRUE(filtered.has_value());
  EXPECT_TRUE(filtered->clips.empty());
}

// Two joints under a root and a clip turning one of them, with no mesh node at all.
static auto write_skeleton_only_model(const std::filesystem::path& path) -> void {
  auto out = std::ofstream{path};

  out << R"({
    "asset": {"version": "2.0"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": [{"name": "Root", "children": [1]}, {"name": "Hips"}],
    "skins": [{"joints": [0, 1]}],
    "animations": [{"name": "Idle", "samplers": [{"input": 0, "output": 1}], "channels": [{"sampler": 0, "target": {"node": 1, "path": "rotation"}}]}],
    "accessors": [
      {"bufferView": 0, "componentType": 5126, "count": 2, "type": "SCALAR"},
      {"bufferView": 0, "componentType": 5126, "count": 2, "type": "VEC4"}
    ],
    "bufferViews": [{"buffer": 0, "byteLength": 36}],
    "buffers": [{"byteLength": 36, "uri": "data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"}]
  })";
}

TEST(model_hierarchy_test, a_file_with_a_skin_and_clips_but_nothing_to_draw_is_an_animation_library) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_model_hierarchy_test";
  std::filesystem::create_directories(directory);

  const auto library = directory / "soldier_clips.gltf";
  write_skeleton_only_model(library);

  const auto truck = directory / "plain_truck.gltf";
  write_model(truck, "");

  EXPECT_TRUE(asset_cooker::is_animation_library(library, mesh_import_options{}));
  EXPECT_FALSE(asset_cooker::is_animation_library(truck, mesh_import_options{}));

  // The role overrides what the file looks like.
  auto as_mesh = mesh_import_options{};
  as_mesh.role = model_role::mesh;

  auto as_library = mesh_import_options{};
  as_library.role = model_role::animation_library;

  EXPECT_FALSE(asset_cooker::is_animation_library(library, as_mesh));
  EXPECT_TRUE(asset_cooker::is_animation_library(truck, as_library));
}
