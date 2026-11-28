// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/vector4.hpp>

namespace sbx::math {

template<scalar Type>
inline constexpr basic_vector4<Type>::basic_vector4(const base_type& base) noexcept
: base_type{base} { }

template<scalar Type>
template<scalar XOther, scalar YOther, scalar ZOther, scalar WOther>
inline constexpr basic_vector4<Type>::basic_vector4(XOther x, YOther y, ZOther z, WOther w) noexcept
: base_type{x, y, z, w} { }

template<scalar Type>
template<scalar Other, scalar ScalarW>
inline constexpr basic_vector4<Type>::basic_vector4(const basic_vector3<Other>& vector, ScalarW w) noexcept
: base_type{vector.x(), vector.y(), vector.z(), w} { }

template<scalar Type>
template<scalar Other, scalar ScalarZ, scalar ScalarW>
inline constexpr basic_vector4<Type>::basic_vector4(const basic_vector2<Other>& vector, ScalarZ z, ScalarW w) noexcept
: base_type{vector.x(), vector.y(), z, w} { }

template<scalar Type>
inline constexpr auto basic_vector4<Type>::x() noexcept -> reference {
  return base_type::operator[](x_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::x() const noexcept -> const_reference {
  return base_type::operator[](x_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::y() noexcept -> reference {
  return base_type::operator[](y_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::y() const noexcept -> const_reference {
  return base_type::operator[](y_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::z() noexcept -> reference {
  return base_type::operator[](z_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::z() const noexcept -> const_reference {
  return base_type::operator[](z_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::w() noexcept -> reference {
  return base_type::operator[](w_axis);
}

template<scalar Type>
inline constexpr auto basic_vector4<Type>::w() const noexcept -> const_reference {
  return base_type::operator[](w_axis);
}

} // namespace sbx::math
