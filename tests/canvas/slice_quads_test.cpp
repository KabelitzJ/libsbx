#include <vector>

#include <gtest/gtest.h>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/canvas/slice_quads.hpp>

namespace canvas = sbx::canvas;
namespace math = sbx::math;

static auto expect_quad(const canvas::slice_quad& actual, const math::vector2& position, const math::vector2& size, const math::vector4& uv_rect) -> void {
  EXPECT_NEAR(actual.position.x(), position.x(), 0.0001f);
  EXPECT_NEAR(actual.position.y(), position.y(), 0.0001f);
  EXPECT_NEAR(actual.size.x(), size.x(), 0.0001f);
  EXPECT_NEAR(actual.size.y(), size.y(), 0.0001f);
  EXPECT_NEAR(actual.uv_rect.x(), uv_rect.x(), 0.0001f);
  EXPECT_NEAR(actual.uv_rect.y(), uv_rect.y(), 0.0001f);
  EXPECT_NEAR(actual.uv_rect.z(), uv_rect.z(), 0.0001f);
  EXPECT_NEAR(actual.uv_rect.w(), uv_rect.w(), 0.0001f);
}

TEST(slice_quads_test, corners_keep_their_size_and_the_middle_stretches) {
  auto quads = std::vector<canvas::slice_quad>{};

  canvas::slice_quads({10.0f, 20.0f}, {100.0f, 60.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {8.0f, 6.0f, 12.0f, 10.0f}, {0.1f, 0.2f, 0.3f, 0.4f}, quads);

  ASSERT_EQ(quads.size(), 9u);
  expect_quad(quads[0], {10.0f, 20.0f}, {8.0f, 6.0f}, {0.0f, 0.0f, 0.1f, 0.2f});
  expect_quad(quads[4], {18.0f, 26.0f}, {80.0f, 44.0f}, {0.1f, 0.2f, 0.7f, 0.6f});
  expect_quad(quads[8], {98.0f, 70.0f}, {12.0f, 10.0f}, {0.7f, 0.6f, 1.0f, 1.0f});
}

TEST(slice_quads_test, borders_shrink_when_the_rectangle_is_too_small) {
  auto quads = std::vector<canvas::slice_quad>{};

  canvas::slice_quads({0.0f, 0.0f}, {10.0f, 40.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {10.0f, 10.0f, 10.0f, 10.0f}, {0.25f, 0.25f, 0.25f, 0.25f}, quads);

  ASSERT_EQ(quads.size(), 6u);
  expect_quad(quads[0], {0.0f, 0.0f}, {5.0f, 10.0f}, {0.0f, 0.0f, 0.25f, 0.25f});
  expect_quad(quads[1], {5.0f, 0.0f}, {5.0f, 10.0f}, {0.75f, 0.0f, 1.0f, 0.25f});
}

TEST(slice_quads_test, without_borders_there_is_only_the_middle) {
  auto quads = std::vector<canvas::slice_quad>{};

  canvas::slice_quads({0.0f, 0.0f}, {10.0f, 10.0f}, {0.5f, 0.0f, 1.0f, 0.5f}, {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, quads);

  ASSERT_EQ(quads.size(), 1u);
  expect_quad(quads[0], {0.0f, 0.0f}, {10.0f, 10.0f}, {0.5f, 0.0f, 1.0f, 0.5f});
}

TEST(slice_quads_test, swapped_corners_mirror_the_image) {
  auto quads = std::vector<canvas::slice_quad>{};

  canvas::slice_quads({0.0f, 0.0f}, {100.0f, 100.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {10.0f, 0.0f, 20.0f, 0.0f}, {0.1f, 0.0f, 0.2f, 0.0f}, quads);

  ASSERT_EQ(quads.size(), 3u);
  expect_quad(quads[0], {0.0f, 0.0f}, {10.0f, 100.0f}, {1.0f, 0.0f, 0.9f, 1.0f});
  expect_quad(quads[2], {80.0f, 0.0f}, {20.0f, 100.0f}, {0.2f, 0.0f, 0.0f, 1.0f});
}
