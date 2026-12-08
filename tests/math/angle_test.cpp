// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <cmath>
#include <type_traits>

#include <gtest/gtest.h>

#include <libsbx/math/angle.hpp>
#include <libsbx/math/constants.hpp>

using namespace sbx::math;
using namespace sbx::math::literals;

TEST(angle_test, degree_to_radian_conversion_matches_known_values) {
  EXPECT_NEAR(to_radians(degree{180.0f}).value(), pi_v<std::float_t>, 1e-4f);
  EXPECT_NEAR(to_radians(degree{360.0f}).value(), two_pi_v<std::float_t>, 1e-4f);
  EXPECT_NEAR(to_degrees(radian{pi_v<std::float_t>}).value(), 180.0f, 1e-3f);
}

TEST(angle_test, angle_constructed_from_degree_and_radian_agree) {
  const auto from_degree = angle{degree{180.0f}};
  const auto from_radian = angle{radian{pi_v<std::float_t>}};

  EXPECT_NEAR(from_degree.to_radians().value(), from_radian.to_radians().value(), 1e-4f);
}

TEST(angle_test, trigonometric_functions_match_known_values) {
  EXPECT_NEAR(sin(degree{90.0f}), 1.0f, 1e-4f);
  EXPECT_NEAR(sin(degree{0.0f}), 0.0f, 1e-4f);
  EXPECT_NEAR(cos(degree{0.0f}), 1.0f, 1e-4f);
  EXPECT_NEAR(cos(degree{180.0f}), -1.0f, 1e-4f);
  EXPECT_NEAR(tan(angle{degree{45.0f}}), 1.0f, 1e-3f);
}

TEST(angle_test, angle_addition_and_subtraction) {
  auto sum = angle{degree{30.0f}} + degree{60.0f};
  EXPECT_NEAR(sum.to_degrees().value(), 90.0f, 1e-3f);

  auto difference = angle{degree{90.0f}} - degree{30.0f};
  EXPECT_NEAR(difference.to_degrees().value(), 60.0f, 1e-3f);
}

TEST(angle_test, degree_clamp_respects_bounds) {
  const auto below = clamp(degree{-10.0f}, degree{0.0f}, degree{360.0f});
  const auto above = clamp(degree{500.0f}, degree{0.0f}, degree{360.0f});
  const auto inside = clamp(degree{45.0f}, degree{0.0f}, degree{360.0f});

  EXPECT_FLOAT_EQ(below.value(), 0.0f);
  EXPECT_FLOAT_EQ(above.value(), 360.0f);
  EXPECT_FLOAT_EQ(inside.value(), 45.0f);
}

TEST(angle_test, user_defined_literals_construct_expected_values) {
  EXPECT_FLOAT_EQ((90.0_deg).value(), 90.0f);
  EXPECT_NEAR((1.0_rad).value(), 1.0f, 1e-6f);
}

static_assert(std::is_same_v<degree, basic_unit_angle<std::float_t, angle_unit::degree>>);
static_assert(std::is_same_v<radian, basic_unit_angle<std::float_t, angle_unit::radian>>);
static_assert(!std::is_convertible_v<degree, radian>);
static_assert(!std::is_convertible_v<radian, degree>);
static_assert(std::is_convertible_v<degree, angle>);
static_assert(std::is_convertible_v<radian, angle>);
static_assert(std::is_same_v<decltype(degree{1.0f} + degree{2.0f}), degree>);
static_assert(std::is_same_v<decltype(radian{1.0f} * 2.0f), radian>);

TEST(angle_test, canonical_ranges_are_one_full_turn) {
  EXPECT_FLOAT_EQ(degree::min.value(), 0.0f);
  EXPECT_FLOAT_EQ(degree::max.value(), 360.0f);
  EXPECT_FLOAT_EQ(radian::min.value(), 0.0f);
  EXPECT_FLOAT_EQ(radian::max.value(), two_pi_v<std::float_t>);
}

TEST(angle_test, trigonometry_agrees_across_units) {
  const auto degrees = degree{30.0f};
  const auto radians = to_radians(degrees);

  EXPECT_NEAR(sin(degrees), 0.5f, 1e-6f);
  EXPECT_NEAR(sin(radians), 0.5f, 1e-6f);
  EXPECT_NEAR(cos(degrees), cos(radians), 1e-6f);
  EXPECT_NEAR(tan(degrees), tan(angle{radians}), 1e-6f);
}

TEST(angle_test, unit_arithmetic_and_comparison) {
  auto value = radian{1.0f};

  value += radian{0.5f};
  value -= radian{0.25f};
  value *= 2.0f;
  value /= 4.0f;

  EXPECT_FLOAT_EQ(value.value(), 0.625f);
  EXPECT_TRUE(radian{1.0f} < radian{2.0f});
  EXPECT_TRUE(degree{90.0f} == degree{90.0f});
  EXPECT_FLOAT_EQ(clamp(radian{7.0f}, radian::min, radian::max).value(), two_pi_v<std::float_t>);
}

TEST(angle_test, mix_interpolates_in_the_same_unit) {
  EXPECT_FLOAT_EQ(mix(degree{0.0f}, degree{90.0f}, 0.5f).value(), 45.0f);
  EXPECT_FLOAT_EQ(mix(radian{0.0f}, radian{2.0f}, 0.25f).value(), 0.5f);
  const auto mixed = mix(angle{degree{0.0f}}, angle{degree{90.0f}}, 0.5f);

  EXPECT_NEAR(mixed.to_degrees().value(), 45.0f, 1e-4f);
}

TEST(angle_test, angle_accepts_both_units_in_arithmetic) {
  auto value = angle{degree{90.0f}};

  value += radian{pi_v<std::float_t> / 2.0f};
  value -= degree{45.0f};

  EXPECT_NEAR(value.to_degrees().value(), 135.0f, 1e-3f);
  EXPECT_NEAR((angle{} + radian{1.0f} - radian{0.5f}).to_radians().value(), 0.5f, 1e-6f);
}

TEST(angle_test, double_precision_units_convert_to_float_units) {
  const auto precise = basic_degree<std::double_t>{45.0};
  const auto narrowed = degree{precise};

  EXPECT_FLOAT_EQ(narrowed.value(), 45.0f);
}

TEST(angle_test, is_equal_for_units_and_angles) {
  EXPECT_TRUE(is_equal(degree{90.0f}, degree{90.0001f}));
  EXPECT_FALSE(is_equal(degree{90.0f}, degree{90.1f}));
  EXPECT_TRUE(is_equal(angle{degree{180.0f}}, angle{radian{pi_v<std::float_t>}}));
}
