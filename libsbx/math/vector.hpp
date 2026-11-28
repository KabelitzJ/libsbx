// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

/**
 * @file libsbx/math/vector.hpp
 *
 * @brief A generic, statically sized vector type with arithmetic, interpolation, and normalization support.
 *
 * Every operation that doesn't depend on the component count lives here once. Static members deduce the caller's concrete vector type (vector3::normalized(v) returns a vector3), compound assignments return the derived type via an explicit object parameter, and the free operators return their left operand's type.
 *
 * @ingroup libsbx-math
 */

#ifndef LIBSBX_MATH_VECTOR_HPP_
#define LIBSBX_MATH_VECTOR_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <functional>
#include <ranges>
#include <type_traits>
#include <utility>

#include <fmt/format.h>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/make_array.hpp>
#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/hash.hpp>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/traits.hpp>
#include <libsbx/math/constants.hpp>
#include <libsbx/math/algorithm.hpp>

namespace sbx::math {

static_assert(sizeof(std::float_t) == 4u, "std::float_t must be a 32-bit float: math types are uploaded to the GPU as-is");

/**
 * @brief Fixed-size vector type.
 *
 * @tparam Size Component count.
 * @tparam Type Scalar component type.
 */
template<std::size_t Size, scalar Type>
requires (Size > 1u)
class basic_vector {

  template<std::size_t S, scalar T>
  requires (S > 1u)
  friend class basic_vector;

public:

  using value_type = Type;
  using reference = value_type&;
  using const_reference = const value_type&;
  using size_type = std::size_t;
  using length_type = std::float_t;

  /** @brief Component count. */
  inline static constexpr auto size = Size;

  /**
   * @brief Constructs a zero vector.
   */
  constexpr basic_vector() noexcept;

  /**
   * @brief Constructs a vector with all components initialized to a value. Explicit, so a scalar never silently becomes a vector.
   *
   * @tparam Other Scalar type.
   *
   * @param value Initialization value.
   */
  template<scalar Other>
  constexpr explicit basic_vector(Other value) noexcept;

  /**
   * @brief Constructs a vector from another vector with convertible scalar type.
   *
   * @tparam Other Source scalar type.
   *
   * @param other Source vector.
   */
  template<scalar Other = value_type>
  constexpr basic_vector(const basic_vector<Size, Other>& other) noexcept;

  constexpr basic_vector(const basic_vector& other) noexcept = default;
  constexpr basic_vector(basic_vector&& other) noexcept = default;

  auto operator=(const basic_vector& other) noexcept -> basic_vector& = default;
  auto operator=(basic_vector&& other) noexcept -> basic_vector& = default;

  /**
   * @brief Returns the minimum component of a vector.
   *
   * @param vector Input vector.
   *
   * @return Smallest component value.
   */
  [[nodiscard]] static constexpr auto min(const basic_vector& vector) noexcept -> value_type {
    auto result = vector[0];

    for (auto i = std::size_t{1u}; i < Size; ++i) {
      result = std::min(result, vector[i]);
    }

    return result;
  }

  /**
   * @brief Returns the component-wise minimum of two vectors.
   *
   * @tparam Lhs Left-hand vector type; also the result type.
   * @tparam Rhs Right-hand vector type.
   *
   * @param lhs Left-hand side vector.
   * @param rhs Right-hand side vector.
   *
   * @return Component-wise minimum vector.
   */
  template<std::derived_from<basic_vector> Lhs, std::derived_from<basic_vector> Rhs>
  [[nodiscard]] static constexpr auto min(const Lhs& lhs, const Rhs& rhs) noexcept -> Lhs {
    auto result = lhs;

    for (auto i = std::size_t{0u}; i < Size; ++i) {
      result[i] = std::min(lhs[i], rhs[i]);
    }

    return result;
  }

  /**
   * @brief Returns the maximum component of a vector.
   *
   * @param vector Input vector.
   *
   * @return Largest component value.
   */
  [[nodiscard]] static constexpr auto max(const basic_vector& vector) noexcept -> value_type {
    auto result = vector[0];

    for (auto i = std::size_t{1u}; i < Size; ++i) {
      result = std::max(result, vector[i]);
    }

    return result;
  }

  /**
   * @brief Returns the component-wise maximum of two vectors.
   *
   * @tparam Lhs Left-hand vector type; also the result type.
   * @tparam Rhs Right-hand vector type.
   *
   * @param lhs Left-hand side vector.
   * @param rhs Right-hand side vector.
   *
   * @return Component-wise maximum vector.
   */
  template<std::derived_from<basic_vector> Lhs, std::derived_from<basic_vector> Rhs>
  [[nodiscard]] static constexpr auto max(const Lhs& lhs, const Rhs& rhs) noexcept -> Lhs {
    auto result = lhs;

    for (auto i = std::size_t{0u}; i < Size; ++i) {
      result[i] = std::max(lhs[i], rhs[i]);
    }

    return result;
  }

  /**
   * @brief Returns the component-wise absolute value of a vector.
   *
   * @tparam Vector Vector type; also the result type.
   *
   * @param vector Input vector.
   *
   * @return Vector with absolute component values.
   */
  template<std::derived_from<basic_vector> Vector>
  [[nodiscard]] static constexpr auto abs(const Vector& vector) noexcept -> Vector {
    auto result = vector;

    for (auto i = std::size_t{0u}; i < Size; ++i) {
      result[i] = std::abs(vector[i]);
    }

    return result;
  }

  /**
   * @brief Splats a single component across all axes.
   *
   * @tparam Axis Component index to splat.
   * @tparam Vector Vector type; also the result type.
   *
   * @param vector Input vector.
   *
   * @return Vector with all components set to vector[Axis].
   */
  template<size_type Axis, std::derived_from<basic_vector> Vector>
  requires (Axis < Size)
  [[nodiscard]] static constexpr auto splat(const Vector& vector) noexcept -> Vector {
    auto result = vector;

    for (auto i = std::size_t{0u}; i < Size; ++i) {
      result[i] = vector[Axis];
    }

    return result;
  }

  /**
   * @brief Linearly interpolates between two vectors, component-wise.
   *
   * @tparam Vector Vector type; also the result type.
   *
   * @param x Start vector.
   * @param y End vector.
   * @param a Interpolation factor.
   *
   * @return Interpolated vector.
   */
  template<std::derived_from<basic_vector> Vector>
  [[nodiscard]] static constexpr auto lerp(const Vector& x, const Vector& y, const value_type a) noexcept -> Vector {
    auto result = x;

    for (auto i = std::size_t{0u}; i < Size; ++i) {
      result[i] = math::mix(x[i], y[i], a);
    }

    return result;
  }

  /**
   * @brief Computes the dot product of two vectors.
   *
   * @tparam Lhs Left-hand vector type.
   * @tparam Rhs Right-hand vector type.
   *
   * @param lhs Left-hand side vector.
   * @param rhs Right-hand side vector.
   *
   * @return The sum of the component-wise products.
   */
  template<std::derived_from<basic_vector> Lhs, std::derived_from<basic_vector> Rhs>
  [[nodiscard]] static constexpr auto dot(const Lhs& lhs, const Rhs& rhs) noexcept -> length_type {
    auto result = value_type{0};

    for (auto i = std::size_t{0u}; i < Size; ++i) {
      result += lhs[i] * rhs[i];
    }

    return static_cast<length_type>(result);
  }

  /**
   * @brief Scales a vector to unit length.
   *
   * @tparam Vector Vector type; also the result type.
   *
   * @param vector Input vector.
   *
   * @return vector scaled to unit length, or the zero vector if its length is exactly zero.
   */
  template<std::derived_from<basic_vector> Vector>
  [[nodiscard]] static constexpr auto normalized(const Vector& vector) noexcept -> Vector {
    auto result = vector;

    result.normalize();

    return result;
  }

  /**
   * @brief Computes the squared distance between two points.
   *
   * @tparam Lhs Left-hand vector type.
   * @tparam Rhs Right-hand vector type.
   *
   * @param lhs First point.
   * @param rhs Second point.
   *
   * @return The squared distance between lhs and rhs.
   */
  template<std::derived_from<basic_vector> Lhs, std::derived_from<basic_vector> Rhs>
  [[nodiscard]] static constexpr auto distance_squared(const Lhs& lhs, const Rhs& rhs) noexcept -> length_type {
    auto difference = lhs;

    difference -= rhs;

    return difference.length_squared();
  }

  /**
   * @brief Computes the distance between two points.
   *
   * @tparam Lhs Left-hand vector type.
   * @tparam Rhs Right-hand vector type.
   *
   * @param lhs First point.
   * @param rhs Second point.
   *
   * @return The distance between lhs and rhs.
   */
  template<std::derived_from<basic_vector> Lhs, std::derived_from<basic_vector> Rhs>
  [[nodiscard]] static constexpr auto distance(const Lhs& lhs, const Rhs& rhs) noexcept -> length_type {
    return std::sqrt(distance_squared(lhs, rhs));
  }

  /**
   * @brief Reflects a vector across the plane with the given normal.
   *
   * @tparam Vector Vector type; also the result type.
   *
   * @param vector The vector to reflect.
   * @param normal The plane's unit normal.
   *
   * @return `vector - 2 * dot(vector, normal) * normal`.
   */
  template<std::derived_from<basic_vector> Vector>
  [[nodiscard]] static constexpr auto reflect(const Vector& vector, const Vector& normal) noexcept -> Vector {
    auto offset = normal;

    offset *= static_cast<value_type>(dot(vector, normal) * length_type{2});

    auto result = vector;

    result -= offset;

    return result;
  }

  /**
   * @brief Returns a pointer to the underlying contiguous storage.
   *
   * @return Pointer to the first component.
   */
  constexpr auto data() noexcept -> value_type*;

  /**
   * @brief Returns a pointer to the underlying contiguous storage (const).
   *
   * @return Pointer to the first component.
   */
  constexpr auto data() const noexcept -> const value_type*;

  /**
   * @brief Accesses a component by index.
   *
   * @param index Component index.
   *
   * @return Reference to the component.
   */
  [[nodiscard]] constexpr auto operator[](size_type index) noexcept -> reference;

  /**
   * @brief Accesses a component by index (const).
   *
   * @param index Component index.
   *
   * @return Const reference to the component.
   */
  [[nodiscard]] constexpr auto operator[](size_type index) const noexcept -> const_reference;

  /**
   * @brief Adds another vector to this vector.
   *
   * @tparam Self The derived vector type.
   * @tparam Other Scalar type of the operand.
   *
   * @param self This vector.
   * @param other Right-hand side vector.
   *
   * @return Reference to this vector, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator+=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self&;

  /**
   * @brief Subtracts another vector from this vector.
   *
   * @tparam Self The derived vector type.
   * @tparam Other Scalar type of the operand.
   *
   * @param self This vector.
   * @param other Right-hand side vector.
   *
   * @return Reference to this vector, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator-=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self&;

  /**
   * @brief Multiplies this vector by a scalar.
   *
   * @tparam Self The derived vector type.
   * @tparam Other Scalar type.
   *
   * @param self This vector.
   * @param scalar Scalar multiplier.
   *
   * @return Reference to this vector, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator*=(this Self& self, Other scalar) noexcept -> Self&;

  /**
   * @brief Multiplies this vector component-wise by another vector.
   *
   * @tparam Self The derived vector type.
   * @tparam Other Scalar type of the operand.
   *
   * @param self This vector.
   * @param other Right-hand side vector.
   *
   * @return Reference to this vector, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator*=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self&;

  /**
   * @brief Divides this vector by a scalar.
   *
   * @tparam Self The derived vector type.
   * @tparam Other Scalar type.
   *
   * @param self This vector.
   * @param scalar Scalar divisor.
   *
   * @return Reference to this vector, as its derived type.
   *
   * @throws assertion_failure If scalar is zero (debug builds only — see utility::assert_that).
   */
  template<typename Self, scalar Other>
  constexpr auto operator/=(this Self& self, Other scalar) noexcept -> Self&;

  /**
   * @brief Divides this vector component-wise by another vector.
   *
   * @tparam Self The derived vector type.
   * @tparam Other Scalar type of the operand.
   *
   * @param self This vector.
   * @param other Right-hand side vector.
   *
   * @return Reference to this vector, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator/=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self&;

  /**
   * @brief Returns the squared length of the vector.
   *
   * @return Squared vector length.
   */
  [[nodiscard]] constexpr auto length_squared() const noexcept -> length_type;

  /**
   * @brief Returns the length of the vector.
   *
   * @return Vector length.
   */
  [[nodiscard]] constexpr auto length() const noexcept -> length_type;

  /**
   * @brief Normalizes the vector in-place, like Godot's Vector3::normalize(): only an exactly zero length (including one that underflows to zero) yields the zero vector, every other vector becomes unit length.
   *
   * @tparam Self The derived vector type.
   *
   * @param self This vector.
   *
   * @return Reference to this vector, as its derived type.
   */
  template<typename Self>
  constexpr auto normalize(this Self& self) noexcept -> Self&;

protected:

  template<std::convertible_to<value_type>... Args>
  requires (sizeof...(Args) == Size)
  constexpr basic_vector(Args&&... args) noexcept;

  constexpr basic_vector(std::array<value_type, Size>&& components) noexcept;

  template<scalar Other>
  [[nodiscard]] static constexpr auto fill(Other value) noexcept -> basic_vector;

  template<std::size_t Index, scalar Other>
  [[nodiscard]] static constexpr auto axis(Other value) noexcept -> basic_vector;

private:

  std::array<Type, Size> _components;

}; // class basic_vector

/**
 * @brief Type trait identifying basic_vector and every type derived from it (basic_vector2/3/4).
 *
 * @tparam Type Type to test.
 */
template<typename Type>
struct is_vector : std::bool_constant<requires(const Type& value) { []<std::size_t Size, scalar Component>(const basic_vector<Size, Component>&) { }(value); }> { };

/**
 * @brief Convenience variable for @ref is_vector.
 *
 * @tparam Type Type to test.
 */
template<typename Type>
inline constexpr bool is_vector_v = is_vector<Type>::value;

/**
 * @brief Concept for basic_vector and every type derived from it (basic_vector2/3/4).
 *
 * @tparam Type Type to test.
 */
template<typename Type>
concept vector = is_vector_v<Type>;

/**
 * @brief Concept for two vector types with the same component count.
 *
 * @tparam Lhs Left-hand type.
 * @tparam Rhs Right-hand type.
 */
template<typename Lhs, typename Rhs>
concept same_size_vectors = vector<Lhs> && vector<Rhs> && (Lhs::size == Rhs::size);

/**
 * @brief Concept for a non-scalar, non-vector value that converts implicitly to a vector's component type, e.g. a units quantity or an angle.
 *
 * @tparam Factor Type to test.
 * @tparam Vector The vector type whose component type Factor must convert to.
 */
template<typename Factor, typename Vector>
concept vector_factor = !scalar<Factor> && !vector<Factor> && std::convertible_to<Factor, typename Vector::value_type>;

/**
 * @brief Exact equality comparison for vectors, like Godot's Vector3::operator==; use is_equal() to compare with a tolerance.
 *
 * @tparam Size Component count.
 * @tparam Lhs  Left-hand scalar type.
 * @tparam Rhs  Right-hand scalar type.
 *
 * @param lhs Left-hand side vector.
 * @param rhs Right-hand side vector.
 *
 * @return True if all components are exactly equal, so equal vectors always hash equally.
 */
template<std::size_t Size, scalar Lhs, scalar Rhs>
[[nodiscard]] constexpr auto operator==(const basic_vector<Size, Lhs>& lhs, const basic_vector<Size, Rhs>& rhs) noexcept -> bool;

/**
 * @brief Checks whether two vectors are equal, component by component, like Godot's Vector3::is_equal_approx() in comparison::approximate mode.
 *
 * @tparam Mode How to compare components; approximate by default.
 * @tparam Lhs Left-hand vector type.
 * @tparam Rhs Right-hand vector type.
 *
 * @param lhs Left-hand side vector.
 * @param rhs Right-hand side vector.
 *
 * @return Whether every pair of components satisfies is_equal<Mode>().
 */
template<comparison Mode = comparison::approximate, vector Lhs, vector Rhs>
requires (same_size_vectors<Lhs, Rhs>)
[[nodiscard]] constexpr auto is_equal(const Lhs& lhs, const Rhs& rhs) noexcept -> bool {
  for (auto i = std::size_t{0u}; i < Lhs::size; ++i) {
    if (!is_equal<Mode>(lhs[i], static_cast<typename Lhs::value_type>(rhs[i]))) {
      return false;
    }
  }

  return true;
}

/**
 * @brief Checks whether every component of a vector is zero, like Godot's Vector3::is_zero_approx() in comparison::approximate mode.
 *
 * @tparam Mode How to compare components; approximate by default.
 * @tparam Vector Vector type.
 *
 * @param vector The vector to check.
 *
 * @return Whether every component satisfies is_zero<Mode>().
 */
template<comparison Mode = comparison::approximate, vector Vector>
[[nodiscard]] constexpr auto is_zero(const Vector& vector) noexcept -> bool {
  for (auto i = std::size_t{0u}; i < Vector::size; ++i) {
    if (!is_zero<Mode>(vector[i])) {
      return false;
    }
  }

  return true;
}

/**
 * @brief Vector addition.
 *
 * @tparam Lhs Left-hand vector type; also the result type.
 * @tparam Rhs Right-hand vector type.
 *
 * @param lhs Left-hand side vector.
 * @param rhs Right-hand side vector.
 *
 * @return Sum of both vectors.
 */
template<vector Lhs, vector Rhs>
requires (same_size_vectors<Lhs, Rhs>)
[[nodiscard]] constexpr auto operator+(Lhs lhs, const Rhs& rhs) noexcept -> Lhs {
  return lhs += rhs;
}

/**
 * @brief Vector subtraction.
 *
 * @tparam Lhs Left-hand vector type; also the result type.
 * @tparam Rhs Right-hand vector type.
 *
 * @param lhs Left-hand side vector.
 * @param rhs Right-hand side vector.
 *
 * @return Difference of both vectors.
 */
template<vector Lhs, vector Rhs>
requires (same_size_vectors<Lhs, Rhs>)
[[nodiscard]] constexpr auto operator-(Lhs lhs, const Rhs& rhs) noexcept -> Lhs {
  return lhs -= rhs;
}

/**
 * @brief Vector negation.
 *
 * @tparam Vector Vector type; also the result type.
 *
 * @param vector Input vector.
 *
 * @return vector with every component negated.
 */
template<vector Vector>
[[nodiscard]] constexpr auto operator-(Vector vector) noexcept -> Vector {
  return vector *= static_cast<typename Vector::value_type>(-1);
}

/**
 * @brief Scalar multiplication.
 *
 * @tparam Vector Vector type; also the result type.
 * @tparam Scalar Scalar type.
 *
 * @param vector Vector operand.
 * @param scalar Scalar multiplier.
 *
 * @return Scaled vector.
 */
template<vector Vector, scalar Scalar>
[[nodiscard]] constexpr auto operator*(Vector vector, Scalar scalar) noexcept -> Vector {
  return vector *= scalar;
}

/**
 * @brief Scalar multiplication with the scalar on the left.
 *
 * @tparam Scalar Scalar type.
 * @tparam Vector Vector type; also the result type.
 *
 * @param scalar Scalar multiplier.
 * @param vector Vector operand.
 *
 * @return Scaled vector.
 */
template<scalar Scalar, vector Vector>
[[nodiscard]] constexpr auto operator*(Scalar scalar, Vector vector) noexcept -> Vector {
  return vector *= scalar;
}

/**
 * @brief Multiplication by a value that converts to the component type, e.g. a units quantity.
 *
 * @tparam Vector Vector type; also the result type.
 * @tparam Factor Factor type.
 *
 * @param vector Vector operand.
 * @param factor Multiplier.
 *
 * @return Scaled vector.
 */
template<vector Vector, vector_factor<Vector> Factor>
[[nodiscard]] constexpr auto operator*(Vector vector, const Factor& factor) noexcept -> Vector {
  return vector *= static_cast<typename Vector::value_type>(factor);
}

/**
 * @brief Component-wise multiplication.
 *
 * @tparam Lhs Left-hand vector type; also the result type.
 * @tparam Rhs Right-hand vector type.
 *
 * @param lhs Left-hand side vector.
 * @param rhs Right-hand side vector.
 *
 * @return Component-wise product.
 */
template<vector Lhs, vector Rhs>
requires (same_size_vectors<Lhs, Rhs>)
[[nodiscard]] constexpr auto operator*(Lhs lhs, const Rhs& rhs) noexcept -> Lhs {
  return lhs *= rhs;
}

/**
 * @brief Scalar division.
 *
 * @tparam Vector Vector type; also the result type.
 * @tparam Scalar Scalar type.
 *
 * @param vector Vector operand.
 * @param scalar Scalar divisor.
 *
 * @return Scaled vector.
 *
 * @throws assertion_failure If scalar is zero (debug builds only — see utility::assert_that).
 */
template<vector Vector, scalar Scalar>
[[nodiscard]] constexpr auto operator/(Vector vector, Scalar scalar) noexcept -> Vector {
  return vector /= scalar;
}

/**
 * @brief Division by a value that converts to the component type, e.g. a units quantity.
 *
 * @tparam Vector Vector type; also the result type.
 * @tparam Factor Divisor type.
 *
 * @param vector Vector operand.
 * @param factor Divisor.
 *
 * @return Scaled vector.
 *
 * @throws assertion_failure If factor is zero (debug builds only — see utility::assert_that).
 */
template<vector Vector, vector_factor<Vector> Factor>
[[nodiscard]] constexpr auto operator/(Vector vector, const Factor& factor) noexcept -> Vector {
  return vector /= static_cast<typename Vector::value_type>(factor);
}

/**
 * @brief Component-wise division.
 *
 * @tparam Lhs Left-hand vector type; also the result type.
 * @tparam Rhs Right-hand vector type.
 *
 * @param lhs Left-hand side vector.
 * @param rhs Right-hand side vector.
 *
 * @return Component-wise quotient.
 */
template<vector Lhs, vector Rhs>
requires (same_size_vectors<Lhs, Rhs>)
[[nodiscard]] constexpr auto operator/(Lhs lhs, const Rhs& rhs) noexcept -> Lhs {
  return lhs /= rhs;
}

/** @cond TURN_OFF_DOXYGEN */
namespace detail {

inline constexpr auto vector_component_names = std::array<const char*, 4u>{"x", "y", "z", "w"};

} // namespace detail
/** @endcond */

} // namespace sbx::math

/**
 * @brief Hashes every vector type by combining its components in order.
 *
 * @tparam Vector Vector type.
 */
template<sbx::math::vector Vector>
struct std::hash<Vector> {

  auto operator()(const Vector& vector) const noexcept -> std::size_t {
    auto seed = std::size_t{0};

    for (auto i = std::size_t{0u}; i < Vector::size; ++i) {
      sbx::utility::hash_combine(seed, vector[i]);
    }

    return seed;
  }

}; // struct std::hash<Vector>

/**
 * @brief Formats every vector type as `[x, y, ...]`, floating-point components with two decimals.
 *
 * @tparam Vector Vector type.
 */
template<sbx::math::vector Vector>
struct fmt::formatter<Vector> {

  template<typename ParseContext>
  constexpr auto parse(ParseContext& context) -> decltype(context.begin()) {
    return context.begin();
  }

  template<typename FormatContext>
  auto format(const Vector& vector, FormatContext& context) const -> decltype(context.out()) {
    auto out = fmt::format_to(context.out(), "[");

    for (auto i = std::size_t{0u}; i < Vector::size; ++i) {
      if (i > 0u) {
        out = fmt::format_to(out, ", ");
      }

      if constexpr (sbx::math::floating_point<typename Vector::value_type>) {
        out = fmt::format_to(out, "{:.2f}", vector[i]);
      } else {
        out = fmt::format_to(out, "{}", vector[i]);
      }
    }

    return fmt::format_to(out, "]");
  }

}; // struct fmt::formatter<Vector>

/**
 * @brief Serializes every vector type (up to four components) as a flow map `{x: .., y: .., z: .., w: ..}`.
 *
 * @tparam Vector Vector type.
 */
template<sbx::math::vector Vector>
requires (Vector::size <= 4u)
struct YAML::convert<Vector> {

  static auto encode(const Vector& vector) -> Node {
    auto node = Node{};

    node.SetStyle(YAML::EmitterStyle::Flow);

    for (auto i = std::size_t{0u}; i < Vector::size; ++i) {
      node[sbx::math::detail::vector_component_names[i]] = vector[i];
    }

    return node;
  }

  static auto decode(const Node& node, Vector& vector) -> bool {
    if (!node.IsMap()) {
      return false;
    }

    for (auto i = std::size_t{0u}; i < Vector::size; ++i) {
      vector[i] = node[sbx::math::detail::vector_component_names[i]].as<typename Vector::value_type>();
    }

    return true;
  }

}; // struct YAML::convert<Vector>

namespace sbx::math {

/**
 * @brief Emits a vector through its YAML::convert encoding.
 *
 * @tparam Vector Vector type.
 *
 * @param out The emitter.
 * @param vector The vector to emit.
 *
 * @return out.
 */
template<vector Vector>
requires (Vector::size <= 4u)
auto operator<<(YAML::Emitter& out, const Vector& vector) -> YAML::Emitter& {
  return out << YAML::convert<Vector>::encode(vector);
}

} // namespace sbx::math

#include <libsbx/math/vector.ipp>

#endif // LIBSBX_MATH_VECTOR_HPP_
