// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/vector3.hpp>

namespace sbx::math {

template<scalar Type>
inline constexpr basic_vector3<Type>::basic_vector3(const base_type& base) noexcept
: base_type{base} { }

template<scalar Type>
template<scalar X, scalar Y, scalar Z>
inline constexpr basic_vector3<Type>::basic_vector3(X x, Y y, Z z) noexcept
: base_type{x, y, z} { }

template<scalar Type>
template<scalar Other, scalar Scalar>
inline constexpr basic_vector3<Type>::basic_vector3(const basic_vector2<Other>& vector, Scalar z) noexcept
: base_type{vector.x(), vector.y(), z} { }

template<scalar Type>
template<scalar Other>
inline constexpr basic_vector3<Type>::basic_vector3(const basic_vector<4u, Other>& vector) noexcept
: base_type{vector[0u], vector[1u], vector[2u]} { }

template<scalar Type>
inline constexpr auto basic_vector3<Type>::cross(const basic_vector3& lhs, const basic_vector3& rhs) noexcept -> basic_vector3 {
  return basic_vector3{
    lhs.y() * rhs.z() - lhs.z() * rhs.y(),
    lhs.z() * rhs.x() - lhs.x() * rhs.z(),
    lhs.x() * rhs.y() - lhs.y() * rhs.x()
  };
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::orthogonal(const basic_vector3& vector) noexcept -> basic_vector3 {
  if (vector.length_squared() < length_type{1e-12f}) {
    return right;
  }

  const auto ax = std::abs(vector.x());
  const auto ay = std::abs(vector.y());
  const auto az = std::abs(vector.z());

  const auto least_aligned = (ax < ay && ax < az) ? right : (ay < az) ? up : backward;

  auto result = cross(vector, least_aligned);

  if (result.length_squared() < length_type{1e-12f}) {
    result = cross(vector, up);
  }

  return base_type::normalized(result);
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::x() noexcept -> reference {
  return base_type::operator[](x_axis);
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::x() const noexcept -> const_reference {
  return base_type::operator[](x_axis);
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::y() noexcept -> reference {
  return base_type::operator[](y_axis);
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::y() const noexcept -> const_reference {
  return base_type::operator[](y_axis);
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::z() noexcept -> reference {
  return base_type::operator[](z_axis);
}

template<scalar Type>
inline constexpr auto basic_vector3<Type>::z() const noexcept -> const_reference {
  return base_type::operator[](z_axis);
}

} // namespace sbx::math
