// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libsbx/assets/impostor_hull.hpp>

using namespace sbx::assets;

static constexpr auto cells = std::uint32_t{8u};
static constexpr auto cell = std::uint32_t{16u};
static constexpr auto size = cells * cell;

static auto blank_atlas() -> std::vector<std::uint8_t> {
  return std::vector<std::uint8_t>(static_cast<std::size_t>(size) * size, std::uint8_t{0u});
}

// Sets the texel (x, y) of the view (cell_x, cell_y) opaque.
static auto set_texel(std::vector<std::uint8_t>& alpha, std::uint32_t cell_x, std::uint32_t cell_y, std::uint32_t x, std::uint32_t y) -> void {
  alpha[static_cast<std::size_t>(cell_y * cell + y) * size + cell_x * cell + x] = 255u;
}

static auto fit(const std::vector<std::uint8_t>& alpha, std::float_t margin, std::uint32_t max_vertices) {
  return fit_impostor_hull(alpha, size, size, cells, 0.42f, margin, max_vertices);
}

// Whether the point is inside the convex polygon, whichever way it winds.
static auto contains(const std::vector<sbx::math::vector2>& polygon, std::float_t x, std::float_t y) -> bool {
  auto positive = false;
  auto negative = false;

  for (auto index = std::size_t{0u}; index < polygon.size(); ++index) {
    const auto& a = polygon[index];
    const auto& b = polygon[(index + 1u) % polygon.size()];
    const auto side = (b.x() - a.x()) * (y - a.y()) - (b.y() - a.y()) * (x - a.x());

    positive |= side > 1e-5f;
    negative |= side < -1e-5f;
  }

  return !(positive && negative);
}

// The quad coordinates of the centre of the texel (x, y) of a view.
static auto centre_of(std::uint32_t x, std::uint32_t y) -> sbx::math::vector2 {
  const auto n = static_cast<std::float_t>(cell);

  return sbx::math::vector2{2.0f * (static_cast<std::float_t>(x) + 0.5f) / n - 1.0f, 2.0f * (static_cast<std::float_t>(y) + 0.5f) / n - 1.0f};
}

TEST(impostor_hull_test, an_empty_atlas_has_no_hull) {
  EXPECT_TRUE(fit(blank_atlas(), 0.0f, 8u).empty());
}

TEST(impostor_hull_test, inconsistent_sizes_have_no_hull) {
  const auto alpha = blank_atlas();

  EXPECT_TRUE(fit_impostor_hull(alpha, size, size - 8u, cells, 0.42f, 0.0f, 8u).empty());
  EXPECT_TRUE(fit_impostor_hull(alpha, size, size, 3u, 0.42f, 0.0f, 8u).empty());
  EXPECT_TRUE(fit_impostor_hull(alpha, size, size, cells, 0.42f, 0.0f, 2u).empty());
}

TEST(impostor_hull_test, a_single_texel_is_enclosed) {
  auto alpha = blank_atlas();
  set_texel(alpha, 3u, 5u, 9u, 4u);

  const auto hull = fit(alpha, 0.0f, 8u);

  ASSERT_GE(hull.size(), 3u);

  const auto centre = centre_of(9u, 4u);

  EXPECT_TRUE(contains(hull, centre.x(), centre.y()));
}

TEST(impostor_hull_test, only_the_top_rows_of_the_image_lie_on_the_negative_side) {
  // The top of the image is negative y: texel rows grow downward and map to the quad's y without a flip.
  auto alpha = blank_atlas();

  for (auto x = std::uint32_t{0u}; x < cell; ++x) {
    for (auto y = std::uint32_t{0u}; y < 4u; ++y) {
      set_texel(alpha, 0u, 0u, x, y);
    }
  }

  const auto hull = fit(alpha, 0.0f, 8u);

  ASSERT_GE(hull.size(), 3u);

  auto highest = -2.0f;

  for (const auto& point : hull) {
    highest = std::max(highest, point.y());
  }

  EXPECT_NEAR(highest, 2.0f * 4.0f / static_cast<std::float_t>(cell) - 1.0f, 1e-5f);
}

TEST(impostor_hull_test, a_tall_thin_shape_in_another_view_still_counts) {
  auto alpha = blank_atlas();

  for (auto y = std::uint32_t{0u}; y < cell; ++y) {
    set_texel(alpha, 7u, 7u, 7u, y);
  }

  const auto hull = fit(alpha, 0.0f, 8u);

  ASSERT_GE(hull.size(), 3u);

  for (auto y = std::uint32_t{0u}; y < cell; ++y) {
    const auto centre = centre_of(7u, y);

    EXPECT_TRUE(contains(hull, centre.x(), centre.y()));
  }
}

TEST(impostor_hull_test, the_hull_holds_every_opaque_texel_within_the_vertex_limit) {
  auto alpha = blank_atlas();
  auto state = std::uint32_t{12345u};
  auto opaque = std::vector<std::pair<std::uint32_t, std::uint32_t>>{};

  // A scatter of texels in a lopsided blob over several views.
  for (auto index = 0u; index < 400u; ++index) {
    state = state * 1664525u + 1013904223u;
    const auto x = (state >> 8u) % 11u + 2u;
    state = state * 1664525u + 1013904223u;
    const auto y = (state >> 8u) % (x + 3u);

    if (y < cell) {
      set_texel(alpha, index % cells, (index / cells) % cells, x, y);
      opaque.emplace_back(x, y);
    }
  }

  const auto hull = fit(alpha, 0.5f, 6u);

  ASSERT_GE(hull.size(), 3u);
  EXPECT_LE(hull.size(), 6u);

  for (const auto& [x, y] : opaque) {
    const auto centre = centre_of(x, y);

    EXPECT_TRUE(contains(hull, centre.x(), centre.y())) << "texel " << x << ", " << y;
  }
}

TEST(impostor_hull_test, the_margin_grows_the_hull_and_never_past_the_quad) {
  auto alpha = blank_atlas();
  set_texel(alpha, 0u, 0u, 0u, 0u);

  const auto tight = fit(alpha, 0.0f, 8u);
  const auto grown = fit(alpha, 3.0f, 8u);

  ASSERT_GE(tight.size(), 3u);
  ASSERT_GE(grown.size(), 3u);

  for (const auto& point : grown) {
    EXPECT_GE(point.x(), -1.0f - 1e-5f);
    EXPECT_LE(point.x(), 1.0f + 1e-5f);
    EXPECT_GE(point.y(), -1.0f - 1e-5f);
    EXPECT_LE(point.y(), 1.0f + 1e-5f);
  }

  const auto centre = centre_of(2u, 2u);

  EXPECT_FALSE(contains(tight, centre.x(), centre.y()));
  EXPECT_TRUE(contains(grown, centre.x(), centre.y()));
}
