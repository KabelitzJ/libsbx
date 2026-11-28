// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cmath>

#include <gtest/gtest.h>

#include <libsbx/math/plane.hpp>

using namespace sbx::math;

TEST(plane_test, normalized_scales_normal_and_distance_together) {
  const auto scaled = plane{vector3{0.0f, 2.0f, 0.0f}, -10.0f};

  const auto normalized = plane::normalized(scaled);

  EXPECT_NEAR(normalized.normal().length(), 1.0f, 1e-6f);
  EXPECT_NEAR(normalized.distance(), -5.0f, 1e-5f);
  EXPECT_NEAR(normalized.distance_to_point(vector3{0.0f, 7.0f, 0.0f}), 2.0f, 1e-5f);
}

TEST(plane_test, normalizing_a_plane_with_a_zero_normal_does_not_produce_nan) {
  auto degenerate = plane{vector3::zero, 3.0f};

  degenerate.normalize();

  EXPECT_TRUE(std::isfinite(degenerate.distance()));
  EXPECT_TRUE(std::isfinite(degenerate.normal().x()));
  EXPECT_FLOAT_EQ(degenerate.distance(), 3.0f);
}

TEST(plane_test, signed_distance_is_positive_on_the_normal_side) {
  const auto ground = plane{vector3::up, 0.0f};

  EXPECT_GT(ground.distance_to_point(vector3{0.0f, 1.0f, 0.0f}), 0.0f);
  EXPECT_LT(ground.distance_to_point(vector3{0.0f, -1.0f, 0.0f}), 0.0f);
}
