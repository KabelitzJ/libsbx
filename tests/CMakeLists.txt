project(libsbx_tests VERSION 0.1.0 LANGUAGES CXX)

message(STATUS "Configuring ${PROJECT_NAME}...")

add_executable(${PROJECT_NAME})

target_sources(
  ${PROJECT_NAME}
  PRIVATE
    "${PROJECT_SOURCE_DIR}/math/vector_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/vector3_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/matrix4x4_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/quaternion_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/angle_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/volume_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/ray_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/random_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/matrix3x3_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/matrix_cast_test.cpp"
    "${PROJECT_SOURCE_DIR}/math/plane_test.cpp"

    "${PROJECT_SOURCE_DIR}/containers/static_vector_test.cpp"
    "${PROJECT_SOURCE_DIR}/containers/ring_buffer_test.cpp"
    "${PROJECT_SOURCE_DIR}/containers/compressed_pair_test.cpp"
    "${PROJECT_SOURCE_DIR}/containers/dense_map_test.cpp"
    "${PROJECT_SOURCE_DIR}/containers/stable_vector_test.cpp"

    "${PROJECT_SOURCE_DIR}/ecs/entity_test.cpp"
    "${PROJECT_SOURCE_DIR}/ecs/registry_test.cpp"

    "${PROJECT_SOURCE_DIR}/assets/audio_cooker_test.cpp"
    "${PROJECT_SOURCE_DIR}/assets/model_hierarchy_test.cpp"
    "${PROJECT_SOURCE_DIR}/assets/shader_graph_properties_test.cpp"
    "${PROJECT_SOURCE_DIR}/assets/shader_property_test.cpp"
    "${PROJECT_SOURCE_DIR}/assets/texture_cooker_test.cpp"
    "${PROJECT_SOURCE_DIR}/assets/authored_lod_test.cpp"
    "${PROJECT_SOURCE_DIR}/assets/impostor_hull_test.cpp"

    "${PROJECT_SOURCE_DIR}/async/worker_pool_test.cpp"

    "${PROJECT_SOURCE_DIR}/canvas/radial_fill_test.cpp"
    "${PROJECT_SOURCE_DIR}/canvas/slice_quads_test.cpp"
    "${PROJECT_SOURCE_DIR}/canvas/text_editing_test.cpp"

    "${PROJECT_SOURCE_DIR}/core/game_data_directory_test.cpp"
    "${PROJECT_SOURCE_DIR}/filesystem/pack_test.cpp"
    "${PROJECT_SOURCE_DIR}/input/input_map_test.cpp"
    "${PROJECT_SOURCE_DIR}/core/project_scene_list_test.cpp"

    "${PROJECT_SOURCE_DIR}/graphics/sample_count_test.cpp"

    "${PROJECT_SOURCE_DIR}/physics/broadphase_contributor_test.cpp"
    "${PROJECT_SOURCE_DIR}/physics/crowd_test.cpp"
    "${PROJECT_SOURCE_DIR}/physics/nav_query_test.cpp"
    "${PROJECT_SOURCE_DIR}/physics/physics_queries_test.cpp"

    "${PROJECT_SOURCE_DIR}/scenes/prefab_prototype_test.cpp"
    "${PROJECT_SOURCE_DIR}/scenes/scene_serializer_test.cpp"
    "${PROJECT_SOURCE_DIR}/scenes/instance_populate_test.cpp"
    "${PROJECT_SOURCE_DIR}/scenes/instanced_mesh_renderer_test.cpp"
    "${PROJECT_SOURCE_DIR}/scenes/scene_destroy_test.cpp"
    "${PROJECT_SOURCE_DIR}/scenes/world_transform_test.cpp"

    "${PROJECT_SOURCE_DIR}/terrain/terrain_chunking_test.cpp"

    "${PROJECT_SOURCE_DIR}/utility/fast_mod_test.cpp"
    "${PROJECT_SOURCE_DIR}/utility/crc32_test.cpp"
    "${PROJECT_SOURCE_DIR}/utility/hashed_string_test.cpp"
    "${PROJECT_SOURCE_DIR}/utility/static_string_test.cpp"
    "${PROJECT_SOURCE_DIR}/utility/compression_test.cpp"
    "${PROJECT_SOURCE_DIR}/utility/base64_test.cpp"

    "${PROJECT_SOURCE_DIR}/scripting/internal_call_test.cpp"

    "${PROJECT_SOURCE_DIR}/units/quantity_test.cpp"
    "${PROJECT_SOURCE_DIR}/units/length_test.cpp"
    "${PROJECT_SOURCE_DIR}/units/time_test.cpp"
    "${PROJECT_SOURCE_DIR}/units/velocity_test.cpp"
)

target_link_libraries(
  ${PROJECT_NAME}
  PRIVATE
    libsbx::libsbx
    GTest::gtest_main
)

sbx_target_set_compiler_warnings(${PROJECT_NAME})

include(GoogleTest)
gtest_discover_tests(${PROJECT_NAME})
