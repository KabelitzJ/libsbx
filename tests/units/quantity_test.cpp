// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <gtest/gtest.h>

#include <concepts>
#include <ratio>

#include <fmt/format.h>

#include <libsbx/units/units.hpp>

using namespace sbx::units;
using namespace sbx::units::literals;

static_assert(exponent{2, 4} == exponent{1, 2});
static_assert(exponent{1, -2} == exponent{-1, 2});
static_assert(exponent{0, 5} == exponent{});

template<typename To, typename From>
concept brace_constructible_from = requires(const From& from) { To{from}; };

template<typename Lhs, typename Rhs>
concept addable = requires(const Lhs& lhs, const Rhs& rhs) { lhs + rhs; };

template<typename Lhs, typename Rhs>
concept comparable = requires(const Lhs& lhs, const Rhs& rhs) { lhs == rhs; };

static_assert(!brace_constructible_from<meters, seconds>);
static_assert(!addable<kilometers, seconds>);
static_assert(!comparable<kilometers, seconds>);
static_assert(!addable<meters, float>);

static_assert(std::same_as<decltype(meters_per_second{10.0f} * seconds{2.0f}), meters>);
static_assert(std::same_as<decltype(meters{1.0f} * seconds{1.0f}), decltype(seconds{1.0f} * meters{1.0f})>);
static_assert(std::same_as<decltype(square_meters{1.0f} / meters{1.0f}), meters>);
static_assert(std::same_as<decltype(1.0f / seconds{1.0f})::dimension_type, derived_dimension<dimension{.time = -1}>>);

static_assert(std::convertible_to<quantity<time_dimension, int>, quantity<time_dimension, int, std::milli>>);
static_assert(!std::convertible_to<quantity<time_dimension, int, std::milli>, quantity<time_dimension, int>>);
static_assert(!std::convertible_to<quantity<length_dimension, double>, meters>);

TEST(quantity_test, velocity_times_time_yields_length) {
  EXPECT_TRUE(meters_per_second{10.0f} * seconds{2.0f} == meters{20.0f});
}

TEST(quantity_test, dimensionless_ratio_is_folded_to_a_plain_number) {
  EXPECT_FLOAT_EQ(1.0_km / 1.0_m, 1000.0f);
}

TEST(quantity_test, integer_downscaling_does_not_truncate_to_zero) {
  using integer_milliseconds = quantity<time_dimension, int, std::milli>;
  using integer_seconds = quantity<time_dimension, int>;

  EXPECT_EQ(quantity_cast<integer_seconds>(integer_milliseconds{2500}).value(), 2);
}

TEST(quantity_test, integer_addition_does_not_lose_the_finer_operand) {
  using integer_meters = quantity<length_dimension, int>;
  using integer_kilometers = quantity<length_dimension, int, std::kilo>;

  EXPECT_EQ((integer_kilometers{1} + integer_meters{1}).value(), 1001);
}

TEST(quantity_test, equality_is_symmetric_across_scales) {
  EXPECT_EQ(meters{0.1f} == centimeters{10.0f}, centimeters{10.0f} == meters{0.1f});
}

TEST(quantity_test, scalar_divided_by_time_yields_the_inverse_scale) {
  const auto frequency = 1.0f / 1.0_ms;

  EXPECT_FLOAT_EQ(frequency.value(), 1.0f);
  static_assert(std::same_as<decltype(frequency)::scale, std::kilo>);
}

TEST(quantity_test, formatter_honours_the_format_spec) {
  EXPECT_EQ(fmt::format("{:.1f}", meters{1.75f}), "1.8m");
  EXPECT_EQ(fmt::format("{}", meters{1.25f}), "1.25m");
  EXPECT_EQ(fmt::format("{}", quantity<time_dimension, int, std::milli>{42}), "42ms");
}
