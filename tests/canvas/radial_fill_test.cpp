#include <vector>

#include <gtest/gtest.h>

#include <libsbx/math/vector2.hpp>

#include <libsbx/canvas/radial_fill.hpp>

namespace canvas = sbx::canvas;
namespace math = sbx::math;

static auto expect_points(const std::vector<math::vector2>& actual, const std::vector<math::vector2>& expected) -> void {
  ASSERT_EQ(actual.size(), expected.size());

  for (auto i = std::size_t{0}; i < expected.size(); ++i) {
    EXPECT_NEAR(actual[i].x(), expected[i].x(), 0.0001f) << "point " << i;
    EXPECT_NEAR(actual[i].y(), expected[i].y(), 0.0001f) << "point " << i;
  }
}

TEST(radial_fill_test, nothing_is_covered_at_zero) {
  auto points = std::vector<math::vector2>{{0.1f, 0.1f}};

  canvas::radial_fill_points(0.0f, true, points);

  EXPECT_TRUE(points.empty());
}

TEST(radial_fill_test, a_quarter_turn_ends_on_the_right_middle) {
  auto points = std::vector<math::vector2>{};

  canvas::radial_fill_points(0.25f, true, points);

  expect_points(points, {{0.5f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.5f}});
}

TEST(radial_fill_test, a_half_turn_passes_two_corners_and_ends_on_the_bottom_middle) {
  auto points = std::vector<math::vector2>{};

  canvas::radial_fill_points(0.5f, true, points);

  expect_points(points, {{0.5f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.5f, 1.0f}});
}

TEST(radial_fill_test, a_full_turn_visits_every_corner_and_returns_to_the_start) {
  auto points = std::vector<math::vector2>{};

  canvas::radial_fill_points(1.5f, true, points);

  expect_points(points, {{0.5f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f}, {0.5f, 0.0f}});
}

TEST(radial_fill_test, counter_clockwise_mirrors_the_points) {
  auto points = std::vector<math::vector2>{};

  canvas::radial_fill_points(0.25f, false, points);

  expect_points(points, {{0.5f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.5f}});
}
