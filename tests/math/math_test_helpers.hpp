// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TESTS_MATH_MATH_TEST_HELPERS_HPP_
#define LIBSBX_TESTS_MATH_MATH_TEST_HELPERS_HPP_

#include <cmath>
#include <cstddef>

#include <gtest/gtest.h>

#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/matrix3x3.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/quaternion.hpp>

namespace sbx::math::testing {

inline auto expect_vector3_near(const vector3& lhs, const vector3& rhs, std::float_t epsilon = 1e-4f) -> void {
  EXPECT_NEAR(lhs.x(), rhs.x(), epsilon);
  EXPECT_NEAR(lhs.y(), rhs.y(), epsilon);
  EXPECT_NEAR(lhs.z(), rhs.z(), epsilon);
}

inline auto expect_vector4_near(const vector4& lhs, const vector4& rhs, std::float_t epsilon = 1e-4f) -> void {
  EXPECT_NEAR(lhs.x(), rhs.x(), epsilon);
  EXPECT_NEAR(lhs.y(), rhs.y(), epsilon);
  EXPECT_NEAR(lhs.z(), rhs.z(), epsilon);
  EXPECT_NEAR(lhs.w(), rhs.w(), epsilon);
}

inline auto expect_quaternion_near(const quaternion& lhs, const quaternion& rhs, std::float_t epsilon = 1e-4f) -> void {
  EXPECT_NEAR(lhs.x(), rhs.x(), epsilon);
  EXPECT_NEAR(lhs.y(), rhs.y(), epsilon);
  EXPECT_NEAR(lhs.z(), rhs.z(), epsilon);
  EXPECT_NEAR(lhs.w(), rhs.w(), epsilon);
}

/** @brief Expects lhs and rhs to describe the same rotation, accepting q and -q as equal. */
inline auto expect_same_rotation(const quaternion& lhs, const quaternion& rhs, std::float_t epsilon = 1e-4f) -> void {
  EXPECT_NEAR(std::abs(quaternion::dot(lhs, rhs)), 1.0f, epsilon);
}

inline auto expect_matrix3x3_near(const matrix3x3& lhs, const matrix3x3& rhs, std::float_t epsilon = 1e-4f) -> void {
  for (auto column = std::size_t{0u}; column < 3u; ++column) {
    for (auto row = std::size_t{0u}; row < 3u; ++row) {
      EXPECT_NEAR(lhs[column][row], rhs[column][row], epsilon) << "at column " << column << ", row " << row;
    }
  }
}

inline auto expect_matrix4x4_near(const matrix4x4& lhs, const matrix4x4& rhs, std::float_t epsilon = 1e-4f) -> void {
  for (auto column = std::size_t{0u}; column < 4u; ++column) {
    for (auto row = std::size_t{0u}; row < 4u; ++row) {
      EXPECT_NEAR(lhs[column][row], rhs[column][row], epsilon) << "at column " << column << ", row " << row;
    }
  }
}

inline auto expect_finite(const matrix4x4& matrix) -> void {
  for (auto column = std::size_t{0u}; column < 4u; ++column) {
    for (auto row = std::size_t{0u}; row < 4u; ++row) {
      EXPECT_TRUE(std::isfinite(matrix[column][row])) << "at column " << column << ", row " << row;
    }
  }
}

inline auto expect_finite(const quaternion& value) -> void {
  EXPECT_TRUE(std::isfinite(value.x()));
  EXPECT_TRUE(std::isfinite(value.y()));
  EXPECT_TRUE(std::isfinite(value.z()));
  EXPECT_TRUE(std::isfinite(value.w()));
}

/** @return translation * rotation * scale, the composition decompose() inverts. */
inline auto compose(const vector3& position, const quaternion& rotation, const vector3& scale) -> matrix4x4 {
  auto result = matrix4x4{matrix3x3{quaternion::normalized(rotation) * vector3::right, quaternion::normalized(rotation) * vector3::up, quaternion::normalized(rotation) * vector3::backward}};

  result[0] = result[0] * scale.x();
  result[1] = result[1] * scale.y();
  result[2] = result[2] * scale.z();
  result[3] = vector4{position, 1.0f};

  return result;
}

} // namespace sbx::math::testing

#endif // LIBSBX_TESTS_MATH_MATH_TEST_HELPERS_HPP_
