// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_MATH_VECTOR2_HPP_
#define LIBSBX_MATH_VECTOR2_HPP_

#include <cstddef>
#include <cstdint>
#include <cmath>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/vector.hpp>

namespace sbx::math {

/**
 * @brief A vector in two-dimensional space.
 *
 * @tparam Type The type of the vectors components.
 */
template<scalar Type>
class basic_vector2 : public basic_vector<2u, Type> {

  using base_type = basic_vector<2u, Type>;

  inline static constexpr auto x_axis = std::size_t{0u};
  inline static constexpr auto y_axis = std::size_t{1u};

public:

  using value_type = base_type::value_type;
  using reference = base_type::reference;
  using const_reference = base_type::const_reference;
  using size_type = base_type::size_type;
  using length_type = base_type::length_type;

  inline static constexpr basic_vector2 zero{base_type::fill(value_type{0})};
  inline static constexpr basic_vector2 one{base_type::fill(value_type{1})};

  using base_type::base_type;

  constexpr basic_vector2(const base_type& base) noexcept;

  constexpr basic_vector2() noexcept;

  /**
   * @brief Constructs from explicit x/y components.
   *
   * @tparam X Scalar type of x.
   * @tparam Y Scalar type of y.
   *
   * @param x The x component.
   * @param y The y component.
   */
  template<scalar X, scalar Y>
  constexpr basic_vector2(X x, Y y) noexcept;

  /**
   * @brief Constructs with both components set to value. Explicit, so a scalar never silently becomes a vector.
   *
   * @tparam Other Scalar type of value.
   *
   * @param value The value to splat to both components.
   */
  template<scalar Other>
  constexpr explicit basic_vector2(Other value) noexcept;

  /**
   * @brief Constructs from the xy components of a three-component vector, dropping z. Explicit, since the conversion loses a component.
   *
   * @tparam Other The source vector's scalar type.
   *
   * @param vector The source vector.
   */
  template<scalar Other>
  constexpr explicit basic_vector2(const basic_vector<3u, Other>& vector) noexcept;

  /** @return vector rotated 90 degrees counter-clockwise. */
  [[nodiscard]] static constexpr auto orthogonal(const basic_vector2& vector) noexcept -> basic_vector2;

  /** @return The 2D cross product (determinant) of lhs and rhs: lhs.x() * rhs.y() - lhs.y() * rhs.x(). */
  [[nodiscard]] static constexpr auto determinant(const basic_vector2& lhs, const basic_vector2& rhs) noexcept -> value_type;

  [[nodiscard]] constexpr auto x() noexcept -> reference;

  [[nodiscard]] constexpr auto x() const noexcept -> const_reference;

  [[nodiscard]] constexpr auto y() noexcept -> reference;

  [[nodiscard]] constexpr auto y() const noexcept -> const_reference;

}; // class basic_vector2

using vector2f = basic_vector2<std::float_t>;

using vector2i = basic_vector2<std::int32_t>;

using vector2u = basic_vector2<std::uint32_t>;

using vector2 = vector2f;

} // namespace sbx::math

#include <libsbx/math/vector2.ipp>

#endif // LIBSBX_MATH_VECTOR2_HPP_
