// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_MATH_RANDOM_HPP_
#define LIBSBX_MATH_RANDOM_HPP_

#include <algorithm>
#include <cmath>
#include <random>
#include <ranges>
#include <concepts>
#include <limits>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/traits.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/color.hpp>

namespace sbx::math {

/** @brief A per-thread 64-bit Mersenne Twister random number generator, each seeded with 256 bits from std::random_device by default. */
class random {

public:

  using generator_type = std::mt19937_64;

  random() = delete;

  /**
   * @brief Draws a uniformly distributed value in [min, max].
   *
   * @tparam Type A numeric (non-bool integral or floating-point) type.
   *
   * @param min The lower bound. Defaults to Type's lowest value.
   * @param max The upper bound. Defaults to Type's highest value.
   *
   * @return The drawn value.
   */
  template<numeric Type>
  static auto next(Type min = limit_traits<Type>::min(), Type max = limit_traits<Type>::max()) -> Type {
    using distribution_type = std::conditional_t<std::floating_point<Type>, std::uniform_real_distribution<Type>, std::uniform_int_distribution<Type>>;

    if (min > max) {
      std::swap(min, max);
    }

    // uniform_real_distribution requires max - min to be finite; for wider ranges draw over the halved range and double the result.
    if constexpr (std::floating_point<Type>) {
      if (!std::isfinite(max - min)) {
        auto distribution = distribution_type{min / Type{2}, max / Type{2}};

        return Type{2} * distribution(_generator());
      }
    }

    auto distribution = distribution_type{min, max};

    return distribution(_generator());
  }

  /** @brief Reseeds the calling thread's generator. */
  template<integral Seed>
  static auto seed(const Seed seed) -> void {
    _generator().seed(static_cast<generator_type::result_type>(seed));
  }

private:

  static auto _generator() -> generator_type& {
    thread_local auto generator = _make_seeded_generator();

    return generator;
  }

  static auto _make_seeded_generator() -> generator_type {
    auto device = std::random_device{};
    auto sequence = std::seed_seq{device(), device(), device(), device(), device(), device(), device(), device()};

    return generator_type{sequence};
  }

}; // struct random

/** @brief Shuffles range in place (Fisher-Yates). */
template<std::ranges::random_access_range Range>
auto shuffle_range(Range& range) -> void {
  for (auto i = std::ranges::size(range); i > 1u; --i) {
    const auto j = sbx::math::random::next<std::size_t>(0u, i - 1u);

    std::swap(range[i - 1u], range[j]);
  }
}

/**
 * @brief Picks a uniformly random element from range.
 *
 * @tparam Range A sized range type.
 *
 * @param range The range to pick from; must not be empty.
 *
 * @return A copy of the picked element.
 */
template<std::ranges::sized_range Range>
auto random_element(const Range& range) -> std::ranges::range_value_t<Range> {
  const auto size = static_cast<std::ranges::range_difference_t<Range>>(std::ranges::size(range));
  const auto index = random::next<std::ranges::range_difference_t<Range>>(0, size - 1);

  return *std::next(std::begin(range), index);
}

/** @return A uniformly random point within a disc of radius around center. */
template<scalar Type>
auto random_point_in_circle(const basic_vector2<Type>& center, const Type radius) -> basic_vector2<Type> {
  const auto r = radius * std::sqrt(random::next<Type>(Type{0}, Type{1}));
  const auto theta = random::next<Type>(Type{0}, Type{2} * std::numbers::pi_v<Type>);

  return center + basic_vector2<Type>{r * std::cos(theta), r * std::sin(theta)};
}

/** @return A uniformly random point on the circumference of a circle of radius around center. */
template<scalar Type>
auto random_point_on_circle(const basic_vector2<Type>& center, const Type radius) -> basic_vector2<Type> {
  const auto theta = random::next<Type>(Type{0}, Type{2} * std::numbers::pi_v<Type>);

  return center + basic_vector2<Type>{radius * std::cos(theta), radius * std::sin(theta)};
}

/** @return A uniformly random point within a ball of radius around center; the polar angle is drawn via its cosine, so points don't cluster at the poles. */
template<scalar Type>
auto random_point_in_sphere(const basic_vector3<Type>& center, const Type radius) -> basic_vector3<Type> {
  const auto r = radius * std::cbrt(random::next<Type>(Type{0}, Type{1}));
  const auto theta = random::next<Type>(Type{0}, Type{2} * std::numbers::pi_v<Type>);
  const auto cos_phi = random::next<Type>(Type{-1}, Type{1});
  const auto sin_phi = std::sqrt(std::max(Type{0}, Type{1} - cos_phi * cos_phi));

  const auto x = r * sin_phi * std::cos(theta);
  const auto y = r * sin_phi * std::sin(theta);
  const auto z = r * cos_phi;

  return center + basic_vector3<Type>{x, y, z};
}

/** @return An opaque-by-default random RGB color; alpha is passed through unchanged. */
auto random_color(const std::float_t alpha = 1.0f) -> color;

} // namespace sbx::math

#endif // LIBSBX_MATH_RANDOM_HPP_
