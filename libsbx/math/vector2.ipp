// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/vector2.hpp>

namespace sbx::math {

template<scalar Type>
inline constexpr basic_vector2<Type>::basic_vector2(const base_type& base) noexcept
: base_type{base} { }

template<scalar Type>
inline constexpr basic_vector2<Type>::basic_vector2() noexcept
: base_type{static_cast<Type>(0), static_cast<Type>(0)} { }

template<scalar Type>
template<scalar X, scalar Y>
inline constexpr basic_vector2<Type>::basic_vector2(X x, Y y) noexcept
: base_type{x, y} { }

template<scalar Type>
template<scalar Other>
inline constexpr basic_vector2<Type>::basic_vector2(Other value) noexcept
: base_type{value, value} { }

template<scalar Type>
template<scalar Other>
inline constexpr basic_vector2<Type>::basic_vector2(const basic_vector<3u, Other>& vector) noexcept
: base_type{vector[0u], vector[1u]} { }

template<scalar Type>
inline constexpr auto basic_vector2<Type>::orthogonal(const basic_vector2& vector) noexcept -> basic_vector2 {
  return basic_vector2{-vector.y(), vector.x()};
}

template<scalar Type>
inline constexpr auto basic_vector2<Type>::determinant(const basic_vector2& lhs, const basic_vector2& rhs) noexcept -> value_type {
  return lhs.x() * rhs.y() - lhs.y() * rhs.x();
}

template<scalar Type>
inline constexpr auto basic_vector2<Type>::x() noexcept -> reference {
  return base_type::operator[](x_axis);
}

template<scalar Type>
inline constexpr auto basic_vector2<Type>::x() const noexcept -> const_reference {
  return base_type::operator[](x_axis);
}

template<scalar Type>
inline constexpr auto basic_vector2<Type>::y() noexcept -> reference {
  return base_type::operator[](y_axis);
}

template<scalar Type>
inline constexpr auto basic_vector2<Type>::y() const noexcept -> const_reference {
  return base_type::operator[](y_axis);
}

} // namespace sbx::math
