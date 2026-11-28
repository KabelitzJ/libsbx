// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

/**
 * @file libsbx/math/angle.hpp
 *
 * @brief Strongly-typed degree, radian, and unified angle types for preventing unit-mismatch bugs.
 *
 * @ingroup libsbx-math
 */

#ifndef LIBSBX_MATH_ANGLE_HPP_
#define LIBSBX_MATH_ANGLE_HPP_

#include <cmath>
#include <compare>
#include <concepts>
#include <cstdint>
#include <numbers>
#include <type_traits>

#include <libsbx/math/algorithm.hpp>
#include <libsbx/math/concepts.hpp>
#include <libsbx/math/traits.hpp>

namespace sbx::math {

/**
 * @brief The unit a basic_unit_angle is measured in.
 */
enum class angle_unit : std::uint8_t {
  degree,
  radian
}; // enum class angle_unit

/** @cond TURN_OFF_DOXYGEN */
namespace detail {

/**
 * @brief Converts an angle value between units.
 *
 * @tparam From The unit value is measured in.
 * @tparam To The unit to convert to.
 * @tparam Type Floating-point type.
 *
 * @param value The angle value.
 *
 * @return value, measured in To.
 */
template<angle_unit From, angle_unit To, floating_point Type>
constexpr auto convert_angle(const Type value) noexcept -> Type {
  if constexpr (From == To) {
    return value;
  } else if constexpr (From == angle_unit::degree) {
    return value * std::numbers::pi_v<Type> / Type{180};
  } else {
    return value * Type{180} / std::numbers::pi_v<Type>;
  }
}

} // namespace detail
/** @endcond */

/**
 * @brief Strongly-typed angle value measured in a fixed unit.
 *
 * This is a thin wrapper around a floating point storage type, enabling explicit unit usage and overload selection. Values of different units never convert into each other implicitly; go through basic_angle, to_degrees() or to_radians().
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 */
template<floating_point Type, angle_unit Unit>
class basic_unit_angle {

  template<floating_point OtherType, angle_unit OtherUnit>
  friend class basic_unit_angle;

public:

  /**
   * @brief Underlying scalar value type.
   */
  using value_type = Type;

  /**
   * @brief The unit the value is measured in.
   */
  inline static constexpr auto unit = Unit;

  /**
   * @brief Minimum canonical value used by this library: zero.
   *
   * This value is intended for clamping and range conventions used by the library.
   */
  inline static constexpr basic_unit_angle min{value_type{0}};

  /**
   * @brief Maximum canonical value used by this library: one full turn (360 degrees or two pi radians).
   *
   * This value is intended for clamping and range conventions used by the library.
   */
  inline static constexpr basic_unit_angle max{Unit == angle_unit::degree ? value_type{360} : value_type{2} * std::numbers::pi_v<value_type>};

  /**
   * @brief Constructs a value initialized to zero.
   */
  constexpr basic_unit_angle() = default;

  /**
   * @brief Constructs a value from a scalar.
   *
   * @tparam Other Scalar input type convertible to @ref value_type.
   *
   * @param value Value to store, measured in Unit.
   */
  template<scalar Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr basic_unit_angle(const Other value) noexcept;

  /**
   * @brief Constructs a value from another value of the same unit.
   *
   * @tparam Other Floating-point storage type of the source.
   *
   * @param other Source value.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr basic_unit_angle(const basic_unit_angle<Other, Unit>& other) noexcept;

  /**
   * @brief Assigns from another value of the same unit.
   *
   * @tparam Other Floating-point storage type of the source.
   *
   * @param other Source value.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator=(const basic_unit_angle<Other, Unit>& other) noexcept -> basic_unit_angle&;

  /**
   * @brief Adds another value of the same unit to this value.
   *
   * @tparam Other Floating-point storage type of the operand.
   *
   * @param rhs Right-hand side operand.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator+=(const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle&;

  /**
   * @brief Subtracts another value of the same unit from this value.
   *
   * @tparam Other Floating-point storage type of the operand.
   *
   * @param rhs Right-hand side operand.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator-=(const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle&;

  /**
   * @brief Scales this value by a floating point factor.
   *
   * @tparam Other Floating-point type convertible to @ref value_type.
   *
   * @param rhs Scale factor.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator*=(const Other rhs) noexcept -> basic_unit_angle&;

  /**
   * @brief Divides this value by a floating point factor.
   *
   * @tparam Other Floating-point type convertible to @ref value_type.
   *
   * @param rhs Divisor.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator/=(const Other rhs) noexcept -> basic_unit_angle&;

  /**
   * @brief Returns the stored value.
   *
   * @return Stored value, measured in Unit.
   */
  constexpr auto value() const noexcept -> value_type;

  /**
   * @brief Implicit conversion to the underlying scalar value.
   *
   * @return Stored value, measured in Unit.
   */
  constexpr operator value_type() const noexcept;

  /**
   * @brief Returns a pointer to the underlying stored value.
   *
   * @return Pointer to the stored value.
   */
  constexpr auto data() noexcept -> value_type*;

private:

  value_type _value{};

}; // class basic_unit_angle

/**
 * @brief Angle value measured in degrees.
 *
 * @tparam Type Floating-point storage type.
 */
template<floating_point Type>
using basic_degree = basic_unit_angle<Type, angle_unit::degree>;

/**
 * @brief Angle value measured in radians.
 *
 * @tparam Type Floating-point storage type.
 */
template<floating_point Type>
using basic_radian = basic_unit_angle<Type, angle_unit::radian>;

/**
 * @brief Default degree type using std::float_t.
 */
using degree = basic_degree<std::float_t>;

/**
 * @brief Default radian type using std::float_t.
 */
using radian = basic_radian<std::float_t>;

/**
 * @brief Equality comparison for values of the same unit.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit both values are measured in.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return True if the underlying values compare equal.
 */
template<floating_point Type, angle_unit Unit>
constexpr auto operator==(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Type, Unit>& rhs) noexcept -> bool;

/**
 * @brief Partial ordering comparison for values of the same unit.
 *
 * @tparam Type Floating-point storage type of the left operand.
 * @tparam Other Floating-point storage type of the right operand.
 * @tparam Unit The unit both values are measured in.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return Ordering of the underlying values.
 */
template<floating_point Type, floating_point Other, angle_unit Unit>
constexpr auto operator<=>(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Other, Unit>& rhs) noexcept -> std::partial_ordering;

/**
 * @brief Adds two values of the same unit.
 *
 * @tparam Type Floating-point storage type of the left operand; also the result's.
 * @tparam Other Floating-point storage type of the right operand.
 * @tparam Unit The unit both values are measured in.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return The sum.
 */
template<floating_point Type, floating_point Other, angle_unit Unit>
requires (std::is_convertible_v<Other, Type>)
constexpr auto operator+(basic_unit_angle<Type, Unit> lhs, const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle<Type, Unit>;

/**
 * @brief Subtracts two values of the same unit.
 *
 * @tparam Type Floating-point storage type of the left operand; also the result's.
 * @tparam Other Floating-point storage type of the right operand.
 * @tparam Unit The unit both values are measured in.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return The difference.
 */
template<floating_point Type, floating_point Other, angle_unit Unit>
requires (std::is_convertible_v<Other, Type>)
constexpr auto operator-(basic_unit_angle<Type, Unit> lhs, const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle<Type, Unit>;

/**
 * @brief Scales a value by a factor.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 * @tparam Other Factor type convertible to Type.
 *
 * @param lhs The value.
 * @param rhs Scale factor.
 *
 * @return The scaled value.
 */
template<floating_point Type, angle_unit Unit, std::convertible_to<Type> Other>
constexpr auto operator*(basic_unit_angle<Type, Unit> lhs, const Other rhs) noexcept -> basic_unit_angle<Type, Unit>;

/**
 * @brief Divides a value by a factor.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 * @tparam Other Divisor type convertible to Type.
 *
 * @param lhs The value.
 * @param rhs Divisor.
 *
 * @return The divided value.
 */
template<floating_point Type, angle_unit Unit, std::convertible_to<Type> Other>
constexpr auto operator/(basic_unit_angle<Type, Unit> lhs, const Other rhs) noexcept -> basic_unit_angle<Type, Unit>;

/**
 * @brief Clamps a value between two bounds of the same unit.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the values are measured in.
 *
 * @param value The value to clamp.
 * @param min Lower bound.
 * @param max Upper bound.
 *
 * @return min if value is below it, max if value is above it, value otherwise.
 */
template<floating_point Type, angle_unit Unit>
constexpr auto clamp(const basic_unit_angle<Type, Unit>& value, const basic_unit_angle<Type, Unit>& min, const basic_unit_angle<Type, Unit>& max) -> const basic_unit_angle<Type, Unit>&;

/**
 * @brief Equality comparison traits for unit angles, forwarding to the underlying scalar's traits.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 */
template<floating_point Type, angle_unit Unit>
struct comparison_traits<basic_unit_angle<Type, Unit>> {

  using base_trait = comparison_traits<Type>;

  /**
   * @brief Compares two values using the base trait.
   *
   * @param lhs Left-hand side operand.
   * @param rhs Right-hand side operand.
   *
   * @return True if the values compare equal under the base trait.
   */
  inline static constexpr auto equal(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Type, Unit>& rhs) noexcept -> bool;

}; // struct comparison_traits

/**
 * @brief Checks whether two values of the same unit are equal, see is_equal(Type, Type).
 *
 * @tparam Mode How to compare; approximate by default.
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit both values are measured in.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return Whether the underlying values are equal under Mode.
 */
template<comparison Mode = comparison::approximate, floating_point Type, angle_unit Unit>
[[nodiscard]] constexpr auto is_equal(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Type, Unit>& rhs) noexcept -> bool {
  return is_equal<Mode>(lhs.value(), rhs.value());
}

/**
 * @brief Linearly interpolates between two values of the same unit.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the values are measured in.
 *
 * @param x Start value.
 * @param y End value.
 * @param a Interpolation factor.
 *
 * @return Interpolated value.
 */
template<floating_point Type, angle_unit Unit>
inline constexpr auto mix(const basic_unit_angle<Type, Unit> x, const basic_unit_angle<Type, Unit> y, const Type a) -> basic_unit_angle<Type, Unit>;

/**
 * @brief Unified angle type stored internally in radians.
 *
 * This type provides construction from degrees or radians, supports arithmetic, and provides unit conversion helpers.
 *
 * @tparam Type Floating-point storage type.
 */
template<floating_point Type>
class basic_angle {

  template<floating_point Other>
  friend class basic_angle;

public:

  /**
   * @brief Underlying scalar value type.
   */
  using value_type = Type;

  /**
   * @brief Constructs an angle initialized to zero radians.
   */
  constexpr basic_angle() noexcept = default;

  /**
   * @brief Constructs an angle from a degree value.
   *
   * @param degree Angle expressed in degrees.
   */
  constexpr basic_angle(const basic_degree<value_type>& degree) noexcept;

  /**
   * @brief Constructs an angle from a radian value.
   *
   * @param radian Angle expressed in radians.
   */
  constexpr basic_angle(const basic_radian<value_type>& radian) noexcept;

  /**
   * @brief Constructs an angle from another angle type.
   *
   * @tparam Other Floating-point storage type of the source.
   *
   * @param other Source angle.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr basic_angle(const basic_angle<Other>& other) noexcept;

  /**
   * @brief Adds another angle to this angle.
   *
   * @tparam Other Floating-point storage type of the operand.
   *
   * @param other Angle to add.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator+=(const basic_angle<Other>& other) noexcept -> basic_angle&;

  /**
   * @brief Adds a degree or radian value to this angle.
   *
   * @tparam Other Floating-point storage type of the operand.
   * @tparam Unit The unit the operand is measured in.
   *
   * @param other Value to add.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other, angle_unit Unit>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator+=(const basic_unit_angle<Other, Unit>& other) noexcept -> basic_angle&;

  /**
   * @brief Subtracts another angle from this angle.
   *
   * @tparam Other Floating-point storage type of the operand.
   *
   * @param other Angle to subtract.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator-=(const basic_angle<Other>& other) noexcept -> basic_angle&;

  /**
   * @brief Subtracts a degree or radian value from this angle.
   *
   * @tparam Other Floating-point storage type of the operand.
   * @tparam Unit The unit the operand is measured in.
   *
   * @param other Value to subtract.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other, angle_unit Unit>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator-=(const basic_unit_angle<Other, Unit>& other) noexcept -> basic_angle&;

  /**
   * @brief Scales this angle by a floating point factor.
   *
   * @tparam Other Floating-point type convertible to @ref value_type.
   *
   * @param other Scale factor.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator*=(const Other other) noexcept -> basic_angle&;

  /**
   * @brief Divides this angle by a floating point factor.
   *
   * @tparam Other Floating-point type convertible to @ref value_type.
   *
   * @param other Divisor.
   *
   * @return Reference to this instance.
   */
  template<floating_point Other>
  requires (std::is_convertible_v<Other, Type>)
  constexpr auto operator/=(const Other other) noexcept -> basic_angle&;

  /**
   * @brief Returns this angle measured in degrees.
   *
   * @return The angle in degrees.
   */
  constexpr auto to_degrees() const noexcept -> basic_degree<value_type>;

  /**
   * @brief Returns this angle measured in radians.
   *
   * @return The angle in radians.
   */
  constexpr auto to_radians() const noexcept -> basic_radian<value_type>;

private:

  basic_radian<Type> _radian{};

}; // class basic_angle

/**
 * @brief Default angle type using std::float_t.
 */
using angle = basic_angle<std::float_t>;

/**
 * @brief Equality comparison for angles.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return True if the underlying radian values compare equal.
 */
template<floating_point Type>
constexpr auto operator==(const basic_angle<Type>& lhs, const basic_angle<Type>& rhs) noexcept -> bool;

/**
 * @brief Partial ordering comparison for angles.
 *
 * @tparam Type Floating-point storage type of the left operand.
 * @tparam Other Floating-point storage type of the right operand.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return Ordering of the underlying radian values.
 */
template<floating_point Type, floating_point Other>
constexpr auto operator<=>(const basic_angle<Type>& lhs, const basic_angle<Other>& rhs) noexcept -> std::partial_ordering;

/**
 * @brief Adds two angles.
 *
 * @tparam LhsType Floating-point storage type of the left operand; also the result's.
 * @tparam RhsType Floating-point storage type of the right operand.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return The sum.
 */
template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator+(basic_angle<LhsType> lhs, const basic_angle<RhsType>& rhs) noexcept -> basic_angle<LhsType>;

/**
 * @brief Adds a degree or radian value to an angle.
 *
 * @tparam LhsType Floating-point storage type of the angle; also the result's.
 * @tparam RhsType Floating-point storage type of the value.
 * @tparam Unit The unit the value is measured in.
 *
 * @param lhs The angle.
 * @param rhs The value to add.
 *
 * @return The sum.
 */
template<floating_point LhsType, floating_point RhsType, angle_unit Unit>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator+(basic_angle<LhsType> lhs, const basic_unit_angle<RhsType, Unit>& rhs) noexcept -> basic_angle<LhsType>;

/**
 * @brief Subtracts two angles.
 *
 * @tparam LhsType Floating-point storage type of the left operand; also the result's.
 * @tparam RhsType Floating-point storage type of the right operand.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return The difference.
 */
template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator-(basic_angle<LhsType> lhs, const basic_angle<RhsType>& rhs) noexcept -> basic_angle<LhsType>;

/**
 * @brief Subtracts a degree or radian value from an angle.
 *
 * @tparam LhsType Floating-point storage type of the angle; also the result's.
 * @tparam RhsType Floating-point storage type of the value.
 * @tparam Unit The unit the value is measured in.
 *
 * @param lhs The angle.
 * @param rhs The value to subtract.
 *
 * @return The difference.
 */
template<floating_point LhsType, floating_point RhsType, angle_unit Unit>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator-(basic_angle<LhsType> lhs, const basic_unit_angle<RhsType, Unit>& rhs) noexcept -> basic_angle<LhsType>;

/**
 * @brief Scales an angle by a floating point factor.
 *
 * @tparam LhsType Floating-point storage type of the angle; also the result's.
 * @tparam RhsType Floating-point factor type.
 *
 * @param lhs The angle.
 * @param rhs Scale factor.
 *
 * @return The scaled angle.
 */
template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator*(basic_angle<LhsType> lhs, const RhsType rhs) noexcept -> basic_angle<LhsType>;

/**
 * @brief Divides an angle by a floating point factor.
 *
 * @tparam LhsType Floating-point storage type of the angle; also the result's.
 * @tparam RhsType Floating-point divisor type.
 *
 * @param lhs The angle.
 * @param rhs Divisor.
 *
 * @return The divided angle.
 */
template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator/(basic_angle<LhsType> lhs, const RhsType rhs) noexcept -> basic_angle<LhsType>;

/**
 * @brief Clamps an angle between two bounds.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param value The angle to clamp.
 * @param min Lower bound.
 * @param max Upper bound.
 *
 * @return min if value is below it, max if value is above it, value otherwise.
 */
template<floating_point Type>
constexpr auto clamp(const basic_angle<Type>& value, const basic_angle<Type>& min, const basic_angle<Type>& max) -> const basic_angle<Type>&;

/**
 * @brief Equality comparison traits for angles, forwarding to the underlying scalar's traits.
 *
 * @tparam Type Floating-point storage type.
 */
template<floating_point Type>
struct comparison_traits<basic_angle<Type>> {

  using base_trait = comparison_traits<Type>;

  /**
   * @brief Compares two angles using the base trait on their radian values.
   *
   * @param lhs Left-hand side operand.
   * @param rhs Right-hand side operand.
   *
   * @return True if the angles compare equal under the base trait.
   */
  inline static constexpr auto equal(const basic_angle<Type>& lhs, const basic_angle<Type>& rhs) noexcept -> bool;

}; // struct comparison_traits

/**
 * @brief Checks whether two angles are equal, comparing their radian values, see is_equal(Type, Type).
 *
 * @tparam Mode How to compare; approximate by default.
 * @tparam Type Floating-point storage type.
 *
 * @param lhs Left-hand side operand.
 * @param rhs Right-hand side operand.
 *
 * @return Whether the underlying radian values are equal under Mode.
 */
template<comparison Mode = comparison::approximate, floating_point Type>
[[nodiscard]] constexpr auto is_equal(const basic_angle<Type>& lhs, const basic_angle<Type>& rhs) noexcept -> bool {
  return is_equal<Mode>(lhs.to_radians().value(), rhs.to_radians().value());
}

/**
 * @brief Linearly interpolates between two angles.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param x Start angle.
 * @param y End angle.
 * @param a Interpolation factor.
 *
 * @return Interpolated angle.
 */
template<floating_point Type>
inline constexpr auto mix(const basic_angle<Type> x, const basic_angle<Type> y, const Type a) -> basic_angle<Type>;

/**
 * @brief Converts radians to degrees.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param radian The value in radians.
 *
 * @return The value in degrees.
 */
template<floating_point Type>
constexpr auto to_degrees(const basic_radian<Type>& radian) noexcept -> basic_degree<Type>;

/**
 * @brief Converts degrees to radians.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param degree The value in degrees.
 *
 * @return The value in radians.
 */
template<floating_point Type>
constexpr auto to_radians(const basic_degree<Type>& degree) noexcept -> basic_radian<Type>;

/**
 * @brief Computes the sine of an angle.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param angle The angle.
 *
 * @return The sine.
 */
template<floating_point Type>
constexpr auto sin(const basic_angle<Type>& angle) noexcept -> Type;

/**
 * @brief Computes the sine of a degree or radian value.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 *
 * @param value The angle value.
 *
 * @return The sine.
 */
template<floating_point Type, angle_unit Unit>
constexpr auto sin(const basic_unit_angle<Type, Unit>& value) noexcept -> Type;

/**
 * @brief Computes the cosine of an angle.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param angle The angle.
 *
 * @return The cosine.
 */
template<floating_point Type>
constexpr auto cos(const basic_angle<Type>& angle) noexcept -> Type;

/**
 * @brief Computes the cosine of a degree or radian value.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 *
 * @param value The angle value.
 *
 * @return The cosine.
 */
template<floating_point Type, angle_unit Unit>
constexpr auto cos(const basic_unit_angle<Type, Unit>& value) noexcept -> Type;

/**
 * @brief Computes the tangent of an angle.
 *
 * @tparam Type Floating-point storage type.
 *
 * @param angle The angle.
 *
 * @return The tangent.
 */
template<floating_point Type>
constexpr auto tan(const basic_angle<Type>& angle) noexcept -> Type;

/**
 * @brief Computes the tangent of a degree or radian value.
 *
 * @tparam Type Floating-point storage type.
 * @tparam Unit The unit the value is measured in.
 *
 * @param value The angle value.
 *
 * @return The tangent.
 */
template<floating_point Type, angle_unit Unit>
constexpr auto tan(const basic_unit_angle<Type, Unit>& value) noexcept -> Type;

/**
 * @brief User-defined literals for degree and radian values, using std::float_t.
 */
namespace literals {

/**
 * @brief Creates a degree value from a floating-point literal.
 *
 * @param value Literal value in degrees.
 *
 * @return The degree value.
 */
constexpr auto operator""_deg(long double value) noexcept -> degree;

/**
 * @brief Creates a degree value from an integer literal.
 *
 * @param value Literal value in degrees.
 *
 * @return The degree value.
 */
constexpr auto operator""_deg(unsigned long long value) noexcept -> degree;

/**
 * @brief Creates a radian value from a floating-point literal.
 *
 * @param value Literal value in radians.
 *
 * @return The radian value.
 */
constexpr auto operator""_rad(long double value) noexcept -> radian;

/**
 * @brief Creates a radian value from an integer literal.
 *
 * @param value Literal value in radians.
 *
 * @return The radian value.
 */
constexpr auto operator""_rad(unsigned long long value) noexcept -> radian;

} // namespace literals

} // namespace sbx::math

#include <libsbx/math/angle.ipp>

#endif // LIBSBX_MATH_ANGLE_HPP_
