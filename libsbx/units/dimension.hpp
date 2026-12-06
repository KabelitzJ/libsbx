// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_UNITS_DIMENSION_HPP_
#define LIBSBX_UNITS_DIMENSION_HPP_

#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <type_traits>

namespace sbx::units {

/**
 * @brief A rational exponent of an SI base unit, always stored reduced with the sign in the numerator.
 *
 * @note Reduction is what makes exponent (and dimension) equality meaningful: exponent{2, 4} == exponent{1, 2}.
 */
struct exponent {

  std::int32_t num;
  std::int32_t den;

  /**
   * @brief Constructs the reduced exponent numerator/denominator.
   *
   * @param numerator The exponent's numerator.
   * @param denominator The exponent's denominator, must not be zero.
   */
  consteval exponent(const std::int32_t numerator = 0, const std::int32_t denominator = 1)
  : num{(denominator < 0 ? -numerator : numerator) / std::gcd(numerator, denominator)},
    den{std::abs(denominator) / std::gcd(numerator, denominator)} { }

  /**
   * @brief Compares two exponents for equality.
   *
   * @param other The exponent to compare with.
   *
   * @return Whether both exponents are equal.
   */
  constexpr auto operator==(const exponent& other) const noexcept -> bool = default;

  /**
   * @brief Adds two exponents.
   *
   * @param lhs The left-hand exponent.
   * @param rhs The right-hand exponent.
   *
   * @return The reduced sum.
   */
  friend consteval auto operator+(const exponent& lhs, const exponent& rhs) -> exponent {
    return exponent{lhs.num * rhs.den + rhs.num * lhs.den, lhs.den * rhs.den};
  }

  /**
   * @brief Subtracts two exponents.
   *
   * @param lhs The left-hand exponent.
   * @param rhs The right-hand exponent.
   *
   * @return The reduced difference.
   */
  friend consteval auto operator-(const exponent& lhs, const exponent& rhs) -> exponent {
    return exponent{lhs.num * rhs.den - rhs.num * lhs.den, lhs.den * rhs.den};
  }

}; // struct exponent

/** @brief An SI dimension: the exponent of each of the seven SI base units. */
struct dimension {

  exponent length{};
  exponent mass{};
  exponent time{};
  exponent current{};
  exponent temperature{};
  exponent amount{};
  exponent luminosity{};

  /**
   * @brief Compares two dimensions for equality.
   *
   * @param other The dimension to compare with.
   *
   * @return Whether every exponent of both dimensions is equal.
   */
  constexpr auto operator==(const dimension& other) const noexcept -> bool = default;

  /**
   * @brief The dimension of a product of two quantities.
   *
   * @param lhs The left-hand dimension.
   * @param rhs The right-hand dimension.
   *
   * @return Each exponent of lhs and rhs added together.
   */
  friend consteval auto operator*(const dimension& lhs, const dimension& rhs) -> dimension {
    return dimension{lhs.length + rhs.length, lhs.mass + rhs.mass, lhs.time + rhs.time, lhs.current + rhs.current, lhs.temperature + rhs.temperature, lhs.amount + rhs.amount, lhs.luminosity + rhs.luminosity};
  }

  /**
   * @brief The dimension of a quotient of two quantities.
   *
   * @param lhs The left-hand (numerator) dimension.
   * @param rhs The right-hand (denominator) dimension.
   *
   * @return Each exponent of rhs subtracted from lhs.
   */
  friend consteval auto operator/(const dimension& lhs, const dimension& rhs) -> dimension {
    return dimension{lhs.length - rhs.length, lhs.mass - rhs.mass, lhs.time - rhs.time, lhs.current - rhs.current, lhs.temperature - rhs.temperature, lhs.amount - rhs.amount, lhs.luminosity - rhs.luminosity};
  }

}; // struct dimension

/**
 * @brief A dimension tag type: names a dimension value so that compiler diagnostics and debuggers show e.g. "length_dimension" instead of raw exponents.
 *
 * @tparam Type The type to check.
 */
template<typename Type>
concept dimension_tag = requires { { Type::value } -> std::same_as<const dimension&>; };

/** @brief The dimension of a pure number. */
struct dimensionless {
  static constexpr auto value = dimension{};
}; // struct dimensionless

/** @brief The length dimension (metre). */
struct length_dimension {
  static constexpr auto value = dimension{.length = 1};
}; // struct length_dimension

/** @brief The mass dimension (kilogram). */
struct mass_dimension {
  static constexpr auto value = dimension{.mass = 1};
}; // struct mass_dimension

/** @brief The time dimension (second). */
struct time_dimension {
  static constexpr auto value = dimension{.time = 1};
}; // struct time_dimension

/** @brief The electric current dimension (ampere). */
struct current_dimension {
  static constexpr auto value = dimension{.current = 1};
}; // struct current_dimension

/** @brief The thermodynamic temperature dimension (kelvin). */
struct temperature_dimension {
  static constexpr auto value = dimension{.temperature = 1};
}; // struct temperature_dimension

/** @brief The area dimension (square metre). */
struct area_dimension {
  static constexpr auto value = length_dimension::value * length_dimension::value;
}; // struct area_dimension

/** @brief The volume dimension (cubic metre). */
struct volume_dimension {
  static constexpr auto value = area_dimension::value * length_dimension::value;
}; // struct volume_dimension

/** @brief The velocity dimension (metre per second). */
struct velocity_dimension {
  static constexpr auto value = length_dimension::value / time_dimension::value;
}; // struct velocity_dimension

/** @brief The acceleration dimension (metre per second squared). */
struct acceleration_dimension {
  static constexpr auto value = velocity_dimension::value / time_dimension::value;
}; // struct acceleration_dimension

/**
 * @brief The tag of a dimension that has no named tag. Only produced by canonical_dimension_t.
 *
 * @tparam Value The dimension's exponents.
 */
template<dimension Value>
struct derived_dimension {
  static constexpr auto value = Value;
}; // struct derived_dimension

namespace detail {

/**
 * @brief Finds the first of Named whose value equals Value, falling back to derived_dimension<Value>.
 *
 * @tparam Value The dimension to find.
 * @tparam Named The named dimension tags to search.
 */
template<dimension Value, dimension_tag... Named>
struct find_dimension {
  using type = derived_dimension<Value>;
}; // struct find_dimension

/**
 * @brief See find_dimension.
 *
 * @tparam Value The dimension to find.
 * @tparam First The named dimension tag checked first.
 * @tparam Rest The remaining named dimension tags.
 */
template<dimension Value, dimension_tag First, dimension_tag... Rest>
struct find_dimension<Value, First, Rest...> : std::conditional_t<First::value == Value, std::type_identity<First>, find_dimension<Value, Rest...>> { }; // struct find_dimension

} // namespace detail

/**
 * @brief The one tag type for a dimension value: its named tag (length_dimension, velocity_dimension, ...) if one exists, otherwise derived_dimension<Value>.
 *
 * @tparam Value The dimension's exponents.
 *
 * @note Every quantity operation goes through this alias, so the same physical dimension always resolves to the same type regardless of operand order (velocity * time is exactly length_dimension). A new named dimension needs a tag struct above and an entry in this list.
 */
template<dimension Value>
using canonical_dimension_t = typename detail::find_dimension<Value, dimensionless, length_dimension, mass_dimension, time_dimension, current_dimension, temperature_dimension, area_dimension, volume_dimension, velocity_dimension, acceleration_dimension>::type;

} // namespace sbx::units

#endif // LIBSBX_UNITS_DIMENSION_HPP_
