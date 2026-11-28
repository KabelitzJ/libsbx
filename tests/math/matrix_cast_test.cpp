// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <array>

#include <gtest/gtest.h>

#include <libsbx/math/matrix_cast.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/angle.hpp>

#include "math_test_helpers.hpp"

using namespace sbx::math;
using namespace sbx::math::testing;

TEST(matrix_cast_test, quaternion_to_matrix4x4_rotates_like_the_quaternion) {
  const auto rotation = quaternion{vector3{1.0f, -2.0f, 0.5f}, angle{degree{110.0f}}};
  const auto matrix = matrix_cast<matrix4x4>(rotation);
  const auto point = vector3{0.3f, 1.5f, -2.0f};

  const auto by_matrix = matrix * vector4{point, 0.0f};

  expect_vector3_near(vector3{by_matrix.x(), by_matrix.y(), by_matrix.z()}, rotation * point);
  EXPECT_FLOAT_EQ(matrix[3][3], 1.0f);
}

TEST(matrix_cast_test, quaternion_survives_a_round_trip_through_a_matrix) {
  const auto rotations = std::array{
    quaternion::identity,
    quaternion{vector3::up, angle{degree{179.0f}}},
    quaternion{vector3::right, angle{degree{-90.0f}}},
    quaternion{vector3{1.0f, 1.0f, 1.0f}, angle{degree{240.0f}}},
    quaternion{vector3{0.2f, -0.7f, 0.1f}, angle{degree{33.0f}}}
  };

  for (const auto& rotation : rotations) {
    expect_same_rotation(quaternion{matrix_cast<matrix4x4>(rotation)}, rotation);
    expect_same_rotation(quaternion{matrix_cast<matrix3x3>(rotation)}, rotation);
  }
}

TEST(matrix_cast_test, quaternion_from_a_scaled_rotation_matrix_is_unit_length) {
  const auto rotation = quaternion{vector3{0.0f, 1.0f, 1.0f}, angle{degree{50.0f}}};

  auto matrix = matrix_cast<matrix3x3>(rotation);
  matrix[0] = matrix[0] * 2.0f;
  matrix[1] = matrix[1] * 2.0f;
  matrix[2] = matrix[2] * 2.0f;

  const auto from_scaled = quaternion{matrix};

  EXPECT_NEAR(from_scaled.length(), 1.0f, 1e-5f);
}

TEST(matrix_cast_test, decompose_inverts_compose) {
  const auto position = vector3{3.0f, -2.0f, 7.5f};
  const auto rotation = quaternion{vector3{0.3f, 1.0f, -0.2f}, angle{degree{65.0f}}};
  const auto scale = vector3{2.0f, 0.5f, 1.25f};

  const auto parts = decompose(compose(position, rotation, scale));

  expect_vector3_near(parts.position, position);
  expect_same_rotation(parts.rotation, rotation);
  expect_vector3_near(parts.scale, scale);
}

TEST(matrix_cast_test, decompose_of_a_mirrored_matrix_recomposes_to_the_same_matrix) {
  const auto mirrored_scales = std::array{
    vector3{-1.0f, 1.0f, 1.0f},
    vector3{2.0f, -3.0f, 0.5f},
    vector3{1.0f, 1.0f, -4.0f},
    vector3{-1.0f, -1.0f, -1.0f}
  };

  const auto rotation = quaternion{vector3{1.0f, 0.5f, -0.25f}, angle{degree{80.0f}}};
  const auto position = vector3{-1.0f, 4.0f, 2.0f};

  for (const auto& scale : mirrored_scales) {
    const auto matrix = compose(position, rotation, scale);

    const auto parts = decompose(matrix);

    EXPECT_NEAR(parts.rotation.length(), 1.0f, 1e-5f);
    expect_matrix4x4_near(compose(parts.position, parts.rotation, parts.scale), matrix);
  }
}

TEST(matrix_cast_test, decompose_of_a_mirrored_matrix_negates_every_scale_axis_like_godot) {
  const auto parts = decompose(compose(vector3::zero, quaternion::identity, vector3{-2.0f, 1.0f, 1.0f}));

  expect_vector3_near(parts.scale, vector3{-2.0f, -1.0f, -1.0f});
}

TEST(matrix_cast_test, decompose_with_a_zero_scale_axis_keeps_a_valid_rotation) {
  const auto parts = decompose(compose(vector3::zero, quaternion{vector3::up, angle{degree{30.0f}}}, vector3{1.0f, 0.0f, 1.0f}));

  expect_finite(parts.rotation);
  EXPECT_NEAR(parts.rotation.length(), 1.0f, 1e-5f);
  EXPECT_NEAR(parts.scale.y(), 0.0f, 1e-6f);
}
