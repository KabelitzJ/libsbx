// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <array>

#include <gtest/gtest.h>

#include <libsbx/math/volume.hpp>
#include <libsbx/math/ray.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/angle.hpp>

using namespace sbx::math;

TEST(volume_test, contains_point_inside_and_rejects_point_outside) {
  const auto box = volume{vector3{-1.0f, -1.0f, -1.0f}, vector3{1.0f, 1.0f, 1.0f}};

  EXPECT_TRUE(box.contains(vector3::zero));
  EXPECT_TRUE(box.contains(vector3{1.0f, 1.0f, 1.0f})); // On the boundary counts as contained.
  EXPECT_FALSE(box.contains(vector3{2.0f, 0.0f, 0.0f}));
}

TEST(volume_test, contains_volume_when_fully_enclosed) {
  const auto outer = volume{vector3{-2.0f, -2.0f, -2.0f}, vector3{2.0f, 2.0f, 2.0f}};
  const auto inner = volume{vector3{-1.0f, -1.0f, -1.0f}, vector3{1.0f, 1.0f, 1.0f}};

  EXPECT_TRUE(outer.contains(inner));
  EXPECT_FALSE(inner.contains(outer));
}

TEST(volume_test, intersects_overlapping_volumes_but_not_disjoint_ones) {
  const auto a = volume{vector3{0.0f, 0.0f, 0.0f}, vector3{2.0f, 2.0f, 2.0f}};
  const auto overlapping = volume{vector3{1.0f, 1.0f, 1.0f}, vector3{3.0f, 3.0f, 3.0f}};
  const auto disjoint = volume{vector3{5.0f, 5.0f, 5.0f}, vector3{6.0f, 6.0f, 6.0f}};

  EXPECT_TRUE(a.intersects(overlapping));
  EXPECT_FALSE(a.intersects(disjoint));
}

TEST(volume_test, extend_and_diagonal_length_match_the_min_and_max_corners) {
  const auto box = volume{vector3{0.0f, 0.0f, 0.0f}, vector3{3.0f, 4.0f, 0.0f}};

  const auto extend = box.extend();
  EXPECT_FLOAT_EQ(extend.x(), 3.0f);
  EXPECT_FLOAT_EQ(extend.y(), 4.0f);

  EXPECT_NEAR(box.diagonal_length(), 5.0f, 1e-4f);
}

TEST(volume_test, center_is_the_midpoint_of_min_and_max) {
  const auto box = volume{vector3{-2.0f, -2.0f, -2.0f}, vector3{4.0f, 4.0f, 4.0f}};

  const auto center = box.center();

  EXPECT_FLOAT_EQ(center.x(), 1.0f);
  EXPECT_FLOAT_EQ(center.y(), 1.0f);
  EXPECT_FLOAT_EQ(center.z(), 1.0f);
}

TEST(volume_test, ray_intersects_a_box_it_points_at) {
  const auto box = volume{vector3{-1.0f, -1.0f, -1.0f}, vector3{1.0f, 1.0f, 1.0f}};
  const auto ray = sbx::math::ray{vector3{-5.0f, 0.0f, 0.0f}, vector3::right};

  const auto hit = box.intersects(ray);

  ASSERT_TRUE(hit.has_value());
  EXPECT_NEAR(*hit, 4.0f, 1e-4f); // Distance from origin (-5, 0, 0) to the near face at x = -1.
}

TEST(volume_test, ray_misses_a_box_it_does_not_point_at) {
  const auto box = volume{vector3{-1.0f, -1.0f, -1.0f}, vector3{1.0f, 1.0f, 1.0f}};
  const auto ray = sbx::math::ray{vector3{-5.0f, 5.0f, 0.0f}, vector3::right};

  EXPECT_FALSE(box.intersects(ray).has_value());
}

TEST(volume_test, ray_pointing_away_from_a_box_does_not_intersect) {
  const auto box = volume{vector3{-1.0f, -1.0f, -1.0f}, vector3{1.0f, 1.0f, 1.0f}};
  const auto ray = sbx::math::ray{vector3{-5.0f, 0.0f, 0.0f}, vector3::left};

  EXPECT_FALSE(box.intersects(ray).has_value());
}

TEST(volume_test, ray_starting_inside_a_box_reports_zero_not_the_exit_point) {
  const auto box = volume{vector3{-1.0f, -1.0f, -1.0f}, vector3{1.0f, 1.0f, 1.0f}};
  const auto ray = sbx::math::ray{vector3::zero, vector3::right};

  const auto hit = box.intersects(ray);

  ASSERT_TRUE(hit.has_value());
  EXPECT_FLOAT_EQ(*hit, 0.0f); // Already inside — nearest intersection is the origin itself, not the far exit face.
}

auto transformed_by_corners(const volume& box, const matrix4x4& matrix) -> volume {
  auto result = volume{};

  for (const auto& corner : box.corners()) {
    result.include(vector3{matrix * vector4{corner, 1.0f}});
  }

  return result;
}

TEST(volume_test, transformed_matches_transforming_every_corner) {
  const auto box = volume{vector3{-1.0f, 0.5f, -2.0f}, vector3{3.0f, 2.0f, 1.0f}};

  const auto matrices = std::array{
    matrix4x4::identity,
    matrix4x4::translated(matrix4x4::identity, vector3{5.0f, -3.0f, 2.0f}),
    matrix4x4::rotated(matrix4x4::translated(matrix4x4::identity, vector3{1.0f, 2.0f, 3.0f}), vector3{1.0f, 1.0f, 0.0f}, angle{degree{37.0f}}),
    matrix4x4::scaled(matrix4x4::rotated(matrix4x4::identity, vector3::up, angle{degree{120.0f}}), vector3{2.0f, 0.5f, 3.0f}),
    matrix4x4::scaled(matrix4x4::identity, vector3{-1.0f, 2.0f, -0.5f})
  };

  for (const auto& matrix : matrices) {
    const auto fast = volume::transformed(box, matrix);
    const auto reference = transformed_by_corners(box, matrix);

    EXPECT_FALSE(fast.is_empty());
    EXPECT_NEAR(fast.min().x(), reference.min().x(), 1e-4f);
    EXPECT_NEAR(fast.min().y(), reference.min().y(), 1e-4f);
    EXPECT_NEAR(fast.min().z(), reference.min().z(), 1e-4f);
    EXPECT_NEAR(fast.max().x(), reference.max().x(), 1e-4f);
    EXPECT_NEAR(fast.max().y(), reference.max().y(), 1e-4f);
    EXPECT_NEAR(fast.max().z(), reference.max().z(), 1e-4f);
  }
}

TEST(volume_test, transforming_an_empty_volume_keeps_it_empty) {
  const auto transformed = volume::transformed(volume{}, matrix4x4::translated(matrix4x4::identity, vector3{1.0f, 2.0f, 3.0f}));

  EXPECT_TRUE(transformed.is_empty());
}

TEST(volume_test, mirrored_scale_still_produces_a_valid_volume) {
  const auto box = volume{vector3{0.0f, 0.0f, 0.0f}, vector3{1.0f, 2.0f, 3.0f}};

  const auto mirrored = volume::transformed(box, matrix4x4::scaled(matrix4x4::identity, vector3{-2.0f, 1.0f, 1.0f}));

  EXPECT_FALSE(mirrored.is_empty());
  EXPECT_NEAR(mirrored.min().x(), -2.0f, 1e-5f);
  EXPECT_NEAR(mirrored.max().x(), 0.0f, 1e-5f);
}
