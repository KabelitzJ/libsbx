// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>

#include <libsbx/math/random.hpp>
#include <libsbx/math/traits.hpp>
#include <libsbx/math/uuid.hpp>

using namespace sbx::math;

TEST(limit_traits_test, min_is_the_lowest_value_for_every_numeric_type) {
  EXPECT_EQ(limit_traits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::min());
  EXPECT_EQ(limit_traits<std::uint32_t>::min(), 0u);
  EXPECT_EQ(limit_traits<std::float_t>::min(), -std::numeric_limits<std::float_t>::max());
  EXPECT_EQ(limit_traits<std::double_t>::min(), -std::numeric_limits<std::double_t>::max());
}

TEST(random_test, full_float_range_draws_are_finite_and_signed_both_ways) {
  random::seed(42u);

  auto negative = false;
  auto positive = false;

  for (auto i = 0; i < 1000; ++i) {
    const auto value = random::next<std::float_t>();

    ASSERT_TRUE(std::isfinite(value));

    negative |= value < 0.0f;
    positive |= value > 0.0f;
  }

  EXPECT_TRUE(negative);
  EXPECT_TRUE(positive);
}

TEST(random_test, bounded_draws_stay_in_range) {
  random::seed(7u);

  for (auto i = 0; i < 1000; ++i) {
    const auto value = random::next<std::float_t>(-2.0f, 3.0f);

    ASSERT_GE(value, -2.0f);
    ASSERT_LE(value, 3.0f);
  }
}

TEST(random_test, points_in_sphere_are_uniform_in_volume) {
  random::seed(1234u);

  constexpr auto samples = 40000;

  auto sum_x_squared = 0.0;
  auto sum_z_squared = 0.0;
  auto sum_z = 0.0;

  for (auto i = 0; i < samples; ++i) {
    const auto point = random_point_in_sphere(vector3::zero, 1.0f);

    ASSERT_LE(point.length(), 1.0f + 1e-5f);

    sum_x_squared += static_cast<std::double_t>(point.x() * point.x());
    sum_z_squared += static_cast<std::double_t>(point.z() * point.z());
    sum_z += static_cast<std::double_t>(point.z());
  }

  // Uniform in the unit ball: E[x^2] = E[z^2] = 1/5. Drawing the polar angle uniformly instead clusters points at the poles and gives E[z^2] = 3/10.
  EXPECT_NEAR(sum_x_squared / samples, 0.2, 0.01);
  EXPECT_NEAR(sum_z_squared / samples, 0.2, 0.01);
  EXPECT_NEAR(sum_z / samples, 0.0, 0.01);
}

TEST(random_test, reseeding_reproduces_the_sequence) {
  random::seed(99u);
  const auto first = random::next<std::uint64_t>();

  random::seed(99u);
  const auto second = random::next<std::uint64_t>();

  EXPECT_EQ(first, second);
}

TEST(random_test, created_uuids_are_never_nil) {
  for (auto i = 0; i < 1000; ++i) {
    EXPECT_NE(uuid::create(), uuid::nil());
  }
}
