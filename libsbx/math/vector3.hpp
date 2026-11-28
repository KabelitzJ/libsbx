// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_MATH_VECTOR3_HPP_
#define LIBSBX_MATH_VECTOR3_HPP_

#include <cstddef>
#include <cstdint>
#include <cmath>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/vector.hpp>
#include <libsbx/math/vector2.hpp>

namespace sbx::math {

/**
 * @brief A vector in three-dimensional space.
 *
 * @tparam Type The type of the vectors components.
 */
template<scalar Type>
class basic_vector3 : public basic_vector<3u, Type> {

  using base_type = basic_vector<3u, Type>;

  inline static constexpr auto x_axis = std::size_t{0u};
  inline static constexpr auto y_axis = std::size_t{1u};
  inline static constexpr auto z_axis = std::size_t{2u};

public:

  using value_type = base_type::value_type;
  using reference = base_type::reference;
  using const_reference = base_type::const_reference;
  using size_type = base_type::size_type;
  using length_type = base_type::length_type;

  inline static constexpr basic_vector3 zero{base_type::fill(value_type{0})};
  inline static constexpr basic_vector3 one{base_type::fill(value_type{1})};
  inline static constexpr basic_vector3 right{base_type::template axis<x_axis>(value_type{1})};
  inline static constexpr basic_vector3 left{base_type::template axis<x_axis>(value_type{-1})};
  inline static constexpr basic_vector3 up{base_type::template axis<y_axis>(value_type{1})};
  inline static constexpr basic_vector3 down{base_type::template axis<y_axis>(value_type{-1})};
  inline static constexpr basic_vector3 forward{base_type::template axis<z_axis>(value_type{-1})};
  inline static constexpr basic_vector3 backward{base_type::template axis<z_axis>(value_type{1})};

  using base_type::base_type;

  constexpr basic_vector3(const base_type& base) noexcept;

  template<scalar X, scalar Y, scalar Z>
  constexpr basic_vector3(X x, Y y, Z z) noexcept;

  /**
   * @brief Constructs from an xy vector and a z component.
   *
   * @tparam Other The source vector's scalar type.
   * @tparam Scalar The z component's scalar type.
   *
   * @param vector The xy components.
   * @param z The z component. Defaults to 0.
   */
  template<scalar Other, scalar Scalar = Other>
  constexpr basic_vector3(const basic_vector2<Other>& vector, Scalar z = Scalar{0}) noexcept;

  /**
   * @brief Constructs from the xyz components of a four-component vector, dropping w. Explicit, since the conversion loses a component (and a homogeneous point needs its divide by w first).
   *
   * @tparam Other The source vector's scalar type.
   *
   * @param vector The source vector.
   */
  template<scalar Other>
  constexpr explicit basic_vector3(const basic_vector<4u, Other>& vector) noexcept;

  /** @return The cross product of lhs and rhs. */
  [[nodiscard]] static constexpr auto cross(const basic_vector3& lhs, const basic_vector3& rhs) noexcept -> basic_vector3;

  /** @return A unit vector perpendicular to vector. Falls back to the world X axis for a zero-length input. */
  [[nodiscard]] static constexpr auto orthogonal(const basic_vector3& vector) noexcept -> basic_vector3;

  [[nodiscard]] constexpr auto x() noexcept -> reference;

  [[nodiscard]] constexpr auto x() const noexcept -> const_reference;

  [[nodiscard]] constexpr auto y() noexcept -> reference;

  [[nodiscard]] constexpr auto y() const noexcept -> const_reference;

  [[nodiscard]] constexpr auto z() noexcept -> reference;

  [[nodiscard]] constexpr auto z() const noexcept -> const_reference;

}; // class basic_vector3

using vector3f = basic_vector3<std::float_t>;

using vector3u = basic_vector3<std::uint32_t>;

using vector3i = basic_vector3<std::int32_t>;

using vector3 = vector3f;

} // namespace sbx::math

#include <libsbx/math/vector3.ipp>

#endif // LIBSBX_MATH_VECTOR3_HPP_
