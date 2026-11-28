// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cmath>
#include <type_traits>

#include <gtest/gtest.h>

#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/angle.hpp>

#include "math_test_helpers.hpp"

using namespace sbx::math;
using namespace sbx::math::testing;

TEST(quaternion_test, identity_does_not_rotate_a_vector) {
  const auto rotated = quaternion::identity * vector3::right;

  expect_vector3_near(rotated, vector3::right);
}

TEST(quaternion_test, normalized_produces_unit_length_quaternion) {
  const auto quat = quaternion{1.0f, 2.0f, 3.0f, 4.0f};
  const auto normalized = quaternion::normalized(quat);

  EXPECT_NEAR(normalized.length(), 1.0f, 1e-4f);
}

TEST(quaternion_test, axis_angle_constructor_matches_half_angle_formula) {
  const auto rotation_angle = angle{degree{90.0f}};
  const auto quat = quaternion{vector3::up, rotation_angle};

  const auto half_angle_radians = rotation_angle.to_radians().value() / 2.0f;

  EXPECT_NEAR(quat.w(), std::cos(half_angle_radians), 1e-4f);
  EXPECT_NEAR(quat.complex().length(), std::sin(half_angle_radians), 1e-4f);
}

TEST(quaternion_test, conjugate_of_a_unit_quaternion_is_its_inverse) {
  const auto quat = quaternion{vector3::up, angle{degree{57.0f}}};

  expect_quaternion_near(quaternion::conjugate(quat), quaternion::inverted(quat));
}

TEST(quaternion_test, quaternion_times_its_inverse_is_identity) {
  // Scaled so it is not already unit length, exercising the general (non-unit) inverse path.
  const auto quat = quaternion{vector3::up, angle{degree{123.0f}}} * 2.0f;

  const auto product = quat * quaternion::inverted(quat);

  expect_quaternion_near(product, quaternion::identity, 1e-3f);
}

TEST(quaternion_test, rotation_matches_matrix4x4_rotated_for_the_same_axis_and_angle) {
  const auto axis = vector3::up;
  const auto rotation_angle = angle{degree{90.0f}};

  const auto quat = quaternion{axis, rotation_angle};
  const auto rotated_by_quaternion = quat * vector3::right;

  const auto rotation_matrix = matrix4x4::rotated(matrix4x4::identity, axis, rotation_angle);
  const auto rotated_by_matrix = static_cast<vector3>(rotation_matrix * vector4{vector3::right, 0.0f});

  expect_vector3_near(rotated_by_quaternion, rotated_by_matrix);
}

TEST(quaternion_test, slerp_at_the_endpoints_returns_the_original_quaternions) {
  const auto start = quaternion::identity;
  const auto end = quaternion{vector3::up, angle{degree{90.0f}}};

  expect_quaternion_near(quaternion::slerp(start, end, 0.0f), start);
  expect_quaternion_near(quaternion::slerp(start, end, 1.0f), end);
}

TEST(quaternion_test, dot_product_of_a_unit_quaternion_with_itself_is_one) {
  const auto quat = quaternion{vector3::up, angle{degree{40.0f}}};

  EXPECT_NEAR(quaternion::dot(quat, quat), 1.0f, 1e-4f);
}

TEST(quaternion_test, slerp_of_nearly_identical_rotations_is_unit_length) {
  const auto start = quaternion{vector3::up, angle{degree{20.0f}}};
  const auto end = quaternion{vector3::up, angle{degree{20.00001f}}} * 1.0001f;

  const auto halfway = quaternion::slerp(start, end, 0.5f);

  EXPECT_NEAR(halfway.length(), 1.0f, 1e-6f);
}

TEST(quaternion_test, slerp_halfway_is_half_the_rotation_angle) {
  const auto start = quaternion::identity;
  const auto end = quaternion{vector3::up, angle{degree{90.0f}}};

  expect_same_rotation(quaternion::slerp(start, end, 0.5f), quaternion{vector3::up, angle{degree{45.0f}}});
}

TEST(quaternion_test, slerp_takes_the_short_path_for_opposite_signed_inputs) {
  const auto start = quaternion{vector3::up, angle{degree{10.0f}}};
  const auto end = -quaternion{vector3::up, angle{degree{50.0f}}};

  expect_same_rotation(quaternion::slerp(start, end, 0.5f), quaternion{vector3::up, angle{degree{30.0f}}});
}

TEST(quaternion_test, look_at_points_negative_z_along_the_direction) {
  const auto direction = vector3::normalized(vector3{1.0f, -0.5f, 2.0f});

  const auto rotation = quaternion::look_at(direction);

  expect_vector3_near(rotation * vector3::forward, direction);
}

TEST(quaternion_test, look_at_along_the_up_axis_stays_finite) {
  const auto straight_up = quaternion::look_at(vector3::up, vector3::up);
  const auto along_z_with_z_up = quaternion::look_at(vector3{0.0f, 0.0f, 1.0f}, vector3{0.0f, 0.0f, 1.0f});
  const auto zero_direction = quaternion::look_at(vector3::zero);

  expect_finite(straight_up);
  expect_finite(along_z_with_z_up);
  expect_vector3_near(straight_up * vector3::forward, vector3::up);
  expect_vector3_near(along_z_with_z_up * vector3::forward, vector3{0.0f, 0.0f, 1.0f});
  expect_quaternion_near(zero_direction, quaternion::identity);
}

TEST(quaternion_test, euler_angles_round_trip_through_the_euler_constructor) {
  const auto euler = vector3{20.0f, -35.0f, 70.0f};

  const auto rotation = quaternion{euler};

  expect_vector3_near(quaternion::euler_angles(rotation), euler, 1e-3f);
}

TEST(quaternion_test, product_composes_rotations_right_to_left) {
  const auto first = quaternion{vector3::up, angle{degree{90.0f}}};
  const auto second = quaternion{vector3::right, angle{degree{90.0f}}};
  const auto point = vector3{0.0f, 0.0f, -1.0f};

  expect_vector3_near((second * first) * point, second * (first * point));
}

TEST(quaternion_test, equality_is_exact_and_is_equal_tolerates_rounding) {
  const auto rotation = quaternion{vector3::up, angle{degree{30.0f}}};
  const auto nudged = quaternion{rotation.x(), rotation.y() + 1e-7f, rotation.z(), rotation.w()};

  EXPECT_TRUE(rotation == rotation);
  EXPECT_FALSE(rotation == nudged);
  EXPECT_TRUE(is_equal(rotation, nudged));
  EXPECT_FALSE(is_equal(rotation, quaternion{vector3::up, angle{degree{31.0f}}}));
}

TEST(quaternion_test, tiny_quaternions_normalize_instead_of_becoming_identity) {
  const auto tiny = quaternion{vector3::right, angle{degree{90.0f}}} * 1e-4f;

  const auto normalized = quaternion::normalized(tiny);

  EXPECT_NEAR(normalized.length(), 1.0f, 1e-5f);
  expect_same_rotation(normalized, quaternion{vector3::right, angle{degree{90.0f}}});
}

TEST(quaternion_test, zero_quaternion_normalizes_and_inverts_to_identity) {
  const auto zero = quaternion{0.0f, 0.0f, 0.0f, 0.0f};

  expect_quaternion_near(quaternion::normalized(zero), quaternion::identity);
  expect_quaternion_near(quaternion::inverted(zero), quaternion::identity);
}

TEST(quaternion_test, exact_comparison_mode_rejects_rounding) {
  const auto rotation = quaternion{vector3::up, angle{degree{30.0f}}};
  const auto nudged = quaternion{rotation.x(), rotation.y() + 1e-7f, rotation.z(), rotation.w()};

  EXPECT_FALSE(is_equal<comparison::exact>(rotation, nudged));
  EXPECT_TRUE(is_equal<comparison::exact>(rotation, rotation));
}

static_assert(!std::is_convertible_v<std::float_t, quaternion>);
static_assert(!std::is_convertible_v<vector3, quaternion>);
static_assert(!std::is_convertible_v<matrix4x4, quaternion>);
static_assert(std::is_constructible_v<quaternion, matrix4x4>);
static_assert(std::is_constructible_v<quaternion, vector3>);

TEST(quaternion_test, default_construction_is_the_zero_quaternion) {
  expect_quaternion_near(quaternion{}, quaternion{0.0f, 0.0f, 0.0f, 0.0f});
}
