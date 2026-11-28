// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cstddef>
#include <type_traits>

#include <gtest/gtest.h>

#include <fmt/format.h>

#include <libsbx/math/matrix3x3.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/vector3.hpp>

#include "math_test_helpers.hpp"

using namespace sbx::math;
using namespace sbx::math::testing;

TEST(matrix3x3_test, inverse_of_a_small_uniform_scale_is_the_reciprocal_scale) {
  const auto scale = matrix3x3{0.004f, 0.004f, 0.004f};

  const auto inverted = matrix3x3::inverted(scale);

  EXPECT_NEAR(inverted[0][0], 250.0f, 1e-2f);
  EXPECT_NEAR(inverted[1][1], 250.0f, 1e-2f);
  EXPECT_NEAR(inverted[2][2], 250.0f, 1e-2f);
}

TEST(matrix3x3_test, matrix_times_its_inverse_is_identity) {
  const auto matrix = matrix3x3{
    2.0f, 0.5f, 1.0f,
    -1.0f, 3.0f, 0.25f,
    0.5f, -2.0f, 4.0f
  };

  expect_matrix3x3_near(matrix * matrix3x3::inverted(matrix), matrix3x3::identity);
  expect_matrix3x3_near(matrix3x3::inverted(matrix) * matrix, matrix3x3::identity);
}

TEST(matrix3x3_test, inverse_of_a_singular_matrix_is_identity) {
  const auto singular = matrix3x3{
    1.0f, 2.0f, 3.0f,
    2.0f, 4.0f, 6.0f,
    0.0f, 1.0f, 1.0f
  };

  expect_matrix3x3_near(matrix3x3::inverted(singular), matrix3x3::identity);
}

TEST(matrix3x3_test, transposed_swaps_rows_and_columns) {
  const auto matrix = matrix3x3{
    1.0f, 2.0f, 3.0f,
    4.0f, 5.0f, 6.0f,
    7.0f, 8.0f, 9.0f
  };

  const auto transposed = matrix3x3::transposed(matrix);

  for (auto column = std::size_t{0u}; column < 3u; ++column) {
    for (auto row = std::size_t{0u}; row < 3u; ++row) {
      EXPECT_FLOAT_EQ(transposed[column][row], matrix[row][column]);
    }
  }
}

TEST(matrix3x3_test, element_constructor_is_row_major_like_written) {
  const auto matrix = matrix3x3{
    1.0f, 2.0f, 3.0f,
    4.0f, 5.0f, 6.0f,
    7.0f, 8.0f, 9.0f
  };

  EXPECT_FLOAT_EQ(matrix[1][0], 2.0f);
  EXPECT_FLOAT_EQ(matrix[0][1], 4.0f);
  EXPECT_FLOAT_EQ(matrix[2][2], 9.0f);
}

TEST(matrix3x3_test, matrix_times_vector_combines_the_columns) {
  const auto matrix = matrix3x3{vector3{1.0f, 0.0f, 0.0f}, vector3{0.0f, 2.0f, 0.0f}, vector3{1.0f, 1.0f, 3.0f}};

  const auto result = matrix * vector3{1.0f, 2.0f, 3.0f};

  expect_vector3_near(result, vector3{4.0f, 7.0f, 9.0f});
}

TEST(matrix3x3_test, ortho_normal_produces_a_right_handed_orthonormal_basis) {
  const auto skewed = matrix3x3{vector3{2.0f, 0.1f, 0.0f}, vector3{0.3f, 3.0f, 0.0f}, vector3{0.0f, 0.2f, 0.5f}};

  const auto basis = matrix3x3::ortho_normal(skewed);

  const auto x = vector3{basis[0]};
  const auto y = vector3{basis[1]};
  const auto z = vector3{basis[2]};

  EXPECT_NEAR(x.length(), 1.0f, 1e-5f);
  EXPECT_NEAR(y.length(), 1.0f, 1e-5f);
  EXPECT_NEAR(z.length(), 1.0f, 1e-5f);
  EXPECT_NEAR(vector3::dot(x, y), 0.0f, 1e-5f);
  EXPECT_NEAR(vector3::dot(x, z), 0.0f, 1e-5f);
  EXPECT_NEAR(vector3::dot(vector3::cross(x, y), z), 1.0f, 1e-5f);
}

static_assert(matrix<matrix3x3>);
static_assert(matrix<matrix4x4>);
static_assert(!matrix<vector3>);
static_assert(std::is_same_v<decltype(matrix3x3::transposed(matrix3x3{})), matrix3x3>);
static_assert(std::is_same_v<decltype(matrix3x3{} * matrix3x3{}), matrix3x3>);
static_assert(std::is_same_v<decltype(matrix3x3{} * vector3{}), vector3>);
static_assert(std::is_same_v<decltype(matrix3x3{} + matrix3x3{}), matrix3x3>);
static_assert(std::is_same_v<decltype(matrix3x3{} * 2.0f), matrix3x3>);
static_assert(std::is_same_v<decltype(2.0f * matrix3x3{}), matrix3x3>);
static_assert(std::is_same_v<decltype(matrix3x3{} / 2.0f), matrix3x3>);
static_assert(std::is_same_v<decltype(matrix4x4{}.row(0u)), vector4>);

TEST(matrix3x3_test, product_matches_the_textbook_definition) {
  const auto lhs = matrix3x3{
    1.0f, 2.0f, 3.0f,
    4.0f, 5.0f, 6.0f,
    7.0f, 8.0f, 9.0f
  };
  const auto rhs = matrix3x3{
    -1.0f, 0.5f, 2.0f,
    3.0f, -2.0f, 1.0f,
    0.0f, 4.0f, -3.0f
  };

  const auto product = lhs * rhs;

  for (auto column = std::size_t{0u}; column < 3u; ++column) {
    for (auto row = std::size_t{0u}; row < 3u; ++row) {
      auto expected = 0.0f;

      for (auto k = std::size_t{0u}; k < 3u; ++k) {
        expected += lhs[k][row] * rhs[column][k];
      }

      EXPECT_FLOAT_EQ(product[column][row], expected) << "at column " << column << ", row " << row;
    }
  }
}

TEST(matrix3x3_test, scalar_operations_scale_every_element) {
  const auto matrix = matrix3x3{
    1.0f, 2.0f, 3.0f,
    4.0f, 5.0f, 6.0f,
    7.0f, 8.0f, 9.0f
  };

  const auto doubled = matrix * 2.0f;
  const auto halved = matrix / 2.0f;
  const auto sum = matrix + matrix;
  const auto zero = matrix - matrix;

  for (auto column = std::size_t{0u}; column < 3u; ++column) {
    for (auto row = std::size_t{0u}; row < 3u; ++row) {
      EXPECT_FLOAT_EQ(doubled[column][row], matrix[column][row] * 2.0f);
      EXPECT_FLOAT_EQ(halved[column][row], matrix[column][row] / 2.0f);
      EXPECT_FLOAT_EQ(sum[column][row], matrix[column][row] * 2.0f);
      EXPECT_FLOAT_EQ(zero[column][row], 0.0f);
    }
  }
}

TEST(matrix3x3_test, row_reads_across_the_columns) {
  const auto matrix = matrix3x3{
    1.0f, 2.0f, 3.0f,
    4.0f, 5.0f, 6.0f,
    7.0f, 8.0f, 9.0f
  };

  expect_vector3_near(matrix.row(1u), vector3{4.0f, 5.0f, 6.0f});
}

TEST(matrix3x3_test, format_prints_one_row_per_line) {
  const auto matrix = matrix3x3i{
    1, 2, 3,
    4, 5, 6,
    7, 8, 9
  };

  EXPECT_EQ(fmt::format("{}", matrix), "\n1, 2, 3\n4, 5, 6\n7, 8, 9");
  EXPECT_EQ(fmt::format("{}", matrix3x3::identity), "\n1.00, 0.00, 0.00\n0.00, 1.00, 0.00\n0.00, 0.00, 1.00");
}
