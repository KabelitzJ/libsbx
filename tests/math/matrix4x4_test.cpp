// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <array>
#include <cstddef>
#include <type_traits>

#include <gtest/gtest.h>

#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/angle.hpp>

#include "math_test_helpers.hpp"

using namespace sbx::math;
using namespace sbx::math::testing;

TEST(matrix4x4_test, identity_leaves_a_point_unchanged) {
  const auto point = vector4{1.0f, 2.0f, 3.0f, 1.0f};

  const auto result = matrix4x4::identity * point;

  EXPECT_FLOAT_EQ(result.x(), point.x());
  EXPECT_FLOAT_EQ(result.y(), point.y());
  EXPECT_FLOAT_EQ(result.z(), point.z());
  EXPECT_FLOAT_EQ(result.w(), point.w());
}

TEST(matrix4x4_test, transpose_swaps_rows_and_columns) {
  const auto matrix = matrix4x4{
    1.0f, 2.0f, 3.0f, 4.0f,
    5.0f, 6.0f, 7.0f, 8.0f,
    9.0f, 10.0f, 11.0f, 12.0f,
    13.0f, 14.0f, 15.0f, 16.0f
  };

  const auto transposed = matrix4x4::transposed(matrix);

  EXPECT_FLOAT_EQ(transposed[0][1], 2.0f);
  EXPECT_FLOAT_EQ(transposed[1][0], 5.0f);
  EXPECT_FLOAT_EQ(transposed[2][3], 12.0f);
  EXPECT_FLOAT_EQ(transposed[3][2], 15.0f);
}

TEST(matrix4x4_test, transpose_is_its_own_inverse_operation) {
  const auto matrix = matrix4x4{
    1.0f, 2.0f, 3.0f, 4.0f,
    5.0f, 6.0f, 7.0f, 8.0f,
    9.0f, 10.0f, 11.0f, 12.0f,
    13.0f, 14.0f, 15.0f, 16.0f
  };

  const auto transposed_twice = matrix4x4::transposed(matrix4x4::transposed(matrix));

  expect_matrix4x4_near(transposed_twice, matrix);
}

TEST(matrix4x4_test, inverted_identity_is_identity) {
  const auto inverted = matrix4x4::inverted(matrix4x4::identity);

  expect_matrix4x4_near(inverted, matrix4x4::identity);
}

TEST(matrix4x4_test, matrix_times_its_inverse_is_identity) {
  auto matrix = matrix4x4::identity;
  matrix = matrix4x4::translated(matrix, vector3{5.0f, -3.0f, 2.0f});
  matrix = matrix4x4::rotated(matrix, vector3::up, angle{degree{45.0f}});
  matrix = matrix4x4::scaled(matrix, vector3{2.0f, 0.5f, 1.5f});

  const auto inverted = matrix4x4::inverted(matrix);
  const auto product = matrix * inverted;

  expect_matrix4x4_near(product, matrix4x4::identity, 1e-3f);
}

TEST(matrix4x4_test, translated_moves_a_point_by_the_given_offset) {
  const auto translation = matrix4x4::translated(matrix4x4::identity, vector3{1.0f, 2.0f, 3.0f});

  const auto moved = translation * vector4{0.0f, 0.0f, 0.0f, 1.0f};

  EXPECT_FLOAT_EQ(moved.x(), 1.0f);
  EXPECT_FLOAT_EQ(moved.y(), 2.0f);
  EXPECT_FLOAT_EQ(moved.z(), 3.0f);
}

TEST(matrix4x4_test, scaled_multiplies_the_relevant_axes) {
  const auto scale = matrix4x4::scaled(matrix4x4::identity, vector3{2.0f, 3.0f, 4.0f});

  const auto scaled = scale * vector4{1.0f, 1.0f, 1.0f, 1.0f};

  EXPECT_FLOAT_EQ(scaled.x(), 2.0f);
  EXPECT_FLOAT_EQ(scaled.y(), 3.0f);
  EXPECT_FLOAT_EQ(scaled.z(), 4.0f);
}

TEST(matrix4x4_test, rotated_by_a_full_turn_returns_to_the_identity_rotation) {
  const auto rotated = matrix4x4::rotated(matrix4x4::identity, vector3::up, angle{degree{360.0f}});

  expect_matrix4x4_near(rotated, matrix4x4::identity, 1e-3f);
}

TEST(matrix4x4_test, rotated_ignores_the_length_of_the_axis) {
  const auto unit = matrix4x4::rotated(matrix4x4::identity, vector3{0.0f, 0.0f, 1.0f}, angle{degree{30.0f}});
  const auto long_axis = matrix4x4::rotated(matrix4x4::identity, vector3{0.0f, 0.0f, 5.0f}, angle{degree{30.0f}});
  const auto short_axis = matrix4x4::rotated(matrix4x4::identity, vector3{0.0f, 0.0f, 0.25f}, angle{degree{30.0f}});

  expect_matrix4x4_near(long_axis, unit);
  expect_matrix4x4_near(short_axis, unit);
}

TEST(matrix4x4_test, rotated_about_a_diagonal_axis_keeps_the_axis_fixed) {
  const auto axis = vector3{1.0f, 2.0f, 3.0f};
  const auto rotation = matrix4x4::rotated(matrix4x4::identity, axis, angle{degree{75.0f}});

  const auto rotated_axis = rotation * vector4{axis, 0.0f};

  expect_vector4_near(rotated_axis, vector4{axis, 0.0f});
}

TEST(matrix4x4_test, look_at_maps_the_target_onto_the_negative_z_axis) {
  const auto position = vector3{1.0f, 2.0f, 3.0f};
  const auto target = vector3{4.0f, 2.0f, -1.0f};

  const auto view = matrix4x4::look_at(position, target, vector3::up);

  const auto eye = view * vector4{position, 1.0f};
  const auto looked_at = view * vector4{target, 1.0f};

  expect_vector4_near(eye, vector4{0.0f, 0.0f, 0.0f, 1.0f});
  expect_vector4_near(looked_at, vector4{0.0f, 0.0f, -5.0f, 1.0f});
}

TEST(matrix4x4_test, look_at_straight_up_or_down_stays_finite_and_orthonormal) {
  const auto up_view = matrix4x4::look_at(vector3::zero, vector3{0.0f, 10.0f, 0.0f}, vector3::up);
  const auto down_view = matrix4x4::look_at(vector3::zero, vector3{0.0f, -10.0f, 0.0f}, vector3::up);

  expect_finite(up_view);
  expect_finite(down_view);

  const auto looked_at = up_view * vector4{0.0f, 10.0f, 0.0f, 1.0f};

  expect_vector4_near(looked_at, vector4{0.0f, 0.0f, -10.0f, 1.0f});
  EXPECT_NEAR(vector3::dot(vector3{up_view[0][0], up_view[1][0], up_view[2][0]}, vector3{up_view[0][1], up_view[1][1], up_view[2][1]}), 0.0f, 1e-5f);
}

TEST(matrix4x4_test, look_at_with_target_at_the_eye_or_zero_up_stays_finite) {
  expect_finite(matrix4x4::look_at(vector3{1.0f, 1.0f, 1.0f}, vector3{1.0f, 1.0f, 1.0f}, vector3::up));
  expect_finite(matrix4x4::look_at(vector3::zero, vector3{1.0f, 0.0f, 0.0f}, vector3::zero));
}

TEST(matrix4x4_test, inverse_of_a_small_uniform_scale_is_the_reciprocal_scale) {
  const auto scale = matrix4x4::scaled(matrix4x4::identity, vector3{0.001f, 0.001f, 0.001f});

  const auto inverted = matrix4x4::inverted(scale);

  EXPECT_NEAR(inverted[0][0], 1000.0f, 1e-1f);
  EXPECT_NEAR(inverted[1][1], 1000.0f, 1e-1f);
  EXPECT_NEAR(inverted[2][2], 1000.0f, 1e-1f);
  EXPECT_NEAR(inverted[3][3], 1.0f, 1e-5f);
}

TEST(matrix4x4_test, perspective_maps_near_to_zero_and_far_to_one_depth) {
  const auto projection = matrix4x4::perspective(angle{degree{60.0f}}, 16.0f / 9.0f, 0.1f, 100.0f);

  const auto near_point = projection * vector4{0.0f, 0.0f, -0.1f, 1.0f};
  const auto far_point = projection * vector4{0.0f, 0.0f, -100.0f, 1.0f};

  EXPECT_NEAR(near_point.z() / near_point.w(), 0.0f, 1e-5f);
  EXPECT_NEAR(far_point.z() / far_point.w(), 1.0f, 1e-5f);
}

TEST(matrix4x4_test, matrix_product_is_associative_with_vector_transform) {
  const auto a = matrix4x4::rotated(matrix4x4::translated(matrix4x4::identity, vector3{1.0f, 2.0f, 3.0f}), vector3{0.0f, 1.0f, 0.0f}, angle{degree{40.0f}});
  const auto b = matrix4x4::scaled(matrix4x4::rotated(matrix4x4::identity, vector3{1.0f, 0.0f, 0.0f}, angle{degree{-25.0f}}), vector3{2.0f, 3.0f, 0.5f});
  const auto point = vector4{0.5f, -1.0f, 2.0f, 1.0f};

  expect_vector4_near((a * b) * point, a * (b * point), 1e-4f);
}

TEST(matrix4x4_test, is_equal_tolerates_rounding_but_equality_is_exact) {
  const auto rotation = matrix4x4::rotated(matrix4x4::identity, vector3::up, angle{degree{30.0f}});
  const auto round_trip = matrix4x4::inverted(matrix4x4::inverted(rotation));

  EXPECT_TRUE(is_equal(round_trip, rotation));
  EXPECT_TRUE(rotation == rotation);
  EXPECT_FALSE(rotation == matrix4x4::identity);
  EXPECT_FALSE(is_equal(rotation, matrix4x4::identity));
}

static_assert(!std::is_convertible_v<std::float_t, matrix4x4>);
static_assert(std::is_constructible_v<matrix4x4, std::float_t>);
static_assert(std::is_trivially_copyable_v<matrix4x4>);
static_assert(sizeof(matrix4x4) == 16u * sizeof(std::float_t));
static_assert(std::is_same_v<std::remove_cvref_t<decltype(matrix4x4{}[0])>, vector4>);
static_assert(std::is_same_v<decltype(matrix4x4::transposed(matrix4x4{})), matrix4x4>);
static_assert(std::is_same_v<decltype(matrix4x4{} * matrix4x4{}), matrix4x4>);
static_assert(std::is_same_v<decltype(matrix4x4{} * vector4{}), vector4>);

TEST(matrix4x4_test, default_construction_is_zero_and_scalar_construction_is_a_scaled_identity) {
  expect_matrix4x4_near(matrix4x4{}, matrix4x4::zero);
  expect_matrix4x4_near(matrix4x4{2.0f}, matrix4x4::identity * 2.0f);
}

TEST(matrix4x4_test, inverted_affine_matches_the_general_inverse) {
  const auto matrices = std::array{
    matrix4x4::identity,
    matrix4x4::translated(matrix4x4::identity, vector3{5.0f, -3.0f, 2.0f}),
    matrix4x4::scaled(matrix4x4::rotated(matrix4x4::translated(matrix4x4::identity, vector3{1.0f, 2.0f, 3.0f}), vector3{0.3f, 1.0f, -0.4f}, angle{degree{71.0f}}), vector3{2.0f, 0.25f, -1.5f}),
    matrix4x4::look_at(vector3{4.0f, 3.0f, -2.0f}, vector3::zero, vector3::up)
  };

  for (const auto& matrix : matrices) {
    expect_matrix4x4_near(matrix4x4::inverted_affine(matrix), matrix4x4::inverted(matrix), 1e-4f);
    expect_matrix4x4_near(matrix * matrix4x4::inverted_affine(matrix), matrix4x4::identity, 1e-4f);
  }
}
