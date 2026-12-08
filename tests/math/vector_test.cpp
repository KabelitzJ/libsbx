// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>

#include <gtest/gtest.h>

#include <fmt/format.h>

#include <yaml-cpp/yaml.h>

#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/angle.hpp>

using namespace sbx::math;

static_assert(vector<vector2>);
static_assert(vector<vector3i>);
static_assert(vector<vector4>);
static_assert(vector<basic_vector<5u, std::float_t>>);
static_assert(!vector<std::float_t>);
static_assert(!vector<degree>);

static_assert(std::is_same_v<decltype(vector2{} + vector2{}), vector2>);
static_assert(std::is_same_v<decltype(vector3{} - vector3{}), vector3>);
static_assert(std::is_same_v<decltype(vector4{} * 2.0f), vector4>);
static_assert(std::is_same_v<decltype(2.0f * vector4{}), vector4>);
static_assert(std::is_same_v<decltype(-vector2{}), vector2>);
static_assert(std::is_same_v<decltype(vector3{} / 2.0f), vector3>);
static_assert(std::is_same_v<decltype(vector3{} * degree{1.0f}), vector3>);
static_assert(std::is_same_v<decltype(vector3::normalized(vector3{})), vector3>);
static_assert(std::is_same_v<decltype(vector2::normalized(vector2{})), vector2>);
static_assert(std::is_same_v<decltype(vector4::min(vector4{}, vector4{})), vector4>);
static_assert(std::is_same_v<decltype(vector3i::abs(vector3i{})), vector3i>);
static_assert(std::is_same_v<decltype(std::declval<vector3&>() += vector3{}), vector3&>);
static_assert(std::is_same_v<decltype(std::declval<vector2&>().normalize()), vector2&>);

static_assert(vector3::up == vector3{0.0f, 1.0f, 0.0f});
static_assert(vector3::forward == vector3{0.0f, 0.0f, -1.0f});
static_assert((vector3{1.0f, 2.0f, 3.0f} + vector3{1.0f, 1.0f, 1.0f}) == vector3{2.0f, 3.0f, 4.0f});
static_assert(vector3::dot(vector3{1.0f, 2.0f, 3.0f}, vector3{4.0f, 5.0f, 6.0f}) == 32.0f);

template<typename Vector>
class vector_typed_test : public ::testing::Test { };

using vector_types = ::testing::Types<vector2, vector3, vector4, basic_vector<5u, std::float_t>>;
TYPED_TEST_SUITE(vector_typed_test, vector_types);

template<typename Vector>
auto iota_vector(std::float_t start) -> Vector {
  auto result = Vector{};

  for (auto i = std::size_t{0u}; i < Vector::size; ++i) {
    result[i] = start + static_cast<std::float_t>(i);
  }

  return result;
}

TYPED_TEST(vector_typed_test, arithmetic_is_component_wise) {
  const auto lhs = iota_vector<TypeParam>(1.0f);
  const auto rhs = iota_vector<TypeParam>(10.0f);

  const auto sum = lhs + rhs;
  const auto difference = rhs - lhs;
  const auto product = lhs * rhs;
  const auto quotient = rhs / lhs;
  const auto scaled = lhs * 3.0f;
  const auto scaled_left = 3.0f * lhs;
  const auto halved = lhs / 2.0f;
  const auto negated = -lhs;

  for (auto i = std::size_t{0u}; i < TypeParam::size; ++i) {
    EXPECT_FLOAT_EQ(sum[i], lhs[i] + rhs[i]);
    EXPECT_FLOAT_EQ(difference[i], 9.0f);
    EXPECT_FLOAT_EQ(product[i], lhs[i] * rhs[i]);
    EXPECT_FLOAT_EQ(quotient[i], rhs[i] / lhs[i]);
    EXPECT_FLOAT_EQ(scaled[i], lhs[i] * 3.0f);
    EXPECT_FLOAT_EQ(scaled_left[i], lhs[i] * 3.0f);
    EXPECT_FLOAT_EQ(halved[i], lhs[i] / 2.0f);
    EXPECT_FLOAT_EQ(negated[i], -lhs[i]);
  }
}

TYPED_TEST(vector_typed_test, compound_assignment_chains_on_the_derived_type) {
  auto vector = iota_vector<TypeParam>(1.0f);

  (vector += iota_vector<TypeParam>(1.0f)) *= 2.0f;

  for (auto i = std::size_t{0u}; i < TypeParam::size; ++i) {
    EXPECT_FLOAT_EQ(vector[i], 4.0f * (1.0f + static_cast<std::float_t>(i)));
  }
}

TYPED_TEST(vector_typed_test, dot_length_and_distance_agree) {
  const auto lhs = iota_vector<TypeParam>(1.0f);
  const auto rhs = iota_vector<TypeParam>(-2.0f);

  auto expected_dot = 0.0f;

  for (auto i = std::size_t{0u}; i < TypeParam::size; ++i) {
    expected_dot += lhs[i] * rhs[i];
  }

  EXPECT_FLOAT_EQ(TypeParam::dot(lhs, rhs), expected_dot);
  EXPECT_FLOAT_EQ(lhs.length_squared(), TypeParam::dot(lhs, lhs));
  EXPECT_FLOAT_EQ(TypeParam::distance_squared(lhs, rhs), (lhs - rhs).length_squared());
  EXPECT_FLOAT_EQ(TypeParam::distance(lhs, rhs), (lhs - rhs).length());
}

TYPED_TEST(vector_typed_test, normalized_has_unit_length_and_keeps_the_direction) {
  const auto vector = iota_vector<TypeParam>(1.0f);

  const auto normalized = TypeParam::normalized(vector);

  EXPECT_NEAR(normalized.length(), 1.0f, 1e-6f);
  EXPECT_NEAR(TypeParam::dot(normalized, vector), vector.length(), 1e-4f);
}

TYPED_TEST(vector_typed_test, min_max_abs_and_lerp_are_component_wise) {
  const auto lhs = iota_vector<TypeParam>(-1.0f);
  const auto rhs = -iota_vector<TypeParam>(-1.0f);

  const auto minimum = TypeParam::min(lhs, rhs);
  const auto maximum = TypeParam::max(lhs, rhs);
  const auto absolute = TypeParam::abs(lhs);
  const auto halfway = TypeParam::lerp(lhs, rhs, 0.5f);

  for (auto i = std::size_t{0u}; i < TypeParam::size; ++i) {
    EXPECT_FLOAT_EQ(minimum[i], std::min(lhs[i], rhs[i]));
    EXPECT_FLOAT_EQ(maximum[i], std::max(lhs[i], rhs[i]));
    EXPECT_FLOAT_EQ(absolute[i], std::abs(lhs[i]));
    EXPECT_FLOAT_EQ(halfway[i], 0.0f);
  }

  EXPECT_FLOAT_EQ(TypeParam::min(lhs), lhs[0]);
  EXPECT_FLOAT_EQ(TypeParam::max(lhs), lhs[TypeParam::size - 1u]);
}

TYPED_TEST(vector_typed_test, equal_vectors_hash_equally) {
  const auto hasher = std::hash<TypeParam>{};

  EXPECT_EQ(hasher(iota_vector<TypeParam>(1.0f)), hasher(iota_vector<TypeParam>(1.0f)));
  EXPECT_NE(hasher(iota_vector<TypeParam>(1.0f)), hasher(iota_vector<TypeParam>(2.0f)));
}

TEST(vector_test, reflect_mirrors_across_the_normal_for_every_size) {
  const auto reflected2 = vector2::reflect(vector2{1.0f, -1.0f}, vector2{0.0f, 1.0f});
  const auto reflected4 = vector4::reflect(vector4{1.0f, -1.0f, 2.0f, 0.0f}, vector4{0.0f, 1.0f, 0.0f, 0.0f});

  EXPECT_FLOAT_EQ(reflected2.x(), 1.0f);
  EXPECT_FLOAT_EQ(reflected2.y(), 1.0f);
  EXPECT_FLOAT_EQ(reflected4.y(), 1.0f);
  EXPECT_FLOAT_EQ(reflected4.z(), 2.0f);
}

TEST(vector_test, vector_can_be_scaled_by_an_angle_value) {
  const auto scaled = vector2{1.0f, 2.0f} * degree{3.0f};

  EXPECT_FLOAT_EQ(scaled.x(), 3.0f);
  EXPECT_FLOAT_EQ(scaled.y(), 6.0f);
}

TEST(vector_test, mixed_scalar_component_constructors) {
  const auto vector = vector2{1, 2.5f};

  EXPECT_FLOAT_EQ(vector.x(), 1.0f);
  EXPECT_FLOAT_EQ(vector.y(), 2.5f);
}

TEST(vector_test, unordered_set_of_vectors_finds_inserted_values) {
  auto set = std::unordered_set<vector3i>{};

  set.insert(vector3i{1, 2, 3});
  set.insert(vector3i{1, 2, 3});
  set.insert(vector3i{3, 2, 1});

  EXPECT_EQ(set.size(), 2u);
  EXPECT_TRUE(set.contains(vector3i{3, 2, 1}));
}

TEST(vector_test, format_prints_components_in_brackets) {
  EXPECT_EQ(fmt::format("{}", vector2{1.0f, 2.5f}), "[1.00, 2.50]");
  EXPECT_EQ(fmt::format("{}", vector3i{1, -2, 3}), "[1, -2, 3]");
  EXPECT_EQ(fmt::format("{}", vector4{0.0f, 1.0f, 2.0f, 3.0f}), "[0.00, 1.00, 2.00, 3.00]");
}

TEST(vector_test, yaml_round_trips_every_size) {
  const auto two = vector2{1.5f, -2.0f};
  const auto three = vector3i{1, 2, 3};
  const auto four = vector4{1.0f, 2.0f, 3.0f, 4.0f};

  auto node = YAML::Node{};
  node["two"] = two;
  node["three"] = three;
  node["four"] = four;

  const auto parsed = YAML::Load(YAML::Dump(node));

  EXPECT_EQ(parsed["two"].as<vector2>(), two);
  EXPECT_EQ(parsed["three"].as<vector3i>(), three);
  EXPECT_EQ(parsed["four"].as<vector4>(), four);
  EXPECT_FLOAT_EQ(parsed["three"]["z"].as<std::float_t>(), 3.0f);
}

TEST(vector_test, yaml_emitter_writes_a_flow_map) {
  auto emitter = YAML::Emitter{};

  emitter << vector3{1.0f, 2.0f, 3.0f};

  EXPECT_EQ(std::string{emitter.c_str()}, "{x: 1, y: 2, z: 3}");
}

TEST(vector_test, orthogonal_is_perpendicular_and_unit_length) {
  const auto inputs = std::array{vector3::right, vector3::up, vector3::backward, vector3{1.0f, 2.0f, 3.0f}, vector3{-0.3f, 0.0f, 0.9f}};

  for (const auto& input : inputs) {
    const auto perpendicular = vector3::orthogonal(input);

    EXPECT_NEAR(vector3::dot(perpendicular, input), 0.0f, 1e-5f);
    EXPECT_NEAR(perpendicular.length(), 1.0f, 1e-5f);
  }
}

TEST(vector_test, equality_is_exact_and_agrees_with_the_hash) {
  const auto a = vector3{1e-8f, 0.0f, 0.0f};
  const auto b = vector3::zero;

  EXPECT_FALSE(a == b);
  EXPECT_TRUE(a != b);
  EXPECT_TRUE((vector3{0.5f, 1.0f, 2.0f} == vector3{0.5f, 1.0f, 2.0f}));

  const auto hasher = std::hash<vector3>{};

  for (const auto& value : std::array{vector3{1.0f, 2.0f, 3.0f}, vector3{-0.0f, 0.0f, 0.0f}, vector3{1e-8f, 0.0f, 0.0f}}) {
    const auto copy = value;

    EXPECT_TRUE(copy == value);
    EXPECT_EQ(hasher(copy), hasher(value));
  }
}

TEST(vector_test, is_equal_uses_a_relative_tolerance) {
  EXPECT_TRUE(is_equal(vector3{1000.0f, 0.0f, 0.0f}, vector3{1000.001f, 0.0f, 0.0f}));
  EXPECT_FALSE(is_equal(vector3{1000.0f, 0.0f, 0.0f}, vector3{1000.1f, 0.0f, 0.0f}));
  EXPECT_TRUE(is_equal(vector2{0.0f, 0.0f}, vector2{0.000001f, -0.000001f}));
  EXPECT_FALSE(is_equal(vector2{0.0f, 0.0f}, vector2{0.0001f, 0.0f}));
  EXPECT_TRUE(is_zero(vector4{0.000001f, 0.0f, -0.000001f, 0.0f}));
  EXPECT_FALSE(is_zero(vector4{0.001f, 0.0f, 0.0f, 0.0f}));
}

TEST(vector_test, scalar_is_equal_uses_a_relative_tolerance) {
  EXPECT_TRUE(is_equal(1.0f, 1.0f + 1e-6f));
  EXPECT_FALSE(is_equal(1.0f, 1.0f + 1e-4f));
  EXPECT_TRUE(is_equal(1e6f, 1e6f + 1.0f));
  EXPECT_TRUE(is_equal(std::numeric_limits<std::float_t>::infinity(), std::numeric_limits<std::float_t>::infinity()));
  EXPECT_TRUE(is_zero(-0.000009f));
  EXPECT_FALSE(is_zero(0.00002f));
}

TEST(vector_test, tiny_vectors_still_normalize_to_unit_length) {
  const auto tiny = vector3{1e-5f, 2e-5f, 0.0f};

  const auto normalized = vector3::normalized(tiny);

  EXPECT_NEAR(normalized.length(), 1.0f, 1e-5f);
  EXPECT_NEAR(normalized.y(), 2.0f / std::sqrt(5.0f), 1e-5f);
}

TEST(vector_test, normalizing_the_zero_vector_gives_zero) {
  EXPECT_EQ(vector3::normalized(vector3::zero), vector3::zero);
  EXPECT_EQ(vector2::normalized(vector2::zero), vector2::zero);
}

TEST(vector_test, exact_comparison_mode_disables_the_tolerance) {
  EXPECT_FALSE(is_equal<comparison::exact>(1.0f, 1.0f + 1e-6f));
  EXPECT_TRUE(is_equal<comparison::exact>(1.0f, 1.0f));
  EXPECT_FALSE(is_zero<comparison::exact>(1e-9f));
  EXPECT_TRUE(is_zero<comparison::exact>(-0.0f));
  EXPECT_FALSE(is_equal<comparison::exact>(vector3{1.0f, 2.0f, 3.0f}, vector3{1.0f, 2.0f, 3.0000002f}));
  EXPECT_TRUE(is_equal<comparison::approximate>(vector3{1.0f, 2.0f, 3.0f}, vector3{1.0f, 2.0f, 3.0000002f}));
  EXPECT_FALSE(is_zero<comparison::exact>(vector2{0.0f, 1e-9f}));
  EXPECT_TRUE(is_zero(vector2{0.0f, 1e-9f}));
}

TEST(vector_test, integral_comparisons_are_always_exact) {
  EXPECT_TRUE(is_equal(3, 3));
  EXPECT_FALSE(is_equal(3, 4));
  EXPECT_TRUE(is_zero(0));
  EXPECT_TRUE(is_equal(vector3i{1, 2, 3}, vector3i{1, 2, 3}));
  EXPECT_FALSE(is_zero(vector2i{0, 1}));
}

static_assert(!std::is_convertible_v<std::float_t, vector3>);
static_assert(std::is_constructible_v<vector3, std::float_t>);
static_assert(!std::is_convertible_v<std::float_t, vector2>);
static_assert(!std::is_convertible_v<vector4, vector3>);
static_assert(std::is_constructible_v<vector3, vector4>);
static_assert(!std::is_convertible_v<vector3, vector2>);
static_assert(std::is_constructible_v<vector2, vector3>);
static_assert(std::is_convertible_v<vector3i, vector3>);
static_assert(std::is_nothrow_default_constructible_v<vector3>);
static_assert(std::is_trivially_copyable_v<vector4>);
static_assert(sizeof(vector3) == 3u * sizeof(std::float_t));
static_assert(sizeof(vector4) == 4u * sizeof(std::float_t));

TEST(vector_test, default_construction_is_zero) {
  EXPECT_EQ(vector2{}, vector2::zero);
  EXPECT_EQ(vector3{}, vector3::zero);
  EXPECT_EQ(vector4{}, vector4::zero);
}

TEST(vector_test, explicit_narrowing_keeps_the_leading_components) {
  const auto from_four = vector3{vector4{1.0f, 2.0f, 3.0f, 4.0f}};
  const auto from_three = vector2{vector3{5.0f, 6.0f, 7.0f}};
  const auto splat = vector3{2.5f};

  EXPECT_EQ(from_four, (vector3{1.0f, 2.0f, 3.0f}));
  EXPECT_EQ(from_three, (vector2{5.0f, 6.0f}));
  EXPECT_EQ(splat, (vector3{2.5f, 2.5f, 2.5f}));
  EXPECT_EQ(static_cast<vector3>(vector4{1.0f, 2.0f, 3.0f, 4.0f}), (vector3{1.0f, 2.0f, 3.0f}));
}

static_assert(!std::is_convertible_v<vector3, vector4>);
static_assert(!std::is_constructible_v<vector4, vector3>);
static_assert(!std::is_constructible_v<vector4, vector2>);
static_assert(std::is_constructible_v<vector4, vector3, std::float_t>);
static_assert(std::is_constructible_v<vector4, vector2, std::float_t, std::float_t>);

TEST(vector_test, widening_to_vector4_states_w) {
  const auto point = vector4{vector3{1.0f, 2.0f, 3.0f}, 1.0f};
  const auto direction = vector4{vector2{1.0f, 2.0f}, 3.0f, 0.0f};

  EXPECT_EQ(point, (vector4{1.0f, 2.0f, 3.0f, 1.0f}));
  EXPECT_EQ(direction, (vector4{1.0f, 2.0f, 3.0f, 0.0f}));
}
