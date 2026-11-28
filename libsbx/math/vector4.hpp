// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_MATH_VECTOR4_HPP_
#define LIBSBX_MATH_VECTOR4_HPP_

#include <cstddef>
#include <cmath>
#include <cstdint>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/vector.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>

namespace sbx::math {

/**
 * @brief A vector in four-dimensional (homogeneous) space.
 *
 * @tparam Type The type of the vectors components.
 */
template<scalar Type>
class basic_vector4 : public basic_vector<4u, Type> {

  using base_type = basic_vector<4u, Type>;

  inline static constexpr auto x_axis = std::size_t{0u};
  inline static constexpr auto y_axis = std::size_t{1u};
  inline static constexpr auto z_axis = std::size_t{2u};
  inline static constexpr auto w_axis = std::size_t{3u};

public:

  using value_type = base_type::value_type;
  using reference = base_type::reference;
  using const_reference = base_type::const_reference;
  using size_type = base_type::size_type;
  using length_type = base_type::length_type;

  inline static constexpr basic_vector4 zero{base_type::fill(value_type{0})};
  inline static constexpr basic_vector4 one{base_type::fill(value_type{1})};

  using base_type::base_type;

  constexpr basic_vector4(const base_type& base) noexcept;

  template<scalar XOther, scalar YOther, scalar ZOther, scalar WOther>
  constexpr basic_vector4(XOther x, YOther y, ZOther z, WOther w) noexcept;

  /**
   * @brief Constructs from an xyz vector and a w component. w has no default, so every call site states whether it builds a point (1) or a direction (0), and a vector3 never converts to a vector4 on its own.
   *
   * @tparam Other The source vector's scalar type.
   * @tparam ScalarW The w component's scalar type.
   *
   * @param vector The xyz components.
   * @param w The w component.
   */
  template<scalar Other, scalar ScalarW>
  constexpr basic_vector4(const basic_vector3<Other>& vector, ScalarW w) noexcept;

  /**
   * @brief Constructs from an xy vector and z/w components; neither has a default, like the xyz constructor.
   *
   * @tparam Other The source vector's scalar type.
   * @tparam ScalarZ The z component's scalar type.
   * @tparam ScalarW The w component's scalar type.
   *
   * @param vector The xy components.
   * @param z The z component.
   * @param w The w component.
   */
  template<scalar Other, scalar ScalarZ, scalar ScalarW>
  constexpr basic_vector4(const basic_vector2<Other>& vector, ScalarZ z, ScalarW w) noexcept;

  [[nodiscard]] constexpr auto x() noexcept -> reference;

  [[nodiscard]] constexpr auto x() const noexcept -> const_reference;

  [[nodiscard]] constexpr auto y() noexcept -> reference;

  [[nodiscard]] constexpr auto y() const noexcept -> const_reference;

  [[nodiscard]] constexpr auto z() noexcept -> reference;

  [[nodiscard]] constexpr auto z() const noexcept -> const_reference;

  [[nodiscard]] constexpr auto w() noexcept -> reference;

  [[nodiscard]] constexpr auto w() const noexcept -> const_reference;

}; // class basic_vector4

using vector4f = basic_vector4<std::float_t>;

using vector4u = basic_vector4<std::uint32_t>;

using vector4i = basic_vector4<std::int32_t>;

using vector4 = vector4f;

} // namespace sbx::math

#include <libsbx/math/vector4.ipp>

#endif // LIBSBX_MATH_VECTOR4_HPP_
