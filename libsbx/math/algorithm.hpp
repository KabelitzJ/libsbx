// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

/**
 * @file libsbx/math/algorithm.hpp
 *
 * @brief Generic constexpr math algorithms for floating-point types.
 *
 * @ingroup libsbx-math
 */

#ifndef LIBSBX_MATH_ALGORITHM_HPP_
#define LIBSBX_MATH_ALGORITHM_HPP_

#include <cmath>
#include <cstdint>
#include <limits>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/constants.hpp>

namespace sbx::math {

/**
 * @brief Linearly interpolates between two values. Computes `x * (1 - a) + y * a`.
 *
 * @tparam Type Floating-point type.
 *
 * @param x Start value.
 * @param y End value.
 * @param a Interpolation factor.
 *
 * @return Interpolated value.
 */
template<floating_point Type>
inline constexpr auto mix(const Type x, const Type y, const Type a) -> Type;

/**
 * @brief Computes the absolute value. Forwards to `std::abs`.
 *
 * @tparam Type Floating-point type.
 *
 * @param value Input value.
 *
 * @return Absolute value of the input.
 */
template<floating_point Type>
inline constexpr auto abs(const Type value) -> Type;

/**
 * @brief Computes the square root via Newton iteration (Heron's method), capped at 64 iterations as a termination safeguard against floating-point oscillation near the root — the loop otherwise exits as soon as an iteration stops changing the result.
 *
 * @tparam Type Floating-point type.
 *
 * @param value Input value.
 *
 * @return The square root of value; `quiet_NaN()` for value < 0. value itself is returned unchanged for 0 (either sign) and positive infinity, matching `std::sqrt`.
 */
template<floating_point Type>
inline constexpr auto sqrt(const Type value) -> Type;

/**
 * @brief How is_equal() and is_zero() compare values.
 */
enum class comparison : std::uint8_t {
  exact,
  approximate
}; // enum class comparison

/**
 * @brief Checks whether two values are equal.
 *
 * With comparison::approximate, floating-point values may differ by less than max(comparison_epsilon_v * |lhs|, comparison_epsilon_v), like Godot's Math::is_equal_approx(); with comparison::exact, and always for integral types, they must compare equal.
 *
 * @tparam Mode How to compare; approximate by default.
 * @tparam Type Scalar type.
 *
 * @param lhs First value.
 * @param rhs Second value.
 *
 * @return Whether lhs and rhs are equal under Mode.
 */
template<comparison Mode = comparison::approximate, scalar Type>
[[nodiscard]] inline constexpr auto is_equal(const Type lhs, const Type rhs) noexcept -> bool;

/**
 * @brief Checks whether a value is zero.
 *
 * With comparison::approximate, a floating-point value only has to be below comparison_epsilon_v in magnitude, like Godot's Math::is_zero_approx(); with comparison::exact, and always for integral types, it must compare equal to zero.
 *
 * @tparam Mode How to compare; approximate by default.
 * @tparam Type Scalar type.
 *
 * @param value The value to check.
 *
 * @return Whether value is zero under Mode.
 */
template<comparison Mode = comparison::approximate, scalar Type>
[[nodiscard]] inline constexpr auto is_zero(const Type value) noexcept -> bool;

} // namespace sbx::math

#include <libsbx/math/algorithm.ipp>

#endif // LIBSBX_MATH_ALGORITHM_HPP_
