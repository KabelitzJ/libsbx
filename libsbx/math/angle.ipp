// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/angle.hpp>

namespace sbx::math {

template<floating_point Type, angle_unit Unit>
template<scalar Other>
requires (std::is_convertible_v<Other, Type>)
constexpr basic_unit_angle<Type, Unit>::basic_unit_angle(const Other value) noexcept
: _value{static_cast<Type>(value)} { }

template<floating_point Type, angle_unit Unit>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr basic_unit_angle<Type, Unit>::basic_unit_angle(const basic_unit_angle<Other, Unit>& other) noexcept
: _value{static_cast<Type>(other._value)} { }

template<floating_point Type, angle_unit Unit>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_unit_angle<Type, Unit>::operator=(const basic_unit_angle<Other, Unit>& other) noexcept -> basic_unit_angle& {
  _value = static_cast<Type>(other._value);

  return *this;
}

template<floating_point Type, angle_unit Unit>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_unit_angle<Type, Unit>::operator+=(const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle& {
  _value += static_cast<Type>(rhs._value);

  return *this;
}

template<floating_point Type, angle_unit Unit>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_unit_angle<Type, Unit>::operator-=(const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle& {
  _value -= static_cast<Type>(rhs._value);

  return *this;
}

template<floating_point Type, angle_unit Unit>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_unit_angle<Type, Unit>::operator*=(const Other rhs) noexcept -> basic_unit_angle& {
  _value *= static_cast<Type>(rhs);

  return *this;
}

template<floating_point Type, angle_unit Unit>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_unit_angle<Type, Unit>::operator/=(const Other rhs) noexcept -> basic_unit_angle& {
  _value /= static_cast<Type>(rhs);

  return *this;
}

template<floating_point Type, angle_unit Unit>
constexpr auto basic_unit_angle<Type, Unit>::value() const noexcept -> value_type {
  return _value;
}

template<floating_point Type, angle_unit Unit>
constexpr basic_unit_angle<Type, Unit>::operator value_type() const noexcept {
  return _value;
}

template<floating_point Type, angle_unit Unit>
constexpr auto basic_unit_angle<Type, Unit>::data() noexcept -> value_type* {
  return &_value;
}

template<floating_point Type, angle_unit Unit>
constexpr auto operator==(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Type, Unit>& rhs) noexcept -> bool {
  return lhs.value() == rhs.value();
}

template<floating_point Type, floating_point Other, angle_unit Unit>
constexpr auto operator<=>(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Other, Unit>& rhs) noexcept -> std::partial_ordering {
  return lhs.value() <=> static_cast<Type>(rhs.value());
}

template<floating_point Type, floating_point Other, angle_unit Unit>
requires (std::is_convertible_v<Other, Type>)
constexpr auto operator+(basic_unit_angle<Type, Unit> lhs, const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle<Type, Unit> {
  lhs += rhs;

  return lhs;
}

template<floating_point Type, floating_point Other, angle_unit Unit>
requires (std::is_convertible_v<Other, Type>)
constexpr auto operator-(basic_unit_angle<Type, Unit> lhs, const basic_unit_angle<Other, Unit>& rhs) noexcept -> basic_unit_angle<Type, Unit> {
  lhs -= rhs;

  return lhs;
}

template<floating_point Type, angle_unit Unit, std::convertible_to<Type> Other>
constexpr auto operator*(basic_unit_angle<Type, Unit> lhs, const Other rhs) noexcept -> basic_unit_angle<Type, Unit> {
  lhs *= static_cast<Type>(rhs);

  return lhs;
}

template<floating_point Type, angle_unit Unit, std::convertible_to<Type> Other>
constexpr auto operator/(basic_unit_angle<Type, Unit> lhs, const Other rhs) noexcept -> basic_unit_angle<Type, Unit> {
  lhs /= static_cast<Type>(rhs);

  return lhs;
}

template<floating_point Type, angle_unit Unit>
constexpr auto clamp(const basic_unit_angle<Type, Unit>& value, const basic_unit_angle<Type, Unit>& min, const basic_unit_angle<Type, Unit>& max) -> const basic_unit_angle<Type, Unit>& {
  if (value < min) {
    return min;
  }

  if (value > max) {
    return max;
  }

  return value;
}

template<floating_point Type, angle_unit Unit>
inline constexpr auto comparison_traits<basic_unit_angle<Type, Unit>>::equal(const basic_unit_angle<Type, Unit>& lhs, const basic_unit_angle<Type, Unit>& rhs) noexcept -> bool {
  return base_trait::equal(lhs.value(), rhs.value());
}

template<floating_point Type, angle_unit Unit>
inline constexpr auto mix(const basic_unit_angle<Type, Unit> x, const basic_unit_angle<Type, Unit> y, const Type a) -> basic_unit_angle<Type, Unit> {
  return basic_unit_angle<Type, Unit>{x.value() * (static_cast<Type>(1) - a) + y.value() * a};
}

template<floating_point Type>
constexpr basic_angle<Type>::basic_angle(const basic_degree<value_type>& degree) noexcept
: _radian{detail::convert_angle<angle_unit::degree, angle_unit::radian>(degree.value())} { }

template<floating_point Type>
constexpr basic_angle<Type>::basic_angle(const basic_radian<value_type>& radian) noexcept
: _radian{radian} { }

template<floating_point Type>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr basic_angle<Type>::basic_angle(const basic_angle<Other>& other) noexcept
: _radian{other._radian} { }

template<floating_point Type>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_angle<Type>::operator+=(const basic_angle<Other>& other) noexcept -> basic_angle& {
  _radian += basic_radian<Type>{other._radian};

  return *this;
}

template<floating_point Type>
template<floating_point Other, angle_unit Unit>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_angle<Type>::operator+=(const basic_unit_angle<Other, Unit>& other) noexcept -> basic_angle& {
  return (*this += basic_angle<Other>{other});
}

template<floating_point Type>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_angle<Type>::operator-=(const basic_angle<Other>& other) noexcept -> basic_angle& {
  _radian -= basic_radian<Type>{other._radian};

  return *this;
}

template<floating_point Type>
template<floating_point Other, angle_unit Unit>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_angle<Type>::operator-=(const basic_unit_angle<Other, Unit>& other) noexcept -> basic_angle& {
  return (*this -= basic_angle<Other>{other});
}

template<floating_point Type>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_angle<Type>::operator*=(const Other other) noexcept -> basic_angle& {
  _radian = basic_radian<Type>{_radian.value() * static_cast<Type>(other)};

  return *this;
}

template<floating_point Type>
template<floating_point Other>
requires (std::is_convertible_v<Other, Type>)
constexpr auto basic_angle<Type>::operator/=(const Other other) noexcept -> basic_angle& {
  _radian = basic_radian<Type>{_radian.value() / static_cast<Type>(other)};

  return *this;
}

template<floating_point Type>
constexpr auto basic_angle<Type>::to_degrees() const noexcept -> basic_degree<value_type> {
  return basic_degree<value_type>{detail::convert_angle<angle_unit::radian, angle_unit::degree>(_radian.value())};
}

template<floating_point Type>
constexpr auto basic_angle<Type>::to_radians() const noexcept -> basic_radian<value_type> {
  return _radian;
}

template<floating_point Type>
constexpr auto operator==(const basic_angle<Type>& lhs, const basic_angle<Type>& rhs) noexcept -> bool {
  return lhs.to_radians() == rhs.to_radians();
}

template<floating_point Type, floating_point Other>
constexpr auto operator<=>(const basic_angle<Type>& lhs, const basic_angle<Other>& rhs) noexcept -> std::partial_ordering {
  return lhs.to_radians() <=> rhs.to_radians();
}

template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator+(basic_angle<LhsType> lhs, const basic_angle<RhsType>& rhs) noexcept -> basic_angle<LhsType> {
  lhs += rhs;

  return lhs;
}

template<floating_point LhsType, floating_point RhsType, angle_unit Unit>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator+(basic_angle<LhsType> lhs, const basic_unit_angle<RhsType, Unit>& rhs) noexcept -> basic_angle<LhsType> {
  lhs += rhs;

  return lhs;
}

template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator-(basic_angle<LhsType> lhs, const basic_angle<RhsType>& rhs) noexcept -> basic_angle<LhsType> {
  lhs -= rhs;

  return lhs;
}

template<floating_point LhsType, floating_point RhsType, angle_unit Unit>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator-(basic_angle<LhsType> lhs, const basic_unit_angle<RhsType, Unit>& rhs) noexcept -> basic_angle<LhsType> {
  lhs -= rhs;

  return lhs;
}

template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator*(basic_angle<LhsType> lhs, const RhsType rhs) noexcept -> basic_angle<LhsType> {
  lhs *= rhs;

  return lhs;
}

template<floating_point LhsType, floating_point RhsType>
requires (std::is_convertible_v<RhsType, LhsType>)
constexpr auto operator/(basic_angle<LhsType> lhs, const RhsType rhs) noexcept -> basic_angle<LhsType> {
  lhs /= rhs;

  return lhs;
}

template<floating_point Type>
constexpr auto clamp(const basic_angle<Type>& value, const basic_angle<Type>& min, const basic_angle<Type>& max) -> const basic_angle<Type>& {
  if (value < min) {
    return min;
  }

  if (value > max) {
    return max;
  }

  return value;
}

template<floating_point Type>
inline constexpr auto comparison_traits<basic_angle<Type>>::equal(const basic_angle<Type>& lhs, const basic_angle<Type>& rhs) noexcept -> bool {
  return base_trait::equal(lhs.to_radians().value(), rhs.to_radians().value());
}

template<floating_point Type>
inline constexpr auto mix(const basic_angle<Type> x, const basic_angle<Type> y, const Type a) -> basic_angle<Type> {
  return basic_angle<Type>{basic_radian<Type>{x.to_radians().value() * (static_cast<Type>(1) - a) + y.to_radians().value() * a}};
}

template<floating_point Type>
constexpr auto to_degrees(const basic_radian<Type>& radian) noexcept -> basic_degree<Type> {
  return basic_angle<Type>{radian}.to_degrees();
}

template<floating_point Type>
constexpr auto to_radians(const basic_degree<Type>& degree) noexcept -> basic_radian<Type> {
  return basic_angle<Type>{degree}.to_radians();
}

template<floating_point Type>
constexpr auto sin(const basic_angle<Type>& angle) noexcept -> Type {
  return std::sin(angle.to_radians().value());
}

template<floating_point Type, angle_unit Unit>
constexpr auto sin(const basic_unit_angle<Type, Unit>& value) noexcept -> Type {
  return std::sin(detail::convert_angle<Unit, angle_unit::radian>(value.value()));
}

template<floating_point Type>
constexpr auto cos(const basic_angle<Type>& angle) noexcept -> Type {
  return std::cos(angle.to_radians().value());
}

template<floating_point Type, angle_unit Unit>
constexpr auto cos(const basic_unit_angle<Type, Unit>& value) noexcept -> Type {
  return std::cos(detail::convert_angle<Unit, angle_unit::radian>(value.value()));
}

template<floating_point Type>
constexpr auto tan(const basic_angle<Type>& angle) noexcept -> Type {
  return std::tan(angle.to_radians().value());
}

template<floating_point Type, angle_unit Unit>
constexpr auto tan(const basic_unit_angle<Type, Unit>& value) noexcept -> Type {
  return std::tan(detail::convert_angle<Unit, angle_unit::radian>(value.value()));
}

namespace literals {

constexpr auto operator""_deg(long double value) noexcept -> degree {
  return degree{static_cast<std::float_t>(value)};
}

constexpr auto operator""_deg(unsigned long long value) noexcept -> degree {
  return degree{static_cast<std::float_t>(value)};
}

constexpr auto operator""_rad(long double value) noexcept -> radian {
  return radian{static_cast<std::float_t>(value)};
}

constexpr auto operator""_rad(unsigned long long value) noexcept -> radian {
  return radian{static_cast<std::float_t>(value)};
}

} // namespace literals

} // namespace sbx::math
